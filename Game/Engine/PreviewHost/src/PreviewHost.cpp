#include "PreviewBuildInfo.hpp"
#include "PreviewHostSession.hpp"
#include "Protocol/PreviewProtocol.hpp"

#include <Runtime/RuntimeData.hpp>
#include <BatchWorkerPool.hpp>
#include <UI/UiControlAdapterRegistry.hpp>
#include <Runtime/Json.hpp>
#include <SFML/Graphics/GraphicsBackend.hpp>
#include <SFML/Graphics/RHI/Device.hpp>
#include <SFML/Window/Context.hpp>

#include <iostream>
#include <optional>
#include <stdexcept>
#include <string>

namespace {

int runPreviewHost(int argc, char** argv, std::optional<sf::Context>& context) {
    if (argc != 2 || (std::string(argv[1]) != "--stdio" &&
                      std::string(argv[1]) != "--describe" &&
                      std::string(argv[1]) != "--build-info")) {
        std::cerr << "Usage: PreviewHost --stdio|--describe|--build-info\n";
        return 2;
    }
    try {
        ludork::preview_host::configureProtocolStreams();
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
