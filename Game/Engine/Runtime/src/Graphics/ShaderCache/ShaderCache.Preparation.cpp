#include "ShaderCacheImpl.hpp"
#include "ShaderCacheRecord.hpp"
#include <Runtime/StructuredArchive.hpp>

#include <FileLock.hpp>
#include <Runtime/CacheFiles.hpp>
#include <Runtime/AssetStore.hpp>
#include <Runtime/AssetPath.hpp>
#include <Runtime/Graphics/ShaderCompiler.hpp>
#include <Runtime/Json.hpp>
#include <SFML/Graphics/GraphicsBackend.hpp>
#include <SFML/Window/Context.hpp>
#include <BackgroundTask.hpp>
#include <BatchWorkerPool.hpp>
#include <FileWorkers.hpp>
#include <PersistentStorage.hpp>
#include <Sha256.hpp>
#include <StringUtils.hpp>
#include <Utf8Path.hpp>

#include <algorithm>
#include <chrono>
#include <stdexcept>

namespace ludork::runtime::graphics {
namespace {

using cache_record::field;

bool validHash(const std::string& value) {
    return value.size() == 64 &&
           std::all_of(value.begin(), value.end(), [](char c) {
               return (c >= '0' && c <= '9') || (c >= 'a' && c <= 'f');
           });
}

RuntimeData bindingRecord(const RuntimeData& record) {
    RuntimeData::Array values;
    for (const char* name :
         {"source", "sourceHash", "targetContentHash", "entry", "aliases",
          "samplerTransforms", "glslMatrixLayout"}) {
        values.push_back(field(record, name));
    }
    return RuntimeData(std::move(values));
}

bool validBindings(const RuntimeData& record) {
    const auto* aliases =
        cache_record::find<RuntimeData::Array>(record, "aliases");
    const auto* transforms =
        cache_record::find<RuntimeData::Array>(record, "samplerTransforms");
    const auto* matrix = cache_record::find<bool>(record, "glslMatrixLayout");
    if (!aliases || !transforms || !matrix ||
        cache_record::text(record, "source").empty() ||
        cache_record::text(record, "entry").empty() ||
        !validHash(cache_record::text(record, "sourceHash")) ||
        !validHash(cache_record::text(record, "targetContentHash"))) {
        return false;
    }
    for (const auto* entries : {aliases, transforms}) {
        for (const auto& entry : *entries) {
            const auto* pair = entry.getIf<RuntimeData::Array>();
            if (!pair || pair->size() != 2 ||
                !(*pair)[0].getIf<std::string>() ||
                !(*pair)[1].getIf<std::string>() ||
                (*pair)[0].getIf<std::string>()->empty() ||
                (*pair)[1].getIf<std::string>()->empty()) {
                return false;
            }
        }
    }
    return cache_record::text(record, "bindingsHash") ==
           ludork::standard::sha256(stringifyJSON(bindingRecord(record)));
}

std::string targetPath(const std::string& source, bool encrypted,
                       const std::string& extension,
                       const std::string& programKey, bool variant) {
    std::string result = source + (encrypted ? "c" : "") + '.' + extension +
                         (encrypted ? "c" : "");
    if (variant) {
        result += '.' + programKey.substr(0, 16);
    }
    return result;
}

bool cachePath(const std::string& path) {
    try {
        static_cast<void>(AssetPath::parse(path));
        return true;
    } catch (const std::exception&) {
        return false;
    }
}

void appendBindings(const RuntimeData& record,
                    sf::rhi::ShaderOptions& options) {
    const auto appendPairs = [&](const char* name, const auto& append) {
        for (const auto& pair :
             *cache_record::find<RuntimeData::Array>(record, name)) {
            const auto& values = *pair.getIf<RuntimeData::Array>();
            append(*values[0].getIf<std::string>(),
                   *values[1].getIf<std::string>());
        }
    };
    appendPairs("aliases", [&](const std::string& name,
                               const std::string& translatedName) {
        const auto found =
            std::find_if(options.uniformAliases.begin(),
                         options.uniformAliases.end(), [&](const auto& item) {
                             return item.name == name;
                         });
        if (found == options.uniformAliases.end()) {
            options.uniformAliases.push_back({name, translatedName});
        } else if (found->translatedName != translatedName) {
            throw std::runtime_error(
                "Shader stages disagree on uniform binding: " + name);
        }
    });
    appendPairs("samplerTransforms", [&](const std::string& name,
                                         const std::string& uniformName) {
        const auto found = std::find_if(
            options.samplerCoordinateTransforms.begin(),
            options.samplerCoordinateTransforms.end(), [&](const auto& item) {
                return item.name == name;
            });
        if (found == options.samplerCoordinateTransforms.end()) {
            options.samplerCoordinateTransforms.push_back({name, uniformName});
        } else if (found->uniformName != uniformName) {
            throw std::runtime_error(
                "Shader stages disagree on sampler coordinates: " + name);
        }
    });
    options.glslMatrixLayout =
        options.glslMatrixLayout ||
        *cache_record::find<bool>(record, "glslMatrixLayout");
}

std::string targetExtension(sf::GraphicsBackend backend) {
    switch (backend) {
        case sf::GraphicsBackend::DirectX:
            return "hlsl";
        case sf::GraphicsBackend::Metal:
            return "msl";
        case sf::GraphicsBackend::OpenGLES:
            return "gles";
        default:
            throw std::runtime_error("Unsupported game shader backend");
    }
}

ShaderTranslator::Language targetLanguage(sf::GraphicsBackend backend) {
    switch (backend) {
        case sf::GraphicsBackend::DirectX:
            return ShaderTranslator::Language::Hlsl;
        case sf::GraphicsBackend::Metal:
            return ShaderTranslator::Language::Msl;
        case sf::GraphicsBackend::OpenGLES:
            return ShaderTranslator::Language::Essl;
        default:
            throw std::runtime_error("Unsupported game shader backend");
    }
}

}  // namespace

void ShaderCache::Impl::verifyInputs(const std::vector<Program>& inputs,
                                     const std::atomic<bool>& stop) {
    std::map<Program::InputPaths, std::string> inputHashes;
    for (const auto& input : inputs) {
        for (const auto& [paths, hash] : input.inputHashes) {
            const auto [position, inserted] =
                inputHashes.try_emplace(paths, hash);
            if (!inserted && position->second != hash) {
                throw std::runtime_error(
                    "Shader inputs changed during preparation; restart "
                    "initialisation: " +
                    paths.first);
            }
        }
    }
    const std::vector<std::pair<Program::InputPaths, std::string>> checks(
        inputHashes.begin(), inputHashes.end());
    ludork::standard::parallelFiles(checks.size(), [&](std::size_t i) {
        checkCancelled(stop);
        const auto& [paths, hash] = checks[i];
        const auto& [name, encrypted] = paths;
        const auto current = assetStore().readFirst({name, encrypted});
        if (!current) {
            throw std::runtime_error(
                "Shader input disappeared during preparation: " + name);
        }
        const auto bytes = std::string_view(
            reinterpret_cast<const char*>(current->bytes.data()),
            current->bytes.size());
        if (ludork::standard::sha256(bytes) != hash) {
            throw std::runtime_error(
                "Shader inputs changed during preparation; restart "
                "initialisation: " +
                name);
        }
    });
}

void ShaderCache::Impl::checkCancelled(const std::atomic<bool>& stop) {
    if (stop.load()) {
        throw std::runtime_error("Shader preparation was cancelled");
    }
}

void ShaderCache::Impl::prewarm(
    const std::shared_ptr<sf::rhi::Device>& device,
    const std::shared_ptr<sf::Shader>& shader,
    [[maybe_unused]] const sf::ContextSettings& settings,
    [[maybe_unused]] const std::vector<sf::BlendMode>& extraBlendModes,
    std::vector<PrewarmTarget>& targets) {
    if (!sf::rhi::getShader(*shader)->getOptions().transformOutputs.empty()) {
        return;
    }
    if (targets.empty()) {
        const auto addTarget = [&](bool srgb, unsigned int stencil,
                                   unsigned int sampleCount) {
            auto texture = device->createTexture({2, 2}, srgb);
            if (!texture) {
                throw std::runtime_error(
                    "Cannot create shader preparation target texture");
            }
            sf::ContextSettings targetSettings;
            targetSettings.stencilBits = stencil;
            targetSettings.antiAliasingLevel = sampleCount;
            targetSettings.sRgbCapable = srgb;
            auto target = device->createRenderTarget(texture, targetSettings);
            if (!target) {
                throw std::runtime_error(
                    "Cannot create shader preparation render target");
            }
            targets.push_back({std::move(texture), std::move(target)});
        };
#ifdef __EMSCRIPTEN__
        // WebGL binds the linked program without drawing. Framebuffer and
        // blend state do not create separate shader pipelines.
        addTarget(false, 0, 0);
#else
        const std::set<unsigned int> samples{0, settings.antiAliasingLevel};
        for (const bool srgb : {false, true}) {
            for (const unsigned int stencil : {0u, 8u}) {
                for (const auto sampleCount : samples) {
                    addTarget(srgb, stencil, sampleCount);
                }
            }
        }
#endif
    }
#ifdef __EMSCRIPTEN__
    const sf::BlendMode blends[]{sf::BlendAlpha};
#else
    std::vector<sf::BlendMode> blends{sf::BlendAlpha,    sf::BlendAdd,
                                      sf::BlendMultiply, sf::BlendMin,
                                      sf::BlendMax,      sf::BlendNone};
    for (const auto& blend : extraBlendModes) {
        if (std::find(blends.begin(), blends.end(), blend) == blends.end()) {
            blends.push_back(blend);
        }
    }
#endif
    for (const auto& target : targets) {
        for (const auto& blend : blends) {
            sf::rhi::DrawSettings draw;
            draw.blendMode = blend;
            draw.shader = sf::rhi::getShader(*shader);
            if (!device->prewarm(*target.target, draw)) {
                throw std::runtime_error("Could not prewarm shader pipeline");
            }
        }
    }
}

void ShaderCache::Impl::prepare(
    const std::filesystem::path& userDataRoot,
    const std::vector<Program>& inputs, bool encryptSources,
    bool encryptMetadata, const std::atomic<bool>& stop,
    const std::function<void(double)>& progress,
    const std::function<void(bool)>& onPlannedWithLocks) {
    checkCancelled(stop);
    const auto device = sf::rhi::getDevice();
    if (!device) {
        throw std::runtime_error(
            "Shader preparation requires a graphics device");
    }
    sf::ContextSettings windowTargetSettings;
    std::vector<sf::BlendMode> extraBlendModes;
    {
        std::lock_guard lock(mutex);
        windowTargetSettings = windowSettings;
        extraBlendModes = blendModes;
    }
    const auto backend = device->backend();
    std::unique_ptr<sf::Context> context;
#ifndef __EMSCRIPTEN__
    if (backend == sf::GraphicsBackend::OpenGLES ||
        backend == sf::GraphicsBackend::OpenGL) {
        sf::ContextSettings settings;
        settings.backend = device->settings();
        context = std::make_unique<sf::Context>(settings, sf::Vector2u{1, 1});
        if (!context->setActive(true)) {
            throw std::runtime_error(
                "Cannot activate the shader preparation context");
        }
    }
#endif
    std::vector<PrewarmTarget> prewarmTargets;
    const auto prewarmProgram = [&](const Program& input,
                                    const std::shared_ptr<sf::Shader>& shader) {
        auto blends = extraBlendModes;
        blends.insert(blends.end(), input.blendModes.begin(),
                      input.blendModes.end());
        prewarm(device, shader, windowTargetSettings, blends, prewarmTargets);
    };
    if (backend == sf::GraphicsBackend::OpenGL) {
        if (onPlannedWithLocks) {
            onPlannedWithLocks(!inputs.empty());
        }
        std::map<std::string, StoredProgram> prepared;
        for (const auto& input : inputs) {
            ludork::standard::BackgroundTask::yield();
            checkCancelled(stop);
            auto [entry, inserted] =
                prepared.try_emplace(ShaderCache::key(input));
            if (!inserted) {
                throw std::invalid_argument("Duplicate shader program: " +
                                            input.source.stages.front().name);
            }
            auto& program = entry->second;
            program.bytes = sourceBytes(input);
            program.options = input.options;
            program.shader = create(input, program.bytes);
            prewarmProgram(input, program.shader);
            progress(0.9 * static_cast<double>(prepared.size()) /
                     static_cast<double>(inputs.size()));
        }
        verifyInputs(inputs, stop);
        checkCancelled(stop);
        {
            std::lock_guard lock(mutex);
            programs = std::move(prepared);
            root = userDataRoot;
        }
        progress(1.0);
        return;
    }
    ludork::standard::BatchWorkerPool pool;
    const auto language = targetLanguage(backend);
    const auto extension = targetExtension(backend);
    std::string profile;
    std::string compiler;
#if defined(_WIN32)
    if (backend == sf::GraphicsBackend::DirectX) {
        const auto settings = device->settings();
        const auto& directX = std::get<sf::DirectXSettings>(settings);
        profile = directX.majorVersion >= 11 ? "5_0"
                  : directX.minorVersion     ? "4_1"
                                             : "4_0";
        compiler = ShaderCompiler::fingerprint(profile);
    }
#endif
    const auto directory = userDataRoot / "Assets" / "Shaders";
    static_cast<void>(physical(userDataRoot, "/Game/Assets/Shaders"));
    std::filesystem::create_directories(directory);
    standard::FileLock fileLock(directory / ".ShaderCache.lock", stop);
    const auto recordPath =
        directory / (encryptMetadata ? "ShaderCache.ldc" : "ShaderCache.json");
    RuntimeData previous = readRecord(recordPath);
    if (!cache_record::find<RuntimeData::Map>(previous, "programs")) {
        previous =
            readRecord(directory / (encryptMetadata ? "ShaderCache.json"
                                                    : "ShaderCache.ldc"));
    }
    RuntimeData::Map records;
    RuntimeData::Map outputHashes;
    std::map<std::string, std::string> claimedPaths;
    std::map<std::filesystem::path, std::string> changed;
    std::map<std::string, StoredProgram> prepared;
    std::map<std::string, CachedFile> files;
    const auto readFile = [&](const std::string& logical) {
        CachedFile value;
        const auto path = physical(userDataRoot, logical);
        value.exists = std::filesystem::is_regular_file(path);
        if (value.exists) {
            value.bytes = CacheFiles::read(path);
            value.hash = ludork::standard::sha256(value.bytes);
        }
        return value;
    };
    if (const auto* outputs =
            cache_record::find<RuntimeData::Map>(previous, "outputs")) {
        std::vector<std::string> paths;
        for (const auto& [logical, hash] : *outputs) {
            if (logical.starts_with("/Game/Assets/Shaders/") &&
                cachePath(logical) && hash.getIf<std::string>() &&
                validHash(*hash.getIf<std::string>())) {
                paths.push_back(logical);
            }
        }
        std::vector<CachedFile> results(paths.size());
        ludork::standard::parallelFiles(paths.size(), [&](std::size_t i) {
            checkCancelled(stop);
            results[i] = readFile(paths[i]);
        });
        for (std::size_t i = 0; i < paths.size(); ++i) {
            files.emplace(paths[i], std::move(results[i]));
        }
    }
    const auto read = [&](const std::string& logical) -> const CachedFile& {
        const auto [position, inserted] = files.try_emplace(logical);
        if (inserted) {
            position->second = readFile(logical);
        }
        return position->second;
    };
    const auto verified = [&](const std::string& logical,
                              const std::string& hash) -> const CachedFile* {
        if (!cachePath(logical) || !validHash(hash)) {
            return nullptr;
        }
        const auto& value = read(logical);
        return value.exists && value.hash == hash ? &value : nullptr;
    };
    const auto recordOutput = [&](const std::string& logical,
                                  const std::string& hash) {
        const auto [claim, inserted] =
            claimedPaths.emplace(ludork::standard::lowercase(logical), logical);
        if (!inserted && claim->second != logical) {
            throw std::runtime_error(
                "Shader output paths differ only by case: " + claim->second +
                " and " + logical);
        }
        const auto found = outputHashes.find(logical);
        if (found != outputHashes.end() &&
            *found->second.getIf<std::string>() != hash) {
            throw std::runtime_error("Shader output path collision: " +
                                     logical);
        }
        outputHashes.insert_or_assign(logical, RuntimeData(hash));
    };
    const auto remember = [&](const std::string& logical,
                              const std::string& bytes,
                              const std::string& hash) {
        recordOutput(logical, hash);
        const auto& existing = read(logical);
        if (!existing.exists || existing.hash != hash) {
            changed.insert_or_assign(physical(userDataRoot, logical), bytes);
        }
        return hash;
    };
    const auto encodeOutput = [&](const std::string& logical,
                                  const std::string& bytes, bool encrypted) {
        const auto encoded = encode(bytes, logical, encrypted);
        return remember(logical, encoded, ludork::standard::sha256(encoded));
    };
    const auto retain = [&](const std::string& logical,
                            const CachedFile& file) {
        return remember(logical, file.bytes, file.hash);
    };
    std::set<std::string> programKeys;
    std::vector<ProgramPreparation> plans;
    plans.reserve(inputs.size());
    bool needsCompilation = false;
#ifdef __EMSCRIPTEN__
    auto sliceStart = std::chrono::steady_clock::now();
    const auto yieldIfNeeded = [&sliceStart] {
        if (std::chrono::steady_clock::now() - sliceStart >=
            std::chrono::milliseconds(4)) {
            ludork::standard::BackgroundTask::yield();
            sliceStart = std::chrono::steady_clock::now();
        }
    };
#else
    const auto yieldIfNeeded = ludork::standard::BackgroundTask::yield;
#endif
    for (const auto& input : inputs) {
        yieldIfNeeded();
        checkCancelled(stop);
        if (input.source.stages.empty()) {
            throw std::invalid_argument(
                "Cannot prepare an empty shader program");
        }
        const auto programKey = ShaderCache::key(input);
        if (!programKeys.insert(programKey).second) {
            throw std::invalid_argument("Duplicate shader program: " +
                                        input.source.stages.front().name);
        }
        auto& plan = plans.emplace_back();
        plan.key = programKey;
        auto& program = plan.program;
        program = input;
        std::set<ShaderTranslator::Stage> present;
        for (const auto& stage : program.source.stages) {
            if (!present.insert(stage.stage).second) {
                throw std::invalid_argument("Repeated shader stage: " +
                                            stage.name);
            }
        }
        if (program.source.sfmlVertexLayout) {
            for (auto source : {ShaderTranslator::defaultVertex(),
                                ShaderTranslator::defaultFragment()}) {
                if (!present.contains(source.stage)) {
                    program.source.stages.push_back(std::move(source));
                }
            }
        }
        const auto translationIdentity = ludork::standard::sha256(
            stringifyJSON(describe(program, true)) +
            ShaderTranslator::fingerprint() + extension);
        const auto& old = field(field(previous, "programs"), programKey);
        const bool sameTranslation =
            cache_record::text(old, "translation") == translationIdentity;
        bool needsTranslation = !sameTranslation;
        auto& stages = plan.stages;
        for (const auto& source : program.source.stages) {
            StagePreparation stage;
            stage.source = &source;
            stage.sourceHash = ludork::standard::sha256(source.text);
            stage.record =
                &field(field(old, "stages"),
                       std::to_string(static_cast<int>(source.stage)));
            const auto& saved = *stage.record;
            const bool builtin = source.name.starts_with(
                "/Game/Assets/Shaders/Builtin/Runtime/");
            const bool variant = input.source.stages.size() > 1 || builtin ||
                                 !input.source.sfmlVertexLayout;
            stage.encrypted = input.encryptedStages.contains(source.stage) ||
                              (builtin && encryptSources);
            stage.target = targetPath(source.name, stage.encrypted, extension,
                                      programKey, variant);
            const auto* savedEncrypted =
                cache_record::find<bool>(saved, "targetEncrypted");
            const auto* finalEncrypted =
                cache_record::find<bool>(saved, "encrypted");
            if (savedEncrypted) {
                stage.savedTarget = targetPath(source.name, *savedEncrypted,
                                               extension, programKey, variant);
                if (cache_record::text(saved, "target") == stage.savedTarget) {
                    stage.targetFile =
                        verified(stage.savedTarget,
                                 cache_record::text(saved, "targetHash"));
                    if (backend == sf::GraphicsBackend::DirectX &&
                        finalEncrypted && !*finalEncrypted &&
                        cache_record::text(saved, "path") ==
                            stage.savedTarget + ".dxbc") {
                        stage.binaryFile =
                            verified(cache_record::text(saved, "path"),
                                     cache_record::text(saved, "hash"));
                        if (stage.binaryFile &&
                            !stage.binaryFile->bytes.starts_with("DXBC")) {
                            stage.binaryFile = nullptr;
                        }
                    }
                }
            }
            const bool metadataValid =
                validBindings(saved) &&
                cache_record::text(saved, "source") == source.name &&
                cache_record::text(saved, "sourceHash") == stage.sourceHash;
            stage.output.entryPoint = cache_record::text(saved, "entry");
            stage.contentHash = cache_record::text(saved, "targetContentHash");
            if (backend == sf::GraphicsBackend::DirectX) {
                if (metadataValid || stage.binaryFile) {
                    stage.compilation = compilationIdentity(
                        compiler, source.stage, stage.output.entryPoint,
                        stage.contentHash);
                }
                if (cache_record::text(old, "compiler") != compiler ||
                    cache_record::text(saved, "compilation") !=
                        stage.compilation) {
                    stage.binaryFile = nullptr;
                }
                needsCompilation = needsCompilation || !stage.binaryFile;
            }
            if (!sameTranslation || !metadataValid || !stage.targetFile) {
                needsTranslation = true;
            } else {
                if (backend != sf::GraphicsBackend::DirectX ||
                    stage.savedTarget != stage.target || !stage.binaryFile) {
                    try {
                        stage.output.text =
                            decode(stage.targetFile->bytes, stage.savedTarget,
                                   *savedEncrypted);
                        if (ludork::standard::sha256(stage.output.text) !=
                            stage.contentHash) {
                            needsTranslation = true;
                        }
                    } catch (const std::exception&) {
                        needsTranslation = true;
                    }
                }
            }
            stages.push_back(std::move(stage));
        }
        plan.needsTranslation = needsTranslation;
        plan.translation = translationIdentity;
        needsCompilation = needsCompilation || needsTranslation;
    }
    if (onPlannedWithLocks) {
        onPlannedWithLocks(needsCompilation);
    }
    std::deque<CachedFile> compiledBinaries;
    const double restoreStart =
        needsCompilation
            ? compilePrograms(plans, compiledBinaries, language, compiler,
                              profile, pool, stop, progress)
            : 0.1;
    std::size_t completed = 0;
    for (auto& plan : plans) {
        yieldIfNeeded();
        checkCancelled(stop);
        const auto& input = inputs[completed];
        const auto& programKey = plan.key;
        const auto& translationIdentity = plan.translation;
        auto& stages = plan.stages;
        const bool generated = plan.needsTranslation;
        RuntimeData::Map stageRecords;
        StoredProgram result;
        result.options = input.options;
        for (auto& stage : stages) {
            checkCancelled(stop);
            const auto& source = *stage.source;
            const auto& saved = *stage.record;
            auto& output = stage.output;
            const std::string targetHash =
                !generated && stage.savedTarget == stage.target
                    ? retain(stage.target, *stage.targetFile)
                    : encodeOutput(stage.target, output.text, stage.encrypted);
            std::string finalPath = stage.target;
            std::string bytes;
            std::string hash = targetHash;
            bool finalEncrypted = stage.encrypted;
            if (backend == sf::GraphicsBackend::DirectX) {
                finalPath += ".dxbc";
                finalEncrypted = false;
                bytes = stage.binaryFile->bytes;
                hash = retain(finalPath, *stage.binaryFile);
            } else {
                bytes = std::move(output.text);
            }
            RuntimeData::Map values;
            if (!generated) {
                values = *saved.getIf<RuntimeData::Map>();
            }
            const StructuredArchive::Writer writer(values, "Shader stage");
            writer.field("source", source.name);
            writer.field("sourceHash", stage.sourceHash);
            writer.field("target", stage.target);
            writer.field("targetHash", targetHash);
            writer.field("targetEncrypted", stage.encrypted);
            writer.field("targetContentHash", stage.contentHash);
            writer.field("entry", output.entryPoint);
            writer.field("path", finalPath);
            writer.field("hash", hash);
            writer.field("encrypted", finalEncrypted);
            writer.field("compilation", stage.compilation);
            if (generated) {
                RuntimeData::Array aliases, transforms;
                aliases.reserve(output.uniformAliases.size());
                for (const auto& alias : output.uniformAliases) {
                    aliases.push_back(StructuredArchive::tuple(
                        "aliases", alias.name, alias.translatedName));
                }
                transforms.reserve(output.samplerCoordinateTransforms.size());
                for (const auto& transform :
                     output.samplerCoordinateTransforms) {
                    transforms.push_back(StructuredArchive::tuple(
                        "samplerTransforms", transform.name,
                        transform.uniformName));
                }
                writer.field("aliases", RuntimeData(std::move(aliases)));
                writer.field("samplerTransforms",
                             RuntimeData(std::move(transforms)));
                writer.field("glslMatrixLayout", output.glslMatrixLayout);
            }
            writer.field("bindingsHash",
                         ludork::standard::sha256(stringifyJSON(
                             bindingRecord(RuntimeData(values)))));
            RuntimeData record(std::move(values));
            appendBindings(record, result.options);
            stageRecords.emplace(std::to_string(static_cast<int>(source.stage)),
                                 std::move(record));
            result.stages.push_back(
                {source.stage, finalPath, hash, finalEncrypted});
            result.bytes.emplace(source.stage, std::move(bytes));
            output = {};
        }
        Program configured = input;
        configured.options = result.options;
        result.shader = create(configured, result.bytes);
        prewarmProgram(input, result.shader);
        prepared.emplace(programKey, std::move(result));
        RuntimeData::Map programFields;
        const StructuredArchive::Writer programWriter(programFields,
                                                      "Shader program");
        programWriter.field("translation", translationIdentity);
        programWriter.field("compiler", compiler);
        programWriter.field("stages", RuntimeData(std::move(stageRecords)));
        records.emplace(programKey, RuntimeData(std::move(programFields)));
        progress(restoreStart + (0.9 - restoreStart) *
                                    static_cast<double>(++completed) /
                                    static_cast<double>(inputs.size()));
    }
    plans.clear();
    compiledBinaries.clear();
    checkCancelled(stop);
    verifyInputs(inputs, stop);
    std::set<std::filesystem::path> obsolete;
    if (const auto* oldOutputs =
            cache_record::find<RuntimeData::Map>(previous, "outputs")) {
        for (const auto& [logical, hashValue] : *oldOutputs) {
            if (outputHashes.contains(logical) ||
                !logical.starts_with("/Game/Assets/Shaders/") ||
                !cachePath(logical)) {
                continue;
            }
            const auto* hash = hashValue.getIf<std::string>();
            if (hash && verified(logical, *hash)) {
                obsolete.insert(physical(userDataRoot, logical));
            }
        }
    }
    const auto alternateRecord =
        directory / (encryptMetadata ? "ShaderCache.json" : "ShaderCache.ldc");
    CacheFiles::requireOrdinary(alternateRecord);
    if (std::filesystem::is_regular_file(alternateRecord)) {
        obsolete.insert(alternateRecord);
    }
    RuntimeData::Map cache;
    const StructuredArchive::Writer writer(cache, "Shader cache");
    writer.field("programs", RuntimeData(std::move(records)));
    writer.field("outputs", RuntimeData(std::move(outputHashes)));
    const RuntimeData record(std::move(cache));
    std::vector<Output> outputs;
    for (auto& [path, bytes] : changed) {
        outputs.push_back({path, std::move(bytes), {}});
    }
    if (!record.equals(previous) ||
        !std::filesystem::is_regular_file(recordPath)) {
        outputs.push_back({recordPath, {}, record});
    }
    const bool cacheChanged = !outputs.empty() || !obsolete.empty();
    if (cacheChanged) {
        publish(userDataRoot, outputs, obsolete, stop);
    }
    ludork::standard::persistStorageIfChanged(userDataRoot, cacheChanged);
    {
        std::lock_guard lock(mutex);
        programs = std::move(prepared);
        root = userDataRoot;
        encryptShaders =
            encryptSources ||
            std::any_of(inputs.begin(), inputs.end(), [](const Program& value) {
                return !value.encryptedStages.empty();
            });
        encryptData = encryptMetadata;
    }
    progress(1.0);
}

}  // namespace ludork::runtime::graphics
