#include <LudorkGenerated/ResourceFileConstants.hpp>
#include "PreviewBuildInfo.hpp"
#include "PreviewHostSession.hpp"
#include "Protocol/PreviewProtocol.hpp"

#include <Graphics/Materials/MaterialGenerated.hpp>
#include <Runtime/RuntimeData.hpp>
#include <Runtime/RuntimeDataReader.hpp>
#include <FileWorkers.hpp>
#include <BatchWorkerPool.hpp>
#include <UI/UiControlAdapterRegistry.hpp>
#include <Runtime/Json.hpp>
#include <SFML/Graphics/GraphicsBackend.hpp>
#include <SFML/Graphics/RHI/Device.hpp>
#include <SFML/Window/Context.hpp>

#include <iostream>
#include <memory>
#include <optional>
#include <stdexcept>
#include <string>
#include <utility>
#include <vector>

namespace {

RuntimeData exportMaterials(const RuntimeData& input) {
    namespace reader = ludork::runtime::value_reader;
    using namespace ludork::engine::materials;
    const auto& request = reader::requireMap(input, "material export");
    const auto& documents = reader::requireMap(
        reader::requireValue(request, "materials", "material export"),
        "materials");
    const bool includeDefault = reader::requireBool(
        reader::requireValue(request, "includeDefault", "material export"),
        "includeDefault");
    std::vector<std::string> paths;
    for (const auto& [path, document] : documents) {
        if (path.empty()) {
            throw std::invalid_argument("Missing material path");
        }
        paths.push_back(path);
    }
    if (includeDefault) {
        paths.emplace_back();
    }
    std::vector<RuntimeData> results(paths.size());
    std::vector<std::string> sourceErrors(paths.size());
    ludork::standard::parallelFiles(paths.size(), [&](std::size_t index) {
        const auto& path = paths[index];
        std::shared_ptr<const MaterialResource> material;
        try {
            material = MaterialResource::fromData(
                path.empty() ? MaterialResource::defaultDocument()
                             : documents.at(path),
                path);
        } catch (const std::invalid_argument& error) {
            if (path.empty()) {
                throw std::runtime_error(
                    std::string(
                        ludork::generated::resources::DefaultMaterialPath) +
                    ": " + error.what());
            }
            sourceErrors[index] = path + ": " + error.what();
            return;
        }
        results[index] = MaterialGenerated::compile(*material);
    });
    RuntimeData::Map output;
    for (std::size_t index = 0; index < paths.size(); ++index) {
        if (!sourceErrors[index].empty()) {
            return RuntimeData(RuntimeData::Map{
                {"error", RuntimeData(std::move(sourceErrors[index]))},
                {"materialPath", RuntimeData(paths[index])}});
        }
        output.emplace(paths[index].empty()
                           ? ludork::generated::resources::DefaultMaterialPath
                           : paths[index],
                       std::move(results[index]));
    }
    return RuntimeData(
        RuntimeData::Map{{"materials", RuntimeData(std::move(output))}});
}

int runPreviewHost(int argc, char** argv, std::optional<sf::Context>& context) {
    if (argc != 2 || (std::string(argv[1]) != "--stdio" &&
                      std::string(argv[1]) != "--describe" &&
                      std::string(argv[1]) != "--export-materials" &&
                      std::string(argv[1]) != "--build-info")) {
        std::cerr << "Usage: PreviewHost "
                     "--stdio|--describe|--build-info|--export-materials\n";
        return 2;
    }
    try {
        ludork::preview_host::configureProtocolStreams();
        if (std::string(argv[1]) == "--export-materials") {
            std::string line;
            std::getline(std::cin, line);
            try {
                std::cout << stringifyJSON(exportMaterials(parseJSONText(line)))
                          << '\n';
            } catch (const std::exception& error) {
                std::cout << stringifyJSON(RuntimeData(RuntimeData::Map{
                                 {"error", RuntimeData(error.what())}}))
                          << '\n';
            }
            std::cout.flush();
            return std::cout ? 0 : 1;
        }
        if (std::string(argv[1]) != "--stdio") {
            const std::string_view description =
                std::string(argv[1]) == "--describe"
                    ? uiControlRegistryDescription()
                    : ludork::preview_host::previewBuildInfo();
            std::cout.write(description.data(),
                            static_cast<std::streamsize>(description.size()));
            std::cout.flush();
            return std::cout ? 0 : 1;
        }
        const sf::OpenGLSettings backend{3, 2, sf::OpenGLProfile::Core};
        if (!sf::setGraphicsBackend(sf::GraphicsBackend::OpenGL, backend)) {
            throw std::runtime_error("Preview requires the OpenGL backend");
        }
        sf::ContextSettings settings;
        settings.backend = backend;
        context.emplace(settings, sf::Vector2u{1, 1});
        if (!context->setActive(true)) {
            throw std::runtime_error(
                "Preview requires an OpenGL 3.2 Core context");
        }
        ludork::preview_host::PreviewHostSession host(
            uiControlAdapterFingerprint(), uiControlRegistryHash());
        while (true) {
            const std::optional<std::string> message =
                ludork::preview_host::readMessage();
            if (!message.has_value()) {
                return 0;
            }
            try {
                ludork::preview_host::writeMessage(
                    host.handle(parseJSONText(*message)));
            } catch (const std::exception& exception) {
                ludork::preview_host::writeMessage(
                    ludork::preview_host::errorResponse(exception.what()));
            }
        }
    } catch (const std::exception& exception) {
        std::cerr << exception.what() << '\n';
        return 1;
    }
}

}  // namespace

int main(int argc, char** argv) {
    ludork::standard::BatchWorkerPool hostWorkers;
    std::optional<sf::Context> context;
    const int result = runPreviewHost(argc, argv, context);
    ludork::standard::BatchWorkerPool::shutdown();
    sf::rhi::shutdownDevice();
    return result;
}
