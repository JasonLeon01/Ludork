#include <GlobalRuntimeApi.hpp>

#include "System/Diagnostics/PerformanceProfiler.hpp"

#include <CustomParticles/CommonTipController.hpp>
#include <Display.hpp>
#include <EditorCommandServices.hpp>
#include <EngineState.hpp>
#include <LudorkGenerated/EditorProtocolConstants.hpp>
#include <Panorama/PanoramaController.hpp>
#include <Manager/ActorAudioBridge.hpp>
#include <Manager/AudioManager.hpp>
#include <Manager/FontManager.hpp>
#include <Manager/ShaderManager.hpp>
#include <Manager/TextureManager.hpp>
#include <Manager/TimeManager.hpp>
#include <Manager/UiAudioBridge.hpp>
#include <RuntimeSession.hpp>
#include <Server.hpp>
#include <SFML/Graphics/RenderWindow.hpp>
#include <SFML/Window/Event.hpp>
#include <SFML/Window/WindowEnums.hpp>
#include <System.hpp>
#include <UIManager.hpp>
#include <VideoPlayback.hpp>
#include <Weather/WeatherController.hpp>

namespace {

ludork::global::RuntimeLaunchOptions launchOptions;

bool pumpEditorWindow() {
    const auto window = Display::getWindow();
    if (!window) {
        return true;
    }
    while (const auto event = window->pollEvent()) {
        if (event->is<sf::Event::Closed>()) {
            return false;
        }
    }
    return window->isOpen();
}

void registerEditorCommands(lua_State* state) {
    ludork::standard::registerEditorCommandModule(
        state, "GlobalCore", "System", "exit",
        ludork::standard::EditorCommandHandler::Shutdown);
    ludork::standard::registerEditorCommandBoolControlHandler(
        state, ludork::generated::editor::BridgePerformanceMonitor,
        &PerformanceProfiler::setEnabled);
    ludork::standard::setEditorPauseHandlers(
        state,
        {&TimeManager::setEditorPaused, &pumpEditorWindow, []() noexcept {
             engineState().setGameRunning(false);
         }});
}

void unregisterEditorCommands(lua_State* state) noexcept {
    ludork::standard::setEditorPauseHandlers(state, {});
    ludork::standard::unregisterEditorCommandBoolControlHandler(
        state, ludork::generated::editor::BridgePerformanceMonitor);
    ludork::standard::unregisterEditorCommandModule(
        state, "GlobalCore", ludork::standard::EditorCommandHandler::Shutdown);
}

}  // namespace

void initializeGlobalLifecycle(lua_State* state) {
    ludork::standard::registerRuntimeCleanup(state, ludork::global::shutdown);
    PerformanceProfiler::setEnabled(false);
    System::initializeRuntimeSession();
    TextureManager::initialize();
    ludork::global::initializeServer();
    AudioManager::initialize(state);
    initializeActorAudioBridge();
    initializeUiAudioBridge();
    initializeVideoPlayback();
    registerEditorCommands(state);
}

namespace ludork::global {

void setRuntimeLaunchOptions(const RuntimeLaunchOptions& options) noexcept {
    launchOptions = options;
}

const RuntimeLaunchOptions& runtimeLaunchOptions() noexcept {
    return launchOptions;
}

std::uint32_t runtimeWindowStyle() noexcept {
    return sf::Style::Titlebar | sf::Style::Close;
}

void shutdown(lua_State* state) noexcept {
    ludork::standard::LuaExecutionScope execution(state);
    if (!execution.active()) {
        return;
    }
    unregisterEditorCommands(execution.state());
    shutdownServer();
    ludork::standard::LuaExecutionPause pause;
    shutdownVideoPlayback();
    System::shutdownRuntime();
    PerformanceProfiler::shutdown();
    UIManager::shutdown();
    WeatherController::shutdown();
    PanoramaController::shutdown();
    shutdownUiAudioBridge();
    AudioManager::shutdown();
    CommonTipController::shutdown();
    FontManager::clear();
    ShaderManager::clear();
    TextureManager::clear();
    TimeManager::shutdown();
    shutdownActorAudioBridge();
    System::shutdownConfiguration();
}

}  // namespace ludork::global
