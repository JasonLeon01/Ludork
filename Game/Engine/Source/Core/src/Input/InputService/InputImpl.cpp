#include "InputImpl.hpp"
#include "InputThresholds.hpp"
#include <Input/TextInputService.hpp>
#include <Runtime/SfString.hpp>

#include "Platform/PlatformInputBridge.hpp"
#if defined(__EMSCRIPTEN__)
#include "Platform/WebInputBridge.hpp"
#endif
#include <CoreShared/JoystickDevice.hpp>

#include <SFML/Window/Clipboard.hpp>

#include <algorithm>
#include <cmath>
#include <utility>

namespace ludork::engine::input_impl {

VirtualJoystickImpl& InputImpl::virtualJoystick() {
    return virtualJoystick_;
}

void InputImpl::setVirtualJoystickVisible(bool visible) {
    // Stick touches also participate in two-finger Cancel and modal input.
    // Do not let a held stick turn the next scene's first tap into Cancel.
    if (!visible && !virtualJoystick_.capturedTouches().empty()) {
        for (const unsigned int finger : virtualJoystick_.capturedTouches()) {
            pointer_.touchFingers_.erase(finger);
            modal_.cancelNativeTouch(finger);
        }
        if (pointer_.touchFingers_.size() < 2) {
            abortTwoFingerCancel();
        }
    }
    virtualJoystick_.setVisible(visible);
}

bool InputImpl::isInputCaptured() const {
    return modalFrameFinished_ || modal_.captured();
}

std::shared_ptr<InputCapture> InputImpl::captureInput() {
    std::shared_ptr<InputCapture> capture = modal_.capture();
    ludork::engine::text_input::service().close();
    clearCapturedInput();
    return capture;
}

void InputImpl::setCaptureConfirmEnabled(InputCapture& capture, bool enabled) {
    modal_.setConfirmEnabled(capture, enabled);
}

bool InputImpl::consumeCaptureConfirm(InputCapture& capture) {
    return modal_.consumeConfirm(capture, eventPump_.focused_);
}

void InputImpl::clearCapturedInput() {
    for (const auto& [key, state] : keyboard_.heldKeys_) {
        static_cast<void>(state);
        modal_.suppressKey(static_cast<sf::Keyboard::Key>(key));
    }
    const bool focusLost = eventPump_.focusLost_;
    const bool focusGained = eventPump_.focusGained_;
    resetFrameState();
    eventPump_.focusLost_ = focusLost;
    eventPump_.focusGained_ = focusGained;
    clearKeyboardState();
    abortTwoFingerCancel();
    cancelTouchGesture();
    pointer_.mouseTriggers_.clear();
    pointer_.pendingMouseTriggerReleases_.clear();
    pointer_.touchFingers_.clear();
    pointer_.primaryTouchFinger_.reset();
    pointer_.touchPosition_.reset();
    pointer_.touchBeganPosition_.reset();
    clearJoystickState();
}

void InputImpl::resetFrameState() {
    restoreKeyPulses();
    for (const auto& [joystickId, buttons] : joystick_.pendingButtonReleases_) {
        const auto device = joystick_.buttonTriggers_.find(joystickId);
        if (device != joystick_.buttonTriggers_.end()) {
            for (const unsigned int button : buttons) {
                device->second.erase(button);
            }
        }
    }
    joystick_.pendingButtonReleases_.clear();
    for (const std::string& identifier : keyboard_.pendingKeyTriggerReleases_) {
        keyboard_.keyTriggers_.erase(identifier);
    }
    for (const std::string& identifier :
         keyboard_.pendingScanTriggerReleases_) {
        keyboard_.scanTriggers_.erase(identifier);
    }
    for (const int button : pointer_.pendingMouseTriggerReleases_) {
        pointer_.mouseTriggers_.erase(button);
    }
    keyboard_.pendingKeyTriggerReleases_.clear();
    keyboard_.pendingScanTriggerReleases_.clear();
    pointer_.pendingMouseTriggerReleases_.clear();
    eventPump_.hintActivities_.clear();
    eventPump_.hintConnectionsChanged_ = false;
    eventPump_.focusLost_ = false;
    eventPump_.focusGained_ = false;
    clearKeyboardFrameState();
    pointer_.mouseWheelScrolled_ = false;
    pointer_.mouseWheel_.reset();
    pointer_.mouseWheelDelta_ = 0.0f;
    pointer_.mouseWheelPrecise_ = false;
    pointer_.mouseWheelPosition_.reset();
    pointer_.mouseButtonPressed_ = false;
    pointer_.mouseButtonReleased_ = false;
    pointer_.mousePressedEvents_.clear();
    pointer_.mouseReleasedEvents_.clear();
    pointer_.mouseMoved_ = false;
    pointer_.mouseMovedDelta_.reset();
    pointer_.mouseEntered_ = false;
    pointer_.mouseLeft_ = false;
    pointer_.touchBegan_ = false;
    pointer_.touchEnded_ = false;
    pointer_.touchMoved_ = false;
    pointer_.touchBeganPosition_.reset();
    pointer_.touchLongPress_ = false;
    pointer_.touchLongPressHandled_ = false;
    pointer_.touchLongPressPosition_.reset();
    pointer_.touchTap_ = false;
    pointer_.touchTapHandled_ = false;
    pointer_.touchTapPosition_.reset();
    pointer_.touchEndedPosition_.reset();
    pointer_.touchMovedDelta_.reset();
    pointer_.touchBeganHandled_ = false;
    pointer_.touchCancelMousePressedThisFrame_ = false;
    joystick_.buttonPressed_ = false;
    joystick_.buttonReleased_ = false;
    joystick_.axisMoved_ = false;
    joystick_.connected_ = false;
    joystick_.disconnected_ = false;
    joystick_.pressedEvents_.clear();
    joystick_.releasedEvents_.clear();
    joystick_.axisEvents_.clear();
    keyboard_.enteredText_.clear();
}

void InputImpl::updateInputType(sf::WindowBase& window) {
    std::optional<InputType> next;
    if (pointer_.mouseMoved_ || pointer_.mouseButtonPressed_ ||
        pointer_.mouseWheelScrolled_) {
        next = InputType::Mouse;
    } else if (keyboard_.keyPressed_ || joystick_.buttonPressed_ ||
               !joystick_.axisTriggers_.empty()) {
        next = InputType::Gamepad;
    } else if (joystick_.axisMoved_) {
        for (const auto& [joystickId, axes] : joystick_.axisStatus_) {
            static_cast<void>(joystickId);
            if (std::any_of(axes.begin(), axes.end(), [](const auto& entry) {
                    return std::abs(entry.second) > InputActivityThreshold;
                })) {
                next = InputType::Gamepad;
                break;
            }
        }
    }
    if (next.has_value() && *next != eventPump_.currentInputType_) {
        eventPump_.currentInputType_ = *next;
        window.setMouseCursorVisible(eventPump_.currentInputType_ ==
                                     InputType::Mouse);
    }
}

void InputImpl::update(sf::RenderWindow& window, bool dispatchGameplay) {
    modalFrameFinished_ = false;
#if defined(__EMSCRIPTEN__)
    ludork::engine::platform_input::attachWebInput(window);
#endif
    eventPump_.activeWindow_ = &window;
    resetFrameState();
    if (modal_.beginFrame()) {
        ludork::engine::text_input::service().close();
        clearCapturedInput();
    }
    ludork::engine::text_input::service().beginFrame();
    consumePendingSystemCancel();
    if (pointer_.injectedTransitionPending_.has_value()) {
        if (*pointer_.injectedTransitionPending_) {
            pointer_.mouseEntered_ = true;
        } else {
            pointer_.mouseLeft_ = true;
        }
        pointer_.injectedTransitionPending_.reset();
    }
    releasePendingTwoFingerCancel();
    synchronizeHintConnections();
    processInjectedEvents();
    if (!eventPump_.useInjectedMouseOnly_) {
#if defined(__EMSCRIPTEN__)
        if (ludork::engine::platform_input::consumeWebFocusLoss()) {
            setFocused(false);
        }
#endif
        setFocused(ludork::engine::platform_input::hasWindowFocus(window));
    }

    while (const std::optional<sf::Event> event = window.pollEvent()) {
        if (!processNativeEvent(window, *event)) {
            break;
        }
    }
    processPlatformScrollEvents(window);
    for (unsigned int joystickId = 0; joystickId < sf::Joystick::Count;
         ++joystickId) {
        if (!sf::Joystick::isConnected(joystickId)) {
            clearJoystickDevice(joystickId);
        }
    }
    ludork::engine::joystick_device::synchronize();
    synchronizeHintConnections();
    resolveInputHintDevice();

    if (!isInputCaptured() && !virtualJoystick_.ownsMouse() &&
        !eventPump_.useInjectedMouseOnly_ &&
        ludork::engine::platform_input::hasWindowFocus(window)) {
        const sf::Vector2i pixel = sf::Mouse::getPosition(window);
        updatePointerViewportState(pixel);
        const sf::Vector2i polled = pixelToWorld(window, pixel);
        if (acceptsPointerPixel(pixel) || !pointer_.mouseTriggers_.empty()) {
            if (polled != pointer_.mousePosition_) {
                const sf::Vector2i previous = pointer_.mousePosition_;
                pointer_.mousePosition_ = polled;
                pointer_.mouseMoved_ = true;
                pointer_.mouseMovedDelta_ = polled - previous;
            }
        } else {
            pointer_.mousePosition_ = polled;
        }
    }

    if (keyboard_.enteredText_.size() == 1 &&
        keyboard_.enteredText_[0] == '\x16') {
        keyboard_.enteredText_ =
            ludork::runtime::fromSfString(sf::Clipboard::getString());
    }

    ludork::engine::text_input::service().pump();
    if (ludork::engine::text_input::service().blocksGameplay()) {
        virtualJoystick_.cancel();
        clearKeyboardState();
        keyboard_.enteredText_.clear();
        joystick_.buttonTriggers_.clear();
        joystick_.axisTriggers_.clear();
    }
    if (!isInputCaptured()) {
        updateTouchLongPress();
        updateJoystickDominantAxes();
        updateInputType(window);
        if (dispatchGameplay) {
            dispatchActionMappings();
        }
    }
    if (modal_.captured()) {
        clearCapturedInput();
        window.setMouseCursorVisible(true);
    } else {
        window.setMouseCursorVisible(eventPump_.currentInputType_ ==
                                     InputType::Mouse);
    }
    modal_.finishFrame();
    if (dispatchGameplay && frameCompletionCallback_) {
        frameCompletionCallback_();
    }
}

void InputImpl::finishModalInput() {
    modalFrameFinished_ = true;
}

bool InputImpl::isMouseInputMode() const {
    return eventPump_.currentInputType_ == InputType::Mouse;
}

void InputImpl::blockInput() {
    keyboard_.blocked_ = true;
    pointer_.mouseBlocked_ = true;
    joystick_.blocked_ = true;
    blockTouch();
}

void InputImpl::unblockInput() {
    keyboard_.blocked_ = false;
    pointer_.mouseBlocked_ = false;
    joystick_.blocked_ = false;
    pointer_.touchBlocked_ = false;
}

void InputImpl::setFrameCompletionCallback(std::function<void()> callback) {
    frameCompletionCallback_ = std::move(callback);
}

void InputImpl::shutdown() noexcept {
    virtualJoystick_ = {};
    modalFrameFinished_ = false;
    modal_.reset();
    ludork::engine::text_input::service().shutdown();
    InputEventPumpImpl::pendingSystemCancel_.store(false,
                                                   std::memory_order_release);
    ludork::engine::platform_input::shutdown();
    actions_.mappings_.clear();
    frameCompletionCallback_ = {};
    {
        const std::lock_guard<std::mutex> lock(eventPump_.injectedEventsMutex_);
        eventPump_.injectedEvents_.clear();
    }
    resetFrameState();
    clearKeyboardState();
    pointer_.mouseTriggers_.clear();
    abortTwoFingerCancel();
    pointer_.primaryTouchFinger_.reset();
    pointer_.touchFingers_.clear();
    pointer_.touchActive_ = false;
    pointer_.touchPosition_.reset();
    pointer_.touchTravelDistance_ = 0.0f;
    pointer_.touchDragged_ = false;
    pointer_.touchGestureSuppressed_ = false;
    pointer_.touchTrigger_ = {};
    pointer_.touchBlocked_ = false;
    pointer_.touchTapPosition_.reset();
    pointer_.viewport_.reset();
    pointer_.insideViewport_ = true;
    pointer_.injectedPixel_.reset();
    pointer_.injectedTransitionPending_.reset();
    clearJoystickState();
    ludork::engine::joystick_device::reset();
    eventPump_.activeWindow_ = nullptr;
    eventPump_.connectedJoysticks_.clear();
    eventPump_.hintDevice_ = defaultInputHintDevice();
}

InputImpl& inputImpl() {
    static InputImpl impl;
    return impl;
}

}  // namespace ludork::engine::input_impl
