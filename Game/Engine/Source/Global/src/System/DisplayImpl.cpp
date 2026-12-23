#include <DisplayScaleLimits.hpp>
#include <Graphics.hpp>
#include <Display.hpp>
#include "DisplayImpl.hpp"
#include "Platform/NativeDisplay.hpp"
#include "Platform/NativeInputMethod.hpp"
#include "Platform/DesktopTextInputHost.hpp"
#include "Platform/EmbeddedTextInputHostImpl.hpp"
#if defined(SFML_SYSTEM_IOS)
#include "Platform/TextInputHostIOS.hpp"
#elif defined(__EMSCRIPTEN__)
#include "Platform/WebTextInputHost.hpp"
#include <emscripten.h>
#endif
#include <Input/TextInputService.hpp>
#include "Diagnostics/PerformanceProfiler.hpp"
#include <EngineState.hpp>
#include <GlobalRuntimeApi.hpp>
#include <Input/InputService.hpp>
#include <Manager/TextureManager.hpp>
#include <LudorkPlatform.hpp>
#ifdef SFML_SYSTEM_HARMONY
#include <SFML/Graphics/GraphicsBackend.hpp>
#include <hilog/log.h>
#endif
#include <Runtime/AssetInputStream.hpp>
#include <Runtime/AssetStore.hpp>
#include <Runtime/SfString.hpp>
#include <Runtime/WebViewHost.hpp>
#include <System/NativeDisplayHost.hpp>
#include <algorithm>
#include <chrono>
#include <cmath>
#include <iostream>
#include <stdexcept>
#include <utility>

