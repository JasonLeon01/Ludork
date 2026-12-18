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
#include <Runtime/RuntimeDataReader.hpp>
#include <Utils/ShaderLoader.hpp>
#include <FileWorkers.hpp>

#include <algorithm>
#include <array>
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
        } else if (path.extension() == ".json" || path.extension() == ".ldc") {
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
    collectDocuments("Data/Materials", documents, check);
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

std::string logicalShaderPath(const std::string& path) {
    for (const std::string_view extension : {".vertc", ".fragc", ".geomc"}) {
        if (path.ends_with(extension)) {
            return path.substr(0, path.size() - 1);
        }
    }
    return path.ends_with(".vert") || path.ends_with(".frag") ||
                   path.ends_with(".geom")
               ? path
               : std::string{};
}

ludork::runtime::graphics::ShaderTranslator::Stage stageFor(
    const std::string& path) {
    if (path.ends_with(".vert")) {
        return ludork::runtime::graphics::ShaderTranslator::Stage::Vertex;
    }
    if (path.ends_with(".geom")) {
        return ludork::runtime::graphics::ShaderTranslator::Stage::Geometry;
    }
    return ludork::runtime::graphics::ShaderTranslator::Stage::Fragment;
}

ludork::runtime::graphics::ShaderCache::Program readProgram(
    const std::vector<std::string>& paths,
    const std::map<std::string, ShaderLoader::ShaderSourceResult>& sources) {
    ludork::runtime::graphics::ShaderCache::Program program;
    for (const auto& path : paths) {
        const auto& source = sources.at(path);
        const auto stage = stageFor(path);
        program.inputHashes.emplace(path, source.sourceHash);
        if (source.resolvedPath.ends_with("c")) {
            program.encryptedStages.insert(stage);
        }
        program.source.stages.push_back({stage, source.source, path});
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
    const std::string settingsPath = "Data/RuntimeSettings.json";
    if (dataExists(settingsPath)) {
        const auto settings = loadData(settingsPath);
        const auto& fields =
            ludork::runtime::value_reader::requireMap(settings, settingsPath);
        encryptShaders = ludork::runtime::value_reader::requireBool(
            ludork::runtime::value_reader::requireValue(
                fields, "encryptShaders", settingsPath),
            settingsPath);
        encryptData = ludork::runtime::value_reader::requireBool(
            ludork::runtime::value_reader::requireValue(fields, "encryptData",
                                                        settingsPath),
            settingsPath);
    }
    std::set<std::string> sources;
    for (const auto& path :
         ludork::runtime::assetStore().listFiles("/Game/Assets/Shaders")) {
        if (stop.load()) {
            throw std::runtime_error("Shader preparation was cancelled");
        }
        if (path.starts_with("/Game/Assets/Shaders/MaterialGenerated/") ||
            path.starts_with("/Game/Assets/Shaders/.ShaderCache-") ||
            path.starts_with("/Game/Assets/Shaders/.MaterialGenerated-")) {
            continue;
        }
        const auto logical = logicalShaderPath(path);
        if (!logical.empty() &&
            !logical.starts_with("/Game/Assets/Shaders/Builtin/Runtime/")) {
            sources.insert(logical);
        }
    }
    std::vector<ludork::runtime::graphics::ShaderCache::Program> programs;
    std::set<std::string> explicitStages;
    for (const auto& paths : additionalPrograms) {
        for (const auto& path : paths) {
            explicitStages.insert(path);
        }
    }
    std::set<std::string> allPaths(sources);
    allPaths.insert(explicitStages.begin(), explicitStages.end());
    const std::vector<std::string> paths(allPaths.begin(), allPaths.end());
    std::vector<ShaderLoader::ShaderSourceResult> results(paths.size());
    ludork::standard::parallelFiles(paths.size(), [&](std::size_t i) {
        if (stop.load()) {
            throw std::runtime_error("Shader preparation was cancelled");
        }
        results[i] = ShaderLoader::readSource(paths[i]);
        if (!results[i]) {
            throw std::runtime_error(results[i].error);
        }
    });
    std::map<std::string, ShaderLoader::ShaderSourceResult> contents;
    for (std::size_t i = 0; i < paths.size(); ++i) {
        contents.emplace(paths[i], std::move(results[i]));
    }
    std::set<std::string> pairedVertices;
    for (const auto& path : sources) {
        if (!path.ends_with(".frag") || explicitStages.contains(path)) {
            continue;
        }
        const auto vertex = path.substr(0, path.size() - 5) + ".vert";
        if (sources.contains(vertex) && !explicitStages.contains(vertex)) {
            programs.push_back(readProgram({vertex, path}, contents));
            pairedVertices.insert(vertex);
        } else {
            programs.push_back(readProgram({path}, contents));
        }
    }
    for (const auto& path : sources) {
        if (!path.ends_with(".frag") && !pairedVertices.contains(path) &&
            !explicitStages.contains(path)) {
            if (path.ends_with(".geom")) {
                throw std::invalid_argument(
                    "Geometry shader requires a complete additionalPrograms "
                    "entry: " +
                    path);
            }
            programs.push_back(readProgram({path}, contents));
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
    for (const auto& paths : additionalPrograms) {
        if (paths.empty()) {
            throw std::invalid_argument(
                "Additional shader programs must contain at least one stage");
        }
        programs.push_back(readProgram(paths, contents));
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
