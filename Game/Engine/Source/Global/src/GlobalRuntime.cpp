#include <GlobalRuntimeApi.hpp>

#if defined(LUDORK_ENABLE_PERFORMANCE_MONITOR)
#include "System/Diagnostics/PerformanceProfiler.hpp"
#include "System/Diagnostics/PerformanceMonitor.hpp"
#endif

#include <CustomParticles/CommonTipController.hpp>
#include <Display.hpp>
#include <EditorCommandServices.hpp>
#include <EngineState.hpp>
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

#if LUDORK_WITH_EDITOR_BRIDGE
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
    ludork::standard::setEditorPauseHandlers(
        state,
        {&TimeManager::setEditorPaused, &pumpEditorWindow, []() noexcept {
             engineState().setGameRunning(false);
         }});
}

void unregisterEditorCommands(lua_State* state) noexcept {
    ludork::standard::setEditorPauseHandlers(state, {});
    ludork::standard::unregisterEditorCommandModule(
        state, "GlobalCore", ludork::standard::EditorCommandHandler::Shutdown);
}

#endif

}  // namespace

void initializeGlobalLifecycle(lua_State* state) {
    ludork::standard::registerRuntimeCleanup(state, ludork::global::shutdown);
    System::initializeRuntimeSession();
    TextureManager::initialize();
    ludork::global::initializeServer();
    AudioManager::initialize(state);
    initializeActorAudioBridge();
    initializeUiAudioBridge();
    initializeVideoPlayback();
#if LUDORK_WITH_EDITOR_BRIDGE
    registerEditorCommands(state);
#elif defined(LUDORK_ENABLE_PERFORMANCE_MONITOR)
    PerformanceProfiler::setEnabled(false);
    PerformanceMonitor::instance().start();
#endif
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
#if LUDORK_WITH_EDITOR_BRIDGE
    unregisterEditorCommands(execution.state());
#elif defined(LUDORK_ENABLE_PERFORMANCE_MONITOR)
    PerformanceMonitor::instance().stop();
    PerformanceProfiler::shutdown();
#endif
    shutdownServer();
    ludork::standard::LuaExecutionPause pause;
    shutdownVideoPlayback();
    System::shutdownRuntime();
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