namespace ludork::global::system_impl {
namespace {

constexpr std::chrono::milliseconds WindowResizeDebounce{150};

void drawJoystickImage(sf::RenderWindow& window, const sf::Texture& texture,
                       const sf::FloatRect& bounds) {
    sf::Sprite image(texture);
    image.setPosition(bounds.position);
    image.setScale(
        bounds.size.componentWiseDiv(sf::Vector2f(texture.getSize())));
    window.draw(image);
}

}  // namespace

void DisplayImpl::applyFrameLimit(sf::RenderWindow& window) {
    const auto configuredRate =
        static_cast<unsigned int>(std::max(0, Display::getFrameRate()));
#if defined(__EMSCRIPTEN__)
    const bool sync = Display::getVerticalSync();
    const double interval =
        sync && configuredRate ? 1000.0 / configuredRate : 0.0;
    if (interval != browserTiming_.intervalMs) {
        browserTiming_ = {};
        browserTiming_.intervalMs = interval;
    }
    window.setFramerateLimit(sync ? 0u : configuredRate);
#else
    const bool syncOnly =
        isMobileDisplay() && Display::getVerticalSync() && configuredRate >= 60;
    window.setFramerateLimit(syncOnly ? 0u : configuredRate);
#endif
}

void DisplayImpl::presentWindow() {
    window_->display();
#ifdef __EMSCRIPTEN__
    // WebContext::display waits for rAF. Use its timeline, independent of
    // callback latency, and switch clocks when hidden pages use timers.
    BrowserFrameTiming& timing = browserTiming_;
    while (timing.intervalMs > 0.0) {
        const bool hidden = EM_ASM_INT({ return document.hidden; }) != 0;
        const double now = hidden ? emscripten_get_now() : EM_ASM_DOUBLE({
            return document.timeline.currentTime || performance.now();
        });
        const double gapMs = now - std::exchange(timing.lastSampleMs, now);
        if (hidden != timing.hidden || timing.nextFrameMs == 0.0 ||
            gapMs < 0.0) {
            timing.hidden = hidden;
            timing.previousGapMs = 0.0;
            timing.nextFrameMs = now + timing.intervalMs;
            return;
        }
        // Rendering may span several refreshes. Require a second long gap
        // before widening the tolerance for a slower display.
        const double previousMs = std::exchange(timing.previousGapMs, gapMs);
        const double refreshMs =
            previousMs > 0.0 ? std::min(gapMs, previousMs) : gapMs;
        const double toleranceMs =
            std::min(refreshMs * 0.5, timing.intervalMs * 0.25);
        const double cutoffMs = now + toleranceMs;
        if (cutoffMs >= timing.nextFrameMs) {
            // If the same refresh also covers the following deadline, drop
            // the missed frame instead of carrying its time into the next one.
            if (cutoffMs >= timing.nextFrameMs + timing.intervalMs) {
                timing.nextFrameMs = now;
            }
            timing.nextFrameMs += timing.intervalMs;
            return;
        }
        window_->display();
    }
#endif
}

float DisplayImpl::windowFitScale(const sf::Vector2u& surfaceSize,
                                  const sf::Vector2u& gameSize) {
    const float scale = std::min(
        static_cast<float>(surfaceSize.x) / static_cast<float>(gameSize.x),
        static_cast<float>(surfaceSize.y) / static_cast<float>(gameSize.y));
    return std::max(DisplayScaleLimits::MINIMUM_RENDER_SCALE, scale);
}

float DisplayImpl::effectiveRenderScale(float surfaceFitScale,
                                        float maximumRenderScale) {
    const float normalizedSurfaceFitScale =
        std::max(DisplayScaleLimits::MINIMUM_RENDER_SCALE, surfaceFitScale);
    const float effectiveScale =
        maximumRenderScale > 0.0f
            ? std::min(normalizedSurfaceFitScale, maximumRenderScale)
            : normalizedSurfaceFitScale;
    return std::max(DisplayScaleLimits::MINIMUM_RENDER_SCALE, effectiveScale);
}

sf::Vector2u DisplayImpl::scaledSize(const sf::Vector2u& gameSize,
                                     float scale) {
    const float normalizedScale =
        std::max(DisplayScaleLimits::MINIMUM_RENDER_SCALE, scale);
    return {
        static_cast<unsigned int>(std::max(
            1.0f,
            std::floor(static_cast<float>(gameSize.x) * normalizedScale))),
        static_cast<unsigned int>(std::max(
            1.0f,
            std::floor(static_cast<float>(gameSize.y) * normalizedScale))),
    };
}

std::optional<float> DisplayImpl::getMaximumWindowedScale(
    const sf::Vector2u& gameSize) {
    if (gameSize.x == 0 || gameSize.y == 0 || isEmbeddedDisplay()) {
        return std::nullopt;
    }
    std::optional<sf::Vector2u> maximumSize;
    if (isMobileDisplay()) {
        maximumSize =
            ludork::global::native_display_host::getMaximumWindowedSize();
    } else {
        const std::lock_guard<std::mutex> lock(windowMutex_);
        const sf::WindowHandle windowHandle =
            window_ != nullptr && window_->isOpen() ? window_->getNativeHandle()
                                                    : sf::WindowHandle{};
        maximumSize = ludork::global::getMaximumWindowedClientSize(
            windowHandle, ludork::global::runtimeWindowStyle());
    }
    if (!maximumSize.has_value() || maximumSize->x == 0 ||
        maximumSize->y == 0) {
        return std::nullopt;
    }
    return std::min(
        static_cast<float>(maximumSize->x) / static_cast<float>(gameSize.x),
        static_cast<float>(maximumSize->y) / static_cast<float>(gameSize.y));
}

sf::Vector2u DisplayImpl::getGameSize() {
    return engineState().getGameSize();
}

void DisplayImpl::setGameSize(const sf::Vector2u& gameSize) {
    engineState().setGameSize(gameSize);
}

void DisplayImpl::finishInitialization(const sf::Vector2u& renderSize) {
    if (ludork::standard::isVirtualJoystickEnabled()) {
        joystickBase_ =
            TextureManager::load("/Game/Assets/System/VirtualJoystickBase.png");
        joystickThumb_ = TextureManager::load(
            "/Game/Assets/System/VirtualJoystickThumb.png");
    }
    observedWindowSize_ = window_->getSize();
    observedWindowClientSize_ =
        desktopFullscreen_
            ? std::nullopt
            : ludork::global::getWindowedClientSize(window_->getNativeHandle());
    updateWindowViewport(renderSize);
    if (isMobileDisplay() && isDisplayScaleConfigurable()) {
        ludork::global::native_display_host::requestDisplayScale(
            Display::getConfiguredScale(), getGameSize());
    }
}

void DisplayImpl::prepareInitialization(const std::string& title,
                                        const sf::Vector2u& gameSize,
                                        const std::string& iconPath,
                                        const std::string& cursorPath) {
    if (gameSize.x == 0 || gameSize.y == 0) {
        throw std::invalid_argument("Game size must be non-zero");
    }
    if (window_ != nullptr) {
        throw std::logic_error("Display has already been initialised");
    }
    windowTitle_ = ludork::runtime::toSfString(title);
    windowIconPath_ = iconPath;
    windowCursorPath_ = cursorPath;
    windowContextSettings_ = {};
#ifndef __EMSCRIPTEN__
    windowContextSettings_.antiAliasingLevel =
        static_cast<unsigned int>(Display::getAntiAliasingLevel());
#endif
#if defined(SFML_OPENGL_ES)
    windowContextSettings_.backend = sf::OpenGLESSettings{3, 0};
#endif
    setGameSize(gameSize);
}

void DisplayImpl::createDisplayWindow() {
    const ludork::global::RuntimeLaunchOptions& launchOptions =
        ludork::global::runtimeLaunchOptions();
    std::shared_ptr<sf::RenderWindow> window;
    inputService().setUseInjectedMouseOnly(false);

    if (isEmbeddedDisplay()) {
#if defined(_WIN32)
        if (!launchOptions.hostWindowHandle.has_value()) {
            throw std::invalid_argument("Embedded window handle is required");
        }
        window = std::make_shared<sf::RenderWindow>(
            reinterpret_cast<sf::WindowHandle>(
                launchOptions.hostWindowHandle.value()),
            windowContextSettings_);
        inputService().setUseInjectedMouseOnly(true);
#else
        throw std::runtime_error(
            "Embedded window mode is only supported on Windows");
#endif
    } else if (isMobileDisplay()) {
        window = std::make_shared<sf::RenderWindow>(
            sf::VideoMode::getDesktopMode(), windowTitle_,
            ludork::global::runtimeWindowStyle(), sf::State::Fullscreen,
            windowContextSettings_);
    } else {
#if defined(__EMSCRIPTEN__)
        desktopFullscreen_ = false;
        const sf::Vector2u windowSize = getGameSize();
#else
        const float configuredScale = Display::getConfiguredScale();
        desktopFullscreen_ = configuredScale == 0.0f;
        const sf::Vector2u windowSize =
            desktopFullscreen_ ? sf::VideoMode::getDesktopMode().size
                               : windowSizeForScale(configuredScale);
#endif
        window = std::make_shared<sf::RenderWindow>(
            sf::VideoMode(windowSize), windowTitle_,
            desktopFullscreen_ ? sf::Style::None
                               : ludork::global::runtimeWindowStyle(),
            sf::State::Windowed, windowContextSettings_);
    }

#if defined(SFML_SYSTEM_IOS)
    ludork::global::attachIosWindowScene(window->getNativeHandle());
#endif
    const float surfaceFitScale = windowFitScale(window->getSize());
    surfaceFitScale_ = surfaceFitScale;
    engineState().setScale(effectiveRenderScale(surfaceFitScale));
#if defined(SFML_OPENGL_ES)
    const auto* settings =
        std::get_if<sf::OpenGLESSettings>(&window->getSettings().backend);
    if (settings == nullptr || settings->majorVersion < 3) {
        throw std::runtime_error("Ludork requires an OpenGL ES 3.0 context");
    }
#endif
    initWindow(window);
#ifdef SFML_SYSTEM_HARMONY
    const auto activeBackend = sf::getGraphicsBackend();
    const auto& configuration = window->getSettings().backend;
    const auto logBackend = [activeBackend](const char* name,
                                            const auto& actual) {
        OH_LOG_Print(LOG_APP, LOG_INFO, 0x4C44, "Ludork-Harmony",
                     "SFML backend=%{public}s (%{public}d), "
                     "context=%{public}u.%{public}u",
                     name, static_cast<int>(activeBackend), actual.majorVersion,
                     actual.minorVersion);
    };
    if (const auto* gles = std::get_if<sf::OpenGLESSettings>(&configuration);
        activeBackend == sf::GraphicsBackend::OpenGLES && gles) {
        logBackend("OpenGL ES", *gles);
    } else if (const auto* vulkan =
                   std::get_if<sf::VulkanSettings>(&configuration);
               activeBackend == sf::GraphicsBackend::Vulkan && vulkan) {
        logBackend("Vulkan", *vulkan);
    } else {
        throw std::runtime_error(
            "HarmonyOS render window returned inconsistent graphics backend "
            "settings");
    }
#endif
}

void DisplayImpl::initializeInput() {
    ludork::runtime::webview::attachWindow(window_->getNativeHandle());
    setInputMethodDisabled(true);
#if defined(SFML_SYSTEM_IOS)
    ludork::engine::text_input::service().setHost(
        ludork::global::createIosTextInputHost(window_->getNativeHandle()));
#elif defined(__EMSCRIPTEN__)
    ludork::engine::text_input::service().setHost(
        ludork::global::createWebTextInputHost(window_->getNativeHandle()));
#elif defined(_WIN32) || defined(SFML_SYSTEM_MACOS)
    if (isEmbeddedDisplay()) {
        ludork::engine::text_input::service().setHost(
            std::make_shared<ludork::global::EmbeddedTextInputHostImpl>());
    } else {
        ludork::engine::text_input::service().setHost(
            ludork::global::createDesktopTextInputHost(*window_));
    }
#endif
    inputService().initializeNativePolling();
}

void DisplayImpl::initWindow(const std::shared_ptr<sf::RenderWindow>& window) {
    if (window == nullptr) {
        throw std::invalid_argument("System window cannot be nil");
    }
    ludork::runtime::webview::detachWindow();
    {
        const std::lock_guard<std::mutex> lock(windowMutex_);
        window_ = window;
    }
    applyWindowPresentationSettings();
}

std::shared_ptr<sf::RenderWindow> DisplayImpl::getWindow() {
    const std::lock_guard<std::mutex> lock(windowMutex_);
    return window_;
}

bool DisplayImpl::isEmbeddedDisplay() {
    return ludork::global::runtimeLaunchOptions().windowMode ==
           ludork::global::RuntimeWindowMode::Embedded;
}

bool DisplayImpl::isMobileDisplay() {
    return ludork::standard::isMobileDevice();
}

bool DisplayImpl::isDisplayScaleConfigurable() {
#if defined(__EMSCRIPTEN__)
    return false;
#else
    if (isEmbeddedDisplay()) {
        return false;
    }
    if (!isMobileDisplay()) {
        return true;
    }
    return ludork::global::native_display_host::isDisplayScaleConfigurable();
#endif
}

float DisplayImpl::windowFitScale(const sf::Vector2u& size) {
    return windowFitScale(size, getGameSize());
}

float DisplayImpl::effectiveRenderScale(float surfaceFitScale) {
    return effectiveRenderScale(surfaceFitScale,
                                Graphics::getMaximumRenderScale());
}

sf::Vector2u DisplayImpl::windowSizeForScale(float scale) {
    return scaledSize(getGameSize(), scale);
}

sf::Vector2u DisplayImpl::renderSizeForScale(float scale) {
    return windowSizeForScale(scale);
}

void DisplayImpl::applyWindowPresentationSettings() {
    if (window_ == nullptr) {
        return;
    }
#ifdef __EMSCRIPTEN__
    browserTiming_ = {};
#endif
    applyFrameLimit(*window_);
    window_->setVerticalSyncEnabled(Display::getVerticalSync());
    window_->clear(isEmbeddedDisplay() ? sf::Color::Transparent
                                       : sf::Color::Black);
    if (!isMobileDisplay() && !windowIconPath_.empty()) {
        std::unique_ptr<ludork::runtime::AssetInputStream> iconStream =
            ludork::runtime::assetStore().open(windowIconPath_);
        sf::Image icon;
        if (!icon.loadFromStream(*iconStream)) {
            throw std::runtime_error("Failed to load window icon: " +
                                     windowIconPath_);
        }
        window_->setIcon(icon);
    }
    cursor_.reset();
    if (isMobileDisplay() || windowCursorPath_.empty()) {
        return;
    }
    if (!ludork::runtime::assetStore().exists(windowCursorPath_)) {
        return;
    }
    try {
        std::unique_ptr<ludork::runtime::AssetInputStream> cursorStream =
            ludork::runtime::assetStore().open(windowCursorPath_);
        sf::Image cursorImage;
        if (!cursorImage.loadFromStream(*cursorStream)) {
            throw std::runtime_error("Failed to load cursor image");
        }
        cursor_ = std::make_unique<sf::Cursor>(
            cursorImage.getPixelsPtr(), cursorImage.getSize(), sf::Vector2u{});
        window_->setMouseCursor(*cursor_);
    } catch (const std::exception& exception) {
        std::cerr << "Failed to create cursor from " << windowCursorPath_
                  << ": " << exception.what() << '\n';
    }
}

void DisplayImpl::recreateDesktopWindow(bool fullscreen,
                                        const sf::Vector2u& size) {
    const std::lock_guard<std::mutex> lock(windowMutex_);
    if (window_ == nullptr || isEmbeddedDisplay() || isMobileDisplay()) {
        return;
    }
    ludork::runtime::webview::detachWindow();
    ludork::engine::text_input::service().setHost(nullptr);
    ludork::global::restoreNativeInputMethod();
    window_->create(
        sf::VideoMode(size), windowTitle_,
        fullscreen ? sf::Style::None : ludork::global::runtimeWindowStyle(),
        sf::State::Windowed, windowContextSettings_);
    desktopFullscreen_ = fullscreen;
    if (fullscreen) {
        window_->setPosition({0, 0});
    }
    applyWindowPresentationSettings();
    setInputMethodDisabled(inputMethodDisabled_);
    inputService().onWindowRecreated(*window_);
    initializeInput();
}

void DisplayImpl::replaceWindowedDesktopWindow(
    const sf::Vector2u& size,
    const ludork::global::WindowedFramePlacement* placement) {
    const std::shared_ptr<sf::RenderWindow> previousWindow = getWindow();
    if (previousWindow == nullptr || isEmbeddedDisplay() || isMobileDisplay()) {
        return;
    }
    ludork::runtime::webview::detachWindow();
    ludork::engine::text_input::service().setHost(nullptr);
    ludork::global::restoreNativeInputMethod();
    const std::shared_ptr<sf::RenderWindow> replacement =
        std::make_shared<sf::RenderWindow>(sf::VideoMode(size), windowTitle_,
                                           ludork::global::runtimeWindowStyle(),
                                           sf::State::Windowed,
                                           windowContextSettings_);
    {
        const std::lock_guard<std::mutex> lock(windowMutex_);
        window_ = replacement;
        desktopFullscreen_ = false;
        if (placement != nullptr) {
            ludork::global::setWindowedFramePlacement(
                window_->getNativeHandle(), *placement);
        }
        applyWindowPresentationSettings();
        setInputMethodDisabled(inputMethodDisabled_);
        inputService().onWindowRecreated(*window_);
        initializeInput();
    }
}

void DisplayImpl::updateWindowViewport(const sf::Vector2u& renderSize) {
    if (window_ == nullptr) {
        return;
    }
    const sf::Vector2u windowSize = window_->getSize();
    if (windowSize.x == 0 || windowSize.y == 0 || renderSize.x == 0 ||
        renderSize.y == 0) {
        inputService().setVirtualJoystickLayout({}, 1.0f, {}, {});
        return;
    }
    const float fit = std::min(
        static_cast<float>(windowSize.x) / static_cast<float>(renderSize.x),
        static_cast<float>(windowSize.y) / static_cast<float>(renderSize.y));
    const sf::Vector2f contentSize{
        static_cast<float>(renderSize.x) * fit,
        static_cast<float>(renderSize.y) * fit,
    };
    const sf::Vector2f windowSizeFloat{static_cast<float>(windowSize.x),
                                       static_cast<float>(windowSize.y)};
    const sf::Vector2f offset = (windowSizeFloat - contentSize) / 2.0f;
    sf::View view(sf::Vector2f(renderSize) / 2.0f, sf::Vector2f(renderSize));
    view.setViewport(sf::FloatRect(
        {offset.x / windowSizeFloat.x, offset.y / windowSizeFloat.y},
        {contentSize.x / windowSizeFloat.x,
         contentSize.y / windowSizeFloat.y}));
    window_->setView(view);
    if (ludork::standard::isVirtualJoystickEnabled()) {
        inputService().setVirtualJoystickLayout(
            windowSize,
            ludork::global::surfacePixelRatio(window_->getNativeHandle()),
            window_->getViewport(view), getGameSize());
    }
    const sf::Vector2i viewportPosition{
        static_cast<int>(std::ceil(offset.x)),
        static_cast<int>(std::ceil(offset.y)),
    };
    const sf::Vector2i viewportSize{
        std::max(0, static_cast<int>(std::floor(contentSize.x))),
        std::max(0, static_cast<int>(std::floor(contentSize.y))),
    };
    inputService().setPointerViewport(
        sf::IntRect(viewportPosition, viewportSize));
}

std::optional<float> DisplayImpl::applyConfiguredScale(float scale) {
#if defined(__EMSCRIPTEN__)
    static_cast<void>(scale);
    return std::nullopt;
#else
    if (window_ == nullptr || isEmbeddedDisplay()) {
        return std::nullopt;
    }
    if (isMobileDisplay()) {
        if (isDisplayScaleConfigurable()) {
            ludork::global::native_display_host::requestDisplayScale(
                scale, getGameSize());
        }
        return std::nullopt;
    }
    const bool fullscreen = scale == 0.0f;
    sf::Vector2u targetSize = fullscreen ? sf::VideoMode::getDesktopMode().size
                                         : windowSizeForScale(scale);
    std::optional<sf::Vector2u> clientSize;
    if (fullscreen != desktopFullscreen_) {
        recreateDesktopWindow(fullscreen, targetSize);
        if (!fullscreen) {
            clientSize = ludork::global::getWindowedClientSize(
                window_->getNativeHandle());
        }
    } else if (!fullscreen) {
#if defined(SFML_SYSTEM_MACOS)
        const std::optional<ludork::global::WindowedFramePlacement> placement =
            ludork::global::getWindowedFramePlacement(
                window_->getNativeHandle());
        replaceWindowedDesktopWindow(
            targetSize, placement.has_value() ? &*placement : nullptr);
#else
        window_->setSize(targetSize);
#endif
        clientSize =
            ludork::global::getWindowedClientSize(window_->getNativeHandle());
    }
    observedWindowSize_ = window_->getSize();
    observedWindowClientSize_ = clientSize;
    pendingResizeScale_.reset();
    pendingClientSizeChange_ = false;
    return windowFitScale(observedWindowSize_);
#endif
}

std::optional<float> DisplayImpl::observeWindowResize(
    const sf::Vector2u& renderSize) {
    if (window_ == nullptr) {
        return std::nullopt;
    }
    const sf::Vector2u size = window_->getSize();
    if (size.x == 0 || size.y == 0) {
        observedWindowSize_ = size;
        inputService().setVirtualJoystickLayout({}, 1.0f, {}, {});
        return std::nullopt;
    }
    const auto now = std::chrono::steady_clock::now();
    if (size != observedWindowSize_) {
        const std::optional<sf::Vector2u> clientSize =
            desktopFullscreen_ ? std::nullopt
                               : ludork::global::getWindowedClientSize(
                                     window_->getNativeHandle());
        const bool clientSizeChanged =
            !clientSize.has_value() || clientSize != observedWindowClientSize_;
        observedWindowSize_ = size;
        observedWindowClientSize_ = clientSize;
        pendingClientSizeChange_ =
            pendingClientSizeChange_ || clientSizeChanged;
        pendingResizeScale_ = windowFitScale(size);
        lastResizeTime_ = now;
        updateWindowViewport(renderSize);
    }
    if (!pendingResizeScale_.has_value() ||
        now - lastResizeTime_ < WindowResizeDebounce) {
        return std::nullopt;
    }
    float scale = *pendingResizeScale_;
    pendingResizeScale_.reset();
#if defined(SFML_SYSTEM_MACOS)
    if (pendingClientSizeChange_ && !isEmbeddedDisplay() &&
        !desktopFullscreen_) {
        const std::optional<sf::Vector2u> clientSize =
            ludork::global::getWindowedClientSize(window_->getNativeHandle());
        if (clientSize.has_value()) {
            const std::optional<ludork::global::WindowedFramePlacement>
                placement = ludork::global::getWindowedFramePlacement(
                    window_->getNativeHandle());
            replaceWindowedDesktopWindow(
                *clientSize, placement.has_value() ? &*placement : nullptr);
            observedWindowSize_ = window_->getSize();
            const std::optional<sf::Vector2u> replacedClientSize =
                ludork::global::getWindowedClientSize(
                    window_->getNativeHandle());
            observedWindowClientSize_ = replacedClientSize;
            scale = windowFitScale(observedWindowSize_);
        }
    }
#endif
    pendingClientSizeChange_ = false;
    return scale;
}

void DisplayImpl::setInputMethodDisabled(bool disabled) {
    inputMethodDisabled_ = disabled;
    if (window_ == nullptr ||
        ludork::global::runtimeLaunchOptions().windowMode ==
            ludork::global::RuntimeWindowMode::Embedded) {
        return;
    }
    ludork::global::setNativeInputMethodDisabled(
        window_->getNativeHandle(),
        disabled && !ludork::engine::text_input::service().isEditing());
}

DisplayImpl::Presentation DisplayImpl::present() {
    if (window_ == nullptr) {
        return Presentation::Unavailable;
    }
#if defined(SFML_SYSTEM_MACOS)
    if (!isEmbeddedDisplay() && !desktopFullscreen_) {
        const sf::Vector2u windowSize = window_->getSize();
        const bool liveResizing = ludork::global::isNativeWindowLiveResizing(
            window_->getNativeHandle());
        if (liveResizing || windowSize != observedWindowSize_) {
            const std::optional<sf::Vector2u> clientSize =
                ludork::global::getWindowedClientSize(
                    window_->getNativeHandle());
            if (liveResizing || !clientSize.has_value() ||
                clientSize != observedWindowClientSize_) {
                pendingResizeScale_ =
                    windowFitScale(clientSize.value_or(windowSize));
                lastResizeTime_ = std::chrono::steady_clock::now();
            }
            return Presentation::Resizing;
        }
        if (pendingResizeScale_.has_value()) {
            return Presentation::Resizing;
        }
    }
#endif
    if (joystickBase_ && joystickThumb_ &&
        inputService().getVirtualJoystickBounds()) {
        const sf::View sceneView = window_->getView();
        window_->setView(
            sf::View(sf::FloatRect({}, sf::Vector2f(window_->getSize()))));
        const auto [base, thumb] =
            inputService().getVirtualJoystickScreenBounds();
        drawJoystickImage(*window_, *joystickBase_, base);
        drawJoystickImage(*window_, *joystickThumb_, thumb);
        window_->setView(sceneView);
    }
    if (PerformanceProfiler::isEnabled()) {
        const auto presentStart = std::chrono::steady_clock::now();
        presentWindow();
        PerformanceProfiler::addPresentWait(
            std::chrono::duration<double, std::milli>(
                std::chrono::steady_clock::now() - presentStart)
                .count());
    } else {
        presentWindow();
    }
    return Presentation::Submitted;
}

sf::Time DisplayImpl::remainingResizeDelay() const {
    if (!pendingResizeScale_ || window_ == nullptr ||
        window_->getSize() != observedWindowSize_) {
        return sf::Time::Zero;
    }
    const auto remaining = lastResizeTime_ + WindowResizeDebounce -
                           std::chrono::steady_clock::now();
    return std::max(
        sf::Time::Zero,
        sf::Time(
            std::chrono::duration_cast<std::chrono::microseconds>(remaining)));
}

void DisplayImpl::clearWindow() {
    if (window_ != nullptr) {
        window_->clear(isEmbeddedDisplay() ? sf::Color::Transparent
                                           : sf::Color::Black);
    }
}

bool DisplayImpl::isOpen() const {
    const std::lock_guard<std::mutex> lock(windowMutex_);
    return window_ != nullptr && window_->isOpen();
}

void DisplayImpl::requestConfiguredScale(float scale) {
    const std::lock_guard<std::mutex> lock(pendingSettingsMutex_);
    pendingConfiguredScale_ = scale;
}

std::optional<float> DisplayImpl::takeConfiguredScale() {
    std::optional<float> scale;
    {
        const std::lock_guard<std::mutex> lock(pendingSettingsMutex_);
        scale = std::exchange(pendingConfiguredScale_, std::nullopt);
    }
    if (isMobileDisplay() && !isEmbeddedDisplay() &&
        ludork::global::native_display_host::takeDisplayScaleRestoreRequest() &&
        !scale.has_value()) {
        scale = Display::getConfiguredScale();
    }
    return scale;
}

void DisplayImpl::requestRenderTargetRebuild() {
    const std::lock_guard<std::mutex> lock(pendingSettingsMutex_);
    pendingRenderTargetRebuild_ = true;
}

bool DisplayImpl::takeRenderTargetRebuild() {
    const std::lock_guard<std::mutex> lock(pendingSettingsMutex_);
    return std::exchange(pendingRenderTargetRebuild_, false);
}

float DisplayImpl::getSurfaceFitScale() const {
    return surfaceFitScale_;
}

void DisplayImpl::setSurfaceFitScale(float scale) {
    surfaceFitScale_ = scale;
}

void DisplayImpl::applyFrameRate() {
    const std::shared_ptr<sf::RenderWindow> window = getWindow();
    if (window != nullptr) {
        applyFrameLimit(*window);
    }
}

void DisplayImpl::applyVerticalSync() {
    const std::shared_ptr<sf::RenderWindow> window = getWindow();
    if (window != nullptr) {
        window->setVerticalSyncEnabled(Display::getVerticalSync());
        applyFrameLimit(*window);
    }
}

void DisplayImpl::reset() {
#ifdef __EMSCRIPTEN__
    browserTiming_ = {};
#endif
    inputService().setVirtualJoystickLayout({}, 1.0f, {}, {});
    joystickBase_.reset();
    joystickThumb_.reset();
    {
        const std::lock_guard<std::mutex> lock(pendingSettingsMutex_);
        pendingConfiguredScale_.reset();
        pendingRenderTargetRebuild_ = false;
    }
    pendingResizeScale_.reset();
    pendingClientSizeChange_ = false;
    surfaceFitScale_ = 1.0f;
    observedWindowSize_ = {};
    observedWindowClientSize_.reset();
    desktopFullscreen_ = false;
    inputMethodDisabled_ = true;
}

void DisplayImpl::shutdown() noexcept {
    ludork::runtime::webview::detachWindow();
    ludork::engine::text_input::service().setHost(nullptr);
    ludork::global::restoreNativeInputMethod();
    std::shared_ptr<sf::RenderWindow> previousWindow;
    {
        const std::lock_guard<std::mutex> lock(windowMutex_);
        previousWindow = std::move(window_);
    }
    reset();
    previousWindow.reset();
    cursor_.reset();
    windowTitle_.clear();
    windowIconPath_.clear();
    windowCursorPath_.clear();
    windowContextSettings_ = {};
    lastResizeTime_ = {};
}

DisplayImpl& displayImpl() {
    static DisplayImpl instance;
    return instance;
}

}  // namespace ludork::global::system_impl
