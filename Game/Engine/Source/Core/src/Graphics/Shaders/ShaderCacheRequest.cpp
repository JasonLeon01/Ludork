#include <LudorkGenerated/ResourceFileConstants.hpp>
#include <Graphics/Shaders/ShaderCacheRequest.hpp>
#include "ShaderCacheRequestImpl.hpp"
#include "ShaderCachePreparation.hpp"

#include <Runtime/AssetStore.hpp>
#include <Runtime/Data.hpp>
#include <Graphics/Materials/MaterialGenerated.hpp>
#include <Runtime/DataStore.hpp>
#include <DataFile.hpp>
#include <Utf8Path.hpp>
#include <Runtime/Graphics/BuiltinShaders.hpp>
#include <Runtime/Graphics/GpuEmitterShaders.hpp>
#include <Runtime/Graphics/SceneLighting.hpp>
#include <Runtime/Graphics/ShaderCache.hpp>
#include <Runtime/StructuredArchive.hpp>
#include <CoreShared/ShaderPath.hpp>
#include <FileWorkers.hpp>

#include <algorithm>
#include <array>
#include <map>
#include <set>
#include <stdexcept>

namespace ludork::engine::shaders {
namespace {

void collectDocuments(const std::filesystem::path& directory,
                      std::set<std::string>& documents,
                      const std::function<void()>& check) {
    check();
    auto& store = ludork::runtime::dataStore();
    const auto status = store.stat(directory);
    if (!status) {
        return;
    }
    if (!status->directory) {
        throw std::runtime_error("Material input directory is a file: " +
                                 ludork::standard::pathToUtf8(directory));
    }
    for (const auto& child : store.listDirectory(directory)) {
        const auto path = directory / child;
        const auto entry = store.stat(path);
        if (!entry) {
            throw std::runtime_error("Material input changed during scanning");
        }
        if (entry->directory) {
            collectDocuments(path, documents, check);
        } else if (const auto ext = path.extension();
                   ext == generated::resources::DataExtension ||
                   ext == generated::resources::EncryptedDataExtension) {
            documents.insert(ludork::standard::pathToGenericUtf8(
                ludork::standard::logicalDataPath(path)));
        }
    }
}

void appendMaterials(
    std::vector<ludork::runtime::graphics::ShaderCache::Program>& programs,
    const std::atomic<bool>& stop, bool encrypted) {
    using namespace ludork::engine::materials;
    const auto check = [&] {
        if (stop.load()) {
            throw std::runtime_error("Shader preparation was cancelled");
        }
    };
    std::set<std::string> documents{""};
    collectDocuments(generated::resources::MaterialsDirectory, documents,
                     check);
    std::vector<std::string> paths(documents.begin(), documents.end());
    constexpr std::array passes{MaterialCompiler::Pass::Color,
                                MaterialCompiler::Pass::Transmission,
                                MaterialCompiler::Pass::Source};
    const auto start = programs.size();
    programs.resize(start + paths.size() * passes.size());
    ludork::standard::parallelFiles(paths.size(), [&](std::size_t index) {
        check();
        const auto material = MaterialResource::load(paths[index]);
        for (std::size_t n = 0; n < passes.size(); ++n) {
            const auto pass = passes[n];
            auto& program = programs[start + index * passes.size() + n];
            program = MaterialGenerated::shaderProgram(*material, pass);
            if (encrypted) {
                for (const auto& stage : program.source.stages) {
                    program.encryptedStages.insert(stage.stage);
                }
            }
        }
    });
}

struct ShaderInput {
    ShaderPath path;
    ShaderLoader::ShaderSourceResult source;
    bool explicitStage = false;
};

runtime::graphics::ShaderCache::Program readProgram(
    const std::vector<const ShaderInput*>& inputs) {
    runtime::graphics::ShaderCache::Program program;
    for (const auto* input : inputs) {
        const auto& path = input->path;
        const auto& source = input->source;
        const auto stage = shaderStage(path.type);
        program.inputHashes.emplace(std::make_pair(path.source, path.encrypted),
                                    source.sourceHash);
        if (source.resolvedPath == path.encrypted) {
            program.encryptedStages.insert(stage);
        }
        program.source.stages.push_back({stage, source.source, path.logical});
    }
    return program;
}

}  // namespace

ShaderCacheRequest::ShaderCacheRequest(
    const std::filesystem::path& userDataRoot,
    const std::vector<std::vector<std::string>>& additionalPrograms)
    : impl_(std::make_unique<Impl>(userDataRoot, additionalPrograms)) {}

ShaderCacheRequest::~ShaderCacheRequest() = default;

std::shared_ptr<ShaderCacheRequest> ShaderCacheRequest::create(
    const std::filesystem::path& userDataRoot,
    const std::vector<std::vector<std::string>>& additionalPrograms) {
    return std::shared_ptr<ShaderCacheRequest>(
        new ShaderCacheRequest(userDataRoot, additionalPrograms));
}

std::string ShaderCacheRequest::getStatus() const {
    std::lock_guard lock(impl_->mutex);
    return impl_->status;
}

double ShaderCacheRequest::getProgress() const {
    return impl_->progress.load();
}

void ShaderCacheRequest::getResult() const {
    std::lock_guard lock(impl_->mutex);
    if (impl_->failure) {
        std::rethrow_exception(impl_->failure);
    }
    if (impl_->status != "ready") {
        throw std::logic_error("Shader cache is " + impl_->status);
    }
}

void ShaderCacheRequest::cancel() {
    impl_->stop = true;
    if (impl_->worker.joinable()) {
        impl_->worker.join();
    }
}

ShaderCacheRequest::Impl::Impl(std::filesystem::path root,
                               std::vector<std::vector<std::string>> additional)
    : userDataRoot(std::move(root)),
      additionalPrograms(std::move(additional)),
      worker([this] {
          run();
      }) {}

ShaderCacheRequest::Impl::~Impl() {
    stop = true;
    if (worker.joinable()) {
        worker.join();
    }
}

void ShaderCacheRequest::Impl::run() noexcept {
    try {
        prepareShaderPrograms(userDataRoot, additionalPrograms, stop,
                              [this](double value) {
                                  progress = value;
                              });
        ludork::runtime::graphics::ShaderCache::savePipelineCache();
        std::lock_guard lock(mutex);
        progress = 1.0;
        status = "ready";
    } catch (...) {
        std::lock_guard lock(mutex);
        if (stop.load()) {
            status = "cancelled";
        } else {
            failure = std::current_exception();
            status = "failed";
        }
    }
}

void prepareShaderPrograms(
    const std::filesystem::path& userDataRoot,
    const std::vector<std::vector<std::string>>& additionalPrograms,
    const std::atomic<bool>& stop, const std::function<void(double)>& progress,
    const std::function<void(bool)>& onPlanned) {
    bool encryptShaders = false;
    bool encryptData = false;
    const std::string settingsPath =
        ludork::generated::resources::RuntimeSettingsPath;
    if (dataExists(settingsPath)) {
        const auto settings = loadData(settingsPath);
        const auto& fields =
            runtime::value_reader::requireMap(settings, settingsPath);
        const auto flag = [&](const std::string& key) {
            return runtime::StructuredArchive::read<bool>(
                runtime::value_reader::requireValue(fields, key, settingsPath),
                settingsPath);
        };
        encryptShaders = flag("encryptShaders");
        encryptData = flag("encryptData");
    }
    std::map<std::string, ShaderInput> inputs;
    for (const auto& path :
         ludork::runtime::assetStore().listFiles("/Game/Assets/Shaders")) {
        if (stop.load()) {
            throw std::runtime_error("Shader preparation was cancelled");
        }
        if (path.starts_with(
                ludork::generated::resources::GeneratedMaterialPrefix) ||
            path.starts_with("/Game/Assets/Shaders/.ShaderCache-") ||
            path.starts_with("/Game/Assets/Shaders/.MaterialGenerated-")) {
            continue;
        }
        if (path.starts_with("/Game/Assets/Shaders/Builtin/Runtime/")) {
            continue;
        }
        const auto shader = ShaderPath::classify(path);
        if (!shader) {
            continue;
        }
        auto [entry, inserted] =
            inputs.try_emplace(shader->logical, ShaderInput{*shader, {}});
        if (!inserted) {
            auto& actual = entry->second.path;
            (path == shader->source ? actual.source : actual.encrypted) = path;
        }
    }
    std::vector<std::vector<const ShaderInput*>> explicitPrograms;
    for (const auto& paths : additionalPrograms) {
        if (paths.empty()) {
            throw std::invalid_argument(
                "Additional shader programs must contain at least one stage");
        }
        auto& stages = explicitPrograms.emplace_back();
        for (const auto& path : paths) {
            const auto shader = ShaderPath::requested(path);
            auto& input =
                inputs.try_emplace(shader.logical, ShaderInput{shader, {}})
                    .first->second;
            input.explicitStage = true;
            stages.push_back(&input);
        }
    }
    std::vector<ShaderInput*> work;
    std::map<std::string_view, const ShaderInput*> vertices;
    for (auto& [name, input] : inputs) {
        work.push_back(&input);
        if (!input.explicitStage &&
            input.path.type == sf::Shader::Type::Vertex) {
            vertices.emplace(input.path.stem(), &input);
        }
    }
    standard::parallelFiles(work.size(), [&](std::size_t i) {
        if (stop.load()) {
            throw std::runtime_error("Shader preparation was cancelled");
        }
        auto& input = *work[i];
        input.source = readShaderSource(input.path);
        if (!input.source) {
            throw std::runtime_error(input.source.error);
        }
    });
    std::vector<runtime::graphics::ShaderCache::Program> programs;
    for (const auto* input : work) {
        if (input->explicitStage ||
            input->path.type != sf::Shader::Type::Fragment) {
            continue;
        }
        const auto vertex = vertices.find(input->path.stem());
        if (vertex != vertices.end()) {
            programs.push_back(readProgram({vertex->second, input}));
            vertices.erase(vertex);
        } else {
            programs.push_back(readProgram({input}));
        }
    }
    for (const auto* input : work) {
        if (input->explicitStage) {
            continue;
        }
        if (input->path.type == sf::Shader::Type::Geometry) {
            throw std::invalid_argument(
                "Geometry shader requires a complete additionalPrograms "
                "entry: " +
                input->path.logical);
        }
        if (input->path.type == sf::Shader::Type::Vertex &&
            vertices.contains(input->path.stem())) {
            programs.push_back(readProgram({input}));
        }
    }
    for (const auto& [kind, program] :
         ludork::runtime::graphics::BuiltinShaders::programs()) {
        programs.push_back(program);
    }
    programs.push_back(ludork::runtime::graphics::sceneLightingProgram());
    for (auto& program :
         ludork::runtime::graphics::GpuEmitterShaders::programs()) {
        programs.push_back(std::move(program));
    }
    for (const auto& stages : explicitPrograms) {
        programs.push_back(readProgram(stages));
    }
    appendMaterials(programs, stop, encryptData);
    std::set<std::string> keys;
    std::erase_if(programs, [&](const auto& program) {
        return !keys.insert(
                        ludork::runtime::graphics::ShaderCache::key(program))
                    .second;
    });
    progress(0.1);
    ludork::runtime::graphics::ShaderCache::prepare(userDataRoot, programs,
                                                    encryptShaders, encryptData,
                                                    stop, progress, onPlanned);
}

}  // namespace ludork::engine::shaders
