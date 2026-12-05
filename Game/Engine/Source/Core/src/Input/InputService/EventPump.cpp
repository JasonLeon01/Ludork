#include "InputImpl.hpp"
#include "InputThresholds.hpp"
#include <CoreShared/JoystickDevice.hpp>
#include <Input/InjectedInputEvent.hpp>

#include "Platform/PlatformInputBridge.hpp"
#if defined(__EMSCRIPTEN__)
#include "Platform/WebInputBridge.hpp"
#endif

#include <EngineState.hpp>
#include <Input/TextInputService.hpp>

#include <SFML/Window/Mouse.hpp>

#include <algorithm>
#include <array>
#include <charconv>
#include <cmath>
#include <limits>
#include <string_view>
#include <utility>

namespace ludork::engine::input_impl {

namespace {

using Key = sf::Keyboard::Key;

Key resolveKeyCode(Key key, sf::Keyboard::Scancode scan) {
    if (key != Key::Unknown) {
        return key;
    }
    if (scan == sf::Keyboard::Scancode::Unknown) {
        return key;
    }
    const Key localized = sf::Keyboard::localize(scan);
    return localized == Key::Unknown ? key : localized;
}

sf::Keyboard::Scancode scanFromCode(int code) {
    if (code < 0 ||
        static_cast<unsigned int>(code) >= sf::Keyboard::ScancodeCount) {
        return sf::Keyboard::Scancode::Unknown;
    }
    return static_cast<sf::Keyboard::Scancode>(code);
}

int parseDecimal(std::string_view value) {
    if (value.empty()) {
        return -1;
    }
    int result = 0;
    for (const char character : value) {
        if (character < '0' || character > '9') {
            return -1;
        }
        result = result * 10 + character - '0';
    }
    return result;
}

constexpr float TouchDragThreshold = 8.0f;

ludork::engine::text_input::SessionId parseSession(const std::string& value) {
    ludork::engine::text_input::SessionId id = 0;
    const auto result =
        std::from_chars(value.data(), value.data() + value.size(), id);
    return result.ec == std::errc{} && result.ptr == value.data() + value.size()
               ? id
               : 0;
}

}  // namespace

std::atomic_bool InputEventPumpImpl::pendingSystemCancel_{false};

void InputEventPumpImpl::requestSystemCancel() noexcept {
    pendingSystemCancel_.store(true, std::memory_order_release);
}

sf::Keyboard::Key InputImpl::keyFromName(const std::string& name) {
    if (name.size() == 1 && name[0] >= 'A' && name[0] <= 'Z') {
        return static_cast<Key>(static_cast<int>(Key::A) + name[0] - 'A');
    }
    if (name.size() == 4 && name.starts_with("Num") && name[3] >= '0' &&
        name[3] <= '9') {
        return static_cast<Key>(static_cast<int>(Key::Num0) + name[3] - '0');
    }
    if (name.size() == 7 && name.starts_with("Numpad") && name[6] >= '0' &&
        name[6] <= '9') {
        return static_cast<Key>(static_cast<int>(Key::Numpad0) + name[6] - '0');
    }
    if (name.starts_with('F')) {
        const int number = parseDecimal(std::string_view(name).substr(1));
        if (number >= 1 && number <= 15) {
            return static_cast<Key>(static_cast<int>(Key::F1) + number - 1);
        }
    }

    static constexpr std::array namedKeys = {
        std::pair{"Escape", Key::Escape},
        std::pair{"LControl", Key::LControl},
        std::pair{"LShift", Key::LShift},
        std::pair{"LAlt", Key::LAlt},
        std::pair{"LSystem", Key::LSystem},
        std::pair{"RControl", Key::RControl},
        std::pair{"RShift", Key::RShift},
        std::pair{"RAlt", Key::RAlt},
        std::pair{"RSystem", Key::RSystem},
        std::pair{"Menu", Key::Menu},
        std::pair{"LBracket", Key::LBracket},
        std::pair{"RBracket", Key::RBracket},
        std::pair{"Semicolon", Key::Semicolon},
        std::pair{"Comma", Key::Comma},
        std::pair{"Period", Key::Period},
        std::pair{"Apostrophe", Key::Apostrophe},
        std::pair{"Slash", Key::Slash},
        std::pair{"Backslash", Key::Backslash},
        std::pair{"Grave", Key::Grave},
        std::pair{"Equal", Key::Equal},
        std::pair{"Hyphen", Key::Hyphen},
        std::pair{"Space", Key::Space},
        std::pair{"Enter", Key::Enter},
        std::pair{"Backspace", Key::Backspace},
        std::pair{"Tab", Key::Tab},
        std::pair{"PageUp", Key::PageUp},
        std::pair{"PageDown", Key::PageDown},
        std::pair{"End", Key::End},
        std::pair{"Home", Key::Home},
        std::pair{"Insert", Key::Insert},
        std::pair{"Delete", Key::Delete},
        std::pair{"Add", Key::Add},
        std::pair{"Subtract", Key::Subtract},
        std::pair{"Multiply", Key::Multiply},
        std::pair{"Divide", Key::Divide},
        std::pair{"Left", Key::Left},
        std::pair{"Right", Key::Right},
        std::pair{"Up", Key::Up},
        std::pair{"Down", Key::Down},
        std::pair{"Pause", Key::Pause},
    };
    const auto iterator = std::find_if(namedKeys.begin(), namedKeys.end(),
                                       [&name](const auto& entry) {
                                           return entry.first == name;
                                       });
    return iterator == namedKeys.end() ? Key::Unknown : iterator->second;
}

sf::Mouse::Button InputImpl::mouseButtonFromName(const std::string& name) {
    if (name == InjectedInputEvent::BUTTON_RIGHT) {
        return sf::Mouse::Button::Right;
    }
    if (name == InjectedInputEvent::BUTTON_MIDDLE) {
        return sf::Mouse::Button::Middle;
    }
    if (name == InjectedInputEvent::BUTTON_EXTRA1) {
        return sf::Mouse::Button::Extra1;
    }
    if (name == InjectedInputEvent::BUTTON_EXTRA2) {
        return sf::Mouse::Button::Extra2;
    }
    return sf::Mouse::Button::Left;
}

std::string InputImpl::toUtf8(char32_t codepoint) {
    if (codepoint > 0x10FFFF || (codepoint >= 0xD800 && codepoint <= 0xDFFF)) {
        codepoint = 0xFFFD;
    }
    const sf::U8String bytes = sf::String(codepoint).toUtf8();
    return {reinterpret_cast<const char*>(bytes.data()), bytes.size()};
}

void InputImpl::consumePendingSystemCancel() {
    if (!InputEventPumpImpl::pendingSystemCancel_.exchange(
            false, std::memory_order_acq_rel)) {
        return;
    }
    if (isInputCaptured()) {
        return;
    }
    if (ludork::engine::text_input::service().blocksGameplay()) {
        ludork::engine::text_input::service().execute(
            ludork::engine::text_input::Command::Cancel);
        return;
    }
    abortTwoFingerCancel();
    cancelTouchGesture();
    setKeyPulse(Key::Escape, sf::Keyboard::Scancode::Escape, {});
}

void InputImpl::setFocused(bool focused) {
    if (eventPump_.focused_ == focused) {
        return;
    }
    eventPump_.focused_ = focused;
    if (focused) {
        eventPump_.focusGained_ = true;
        return;
    }
    eventPump_.focusLost_ = true;
    virtualJoystick_.releasePointers();
    if (!ludork::engine::text_input::service().isModal()) {
        ludork::engine::text_input::service().close();
    }
    abortTwoFingerCancel();
    cancelTouchGesture();
    pointer_.mouseButtonPressed_ = false;
    pointer_.mouseButtonReleased_ = false;
    pointer_.mousePressedEvents_.clear();
    pointer_.mouseReleasedEvents_.clear();
    pointer_.mouseTriggers_.clear();
    pointer_.pendingMouseTriggerReleases_.clear();
    pointer_.touchTravelDistance_ = 0.0f;
    pointer_.touchDragged_ = false;
    pointer_.touchGestureSuppressed_ = true;
    pointer_.primaryTouchFinger_.reset();
    pointer_.touchFingers_.clear();
    pointer_.touchActive_ = false;
    pointer_.touchTrigger_ = {};
    clearKeyboardState();
}

void InputImpl::injectEvent(const InjectedInputEvent& event) {
    const std::lock_guard<std::mutex> lock(eventPump_.injectedEventsMutex_);
    eventPump_.injectedEvents_.push_back(event);
}

void InputImpl::setUseInjectedMouseOnly(bool value) {
    eventPump_.useInjectedMouseOnly_ = value;
    if (!value) {
        pointer_.injectedPixel_.reset();
        pointer_.injectedTransitionPending_.reset();
    }
}

void InputImpl::setPointerViewport(std::optional<sf::IntRect> viewport) {
    pointer_.viewport_ = std::move(viewport);
    if (!eventPump_.useInjectedMouseOnly_ ||
        !pointer_.injectedPixel_.has_value() ||
        eventPump_.activeWindow_ == nullptr) {
        return;
    }
    const bool inside = acceptsPointerPixel(*pointer_.injectedPixel_);
    if (!pointer_.injectedTransitionPending_.has_value()) {
        if (inside != pointer_.insideViewport_) {
            pointer_.injectedTransitionPending_ = inside;
        }
    } else if (inside == !*pointer_.injectedTransitionPending_) {
        pointer_.injectedTransitionPending_.reset();
    }
    pointer_.insideViewport_ = inside;
    pointer_.mousePosition_ =
        pixelToWorld(*eventPump_.activeWindow_, *pointer_.injectedPixel_);
}

void InputImpl::onWindowRecreated(sf::RenderWindow& window) {
    virtualJoystick_.releasePointers();
#if defined(__EMSCRIPTEN__)
    modal_.cancelNativeTouchGesture();
    ludork::engine::platform_input::detachWebInput();
    ludork::engine::platform_input::attachWebInput(window);
#endif
    ludork::engine::text_input::service().close();
    resetFrameState();
    clearKeyboardState();
    pointer_.mouseTriggers_.clear();
    pointer_.touchActive_ = false;
    pointer_.touchPosition_.reset();
    pointer_.touchTrigger_ = {};
    pointer_.touchTravelDistance_ = 0.0f;
    pointer_.touchDragged_ = false;
    pointer_.touchGestureSuppressed_ = false;
    pointer_.primaryTouchFinger_.reset();
    pointer_.touchFingers_.clear();
    pointer_.touchCancelMouseActive_ = false;
    pointer_.touchCancelMouseReleasePending_.reset();
    pointer_.injectedPixel_.reset();
    pointer_.injectedTransitionPending_.reset();
    eventPump_.focused_ =
        ludork::engine::platform_input::hasWindowFocus(window);
    eventPump_.activeWindow_ = &window;
    pointer_.insideViewport_ =
        acceptsPointerPixel(sf::Mouse::getPosition(window));
    window.setMouseCursorVisible(eventPump_.currentInputType_ ==
                                 InputType::Mouse);
}

void InputImpl::processPlatformScrollEvents(sf::RenderWindow& window) {
    if (!ludork::engine::platform_input::isScrollCaptureAvailable()) {
        return;
    }
    const std::vector<ludork::engine::platform_input::ScrollEvent> events =
        ludork::engine::platform_input::consumeScrollEvents(window);
    if (events.empty()) {
        return;
    }
    pointer_.mouseWheelScrolled_ = false;
    pointer_.mouseWheel_.reset();
    pointer_.mouseWheelDelta_ = 0.0f;
    pointer_.mouseWheelPrecise_ = false;
    pointer_.mouseWheelPosition_.reset();
    if (isInputCaptured() || eventPump_.useInjectedMouseOnly_ ||
        !ludork::engine::platform_input::hasWindowFocus(window)) {
        return;
    }
    for (const ludork::engine::platform_input::ScrollEvent& event : events) {
        updatePointerViewportState(event.position);
        if (!acceptsPointerPixel(event.position)) {
            continue;
        }
        observeInputHintEvent(sf::Event::MouseWheelScrolled{
            sf::Mouse::Wheel::Vertical, event.delta.y, event.position});
        observeInputHintEvent(sf::Event::MouseWheelScrolled{
            sf::Mouse::Wheel::Horizontal, event.delta.x, event.position});
        const sf::Vector2i position = pixelToWorld(window, event.position);
        recordMouseWheel(sf::Mouse::Wheel::Vertical, event.delta.y, position,
                         event.precise);
        recordMouseWheel(sf::Mouse::Wheel::Horizontal, event.delta.x, position,
                         event.precise);
    }
}

void InputImpl::processInjectedEvents() {
    std::deque<InjectedInputEvent> events;
    {
        const std::lock_guard<std::mutex> lock(eventPump_.injectedEventsMutex_);
        events.swap(eventPump_.injectedEvents_);
    }
    while (!events.empty()) {
        const InjectedInputEvent event = std::move(events.front());
        events.pop_front();
        sf::Keyboard::Key key = sf::Keyboard::Key::Unknown;
        sf::Keyboard::Scancode scan = sf::Keyboard::Scancode::Unknown;
        if (event.type == InjectedInputEvent::KEY_PRESSED ||
            event.type == InjectedInputEvent::KEY_RELEASED) {
            setFocused(true);
            key = keyFromName(event.key);
            scan = scanFromCode(event.scan);
            if (scan == sf::Keyboard::Scancode::Unknown &&
                key != sf::Keyboard::Key::Unknown) {
                scan = sf::Keyboard::delocalize(key);
            }
            key = resolveKeyCode(key, scan);
        }
        const sf::Mouse::Button button = mouseButtonFromName(event.button);
        if (event.type == InjectedInputEvent::KEY_PRESSED) {
            observeInputHintEvent(
                sf::Event::KeyPressed{key, scan, event.alt, event.control,
                                      event.shift, event.system});
        } else if (event.type == InjectedInputEvent::MOUSE_MOVED) {
            observeInputHintEvent(sf::Event::MouseMoved{{event.x, event.y}});
        } else if (event.type == InjectedInputEvent::MOUSE_BUTTON_PRESSED) {
            observeInputHintEvent(
                sf::Event::MouseButtonPressed{button, {event.x, event.y}});
        } else if (event.type == InjectedInputEvent::MOUSE_WHEEL_SCROLLED) {
            observeInputHintEvent(sf::Event::MouseWheelScrolled{
                sf::Mouse::Wheel::Vertical, event.delta, {event.x, event.y}});
        }
        const sf::Vector2i pixel{event.x, event.y};
        const bool acceptsConfirmation =
            eventPump_.focused_ &&
            (event.type != InjectedInputEvent::MOUSE_BUTTON_PRESSED ||
             acceptsPointerPixel(pixel));
        modal_.observeInjectedEvent(event, key, scan, button,
                                    acceptsConfirmation);
        if (isInputCaptured() &&
            event.type != InjectedInputEvent::FOCUS_GAINED &&
            event.type != InjectedInputEvent::FOCUS_LOST) {
            continue;
        }
        const InputModifiers modifiers{event.alt, event.control, event.shift,
                                       event.system};
        const sf::Vector2i position =
            eventPump_.activeWindow_ == nullptr
                ? pixel
                : pixelToWorld(*eventPump_.activeWindow_, pixel);
        if (event.type == InjectedInputEvent::MOUSE_MOVED ||
            event.type == InjectedInputEvent::MOUSE_BUTTON_PRESSED ||
            event.type == InjectedInputEvent::MOUSE_BUTTON_RELEASED ||
            event.type == InjectedInputEvent::MOUSE_WHEEL_SCROLLED ||
            event.type == InjectedInputEvent::MOUSE_ENTERED) {
            pointer_.injectedPixel_ = pixel;
        }
        if (event.type == InjectedInputEvent::TEXT_ENTERED ||
            event.type == InjectedInputEvent::TEXT_PREEDIT ||
            event.type == InjectedInputEvent::TEXT_COMPOSITION) {
            ludork::engine::text_input::TextInputService& service =
                ludork::engine::text_input::service();
            service.pump();
            const ludork::engine::text_input::SessionId id =
                parseSession(event.session);
            if (event.type == InjectedInputEvent::TEXT_ENTERED) {
                const bool validScalar =
                    event.unicode >= 32 && event.unicode != 127 &&
                    event.unicode <= 0x10FFFF &&
                    !(event.unicode >= 0xD800 && event.unicode <= 0xDFFF);
                if (!validScalar) {
                    continue;
                }
                observeInputHintEvent(sf::Event::TextEntered{
                    static_cast<char32_t>(event.unicode)});
                if (service.getState(id) != nullptr) {
                    service.processEvent(sf::Event::TextEntered{
                        static_cast<char32_t>(event.unicode)});
                } else if (event.session.empty() && eventPump_.focused_ &&
                           !service.blocksGameplay()) {
                    keyboard_.enteredText_ +=
                        toUtf8(static_cast<char32_t>(event.unicode));
                }
            } else if (event.type == InjectedInputEvent::TEXT_PREEDIT &&
                       event.preeditCaret >= 0) {
                service.setPreedit(
                    id, event.text,
                    static_cast<std::size_t>(event.preeditCaret));
            } else if (event.type == InjectedInputEvent::TEXT_COMPOSITION) {
                service.setComposing(id, event.composing);
            }
        } else if (event.type == InjectedInputEvent::KEY_PRESSED) {
            if (!ludork::engine::text_input::service().processEvent(
                    sf::Event::KeyPressed{key, scan, event.alt, event.control,
                                          event.shift, event.system})) {
                setKeyPressed(key, scan, modifiers);
            }
        } else if (event.type == InjectedInputEvent::KEY_RELEASED) {
            if (!ludork::engine::text_input::service().processEvent(
                    sf::Event::KeyReleased{key, scan, event.alt, event.control,
                                           event.shift, event.system})) {
                setKeyReleased(key, scan, modifiers);
            }
        } else if (event.type == InjectedInputEvent::MOUSE_MOVED) {
            processMouseMoved(pixel, position);
        } else if (event.type == InjectedInputEvent::MOUSE_BUTTON_PRESSED) {
            processMouseButtonPressed(button, pixel, position);
        } else if (event.type == InjectedInputEvent::MOUSE_BUTTON_RELEASED) {
            processMouseButtonReleased(button, pixel, position);
        } else if (event.type == InjectedInputEvent::MOUSE_WHEEL_SCROLLED) {
            processMouseWheel(sf::Mouse::Wheel::Vertical, event.delta, pixel,
                              position);
        } else if (event.type == InjectedInputEvent::FOCUS_GAINED) {
            setFocused(true);
        } else if (event.type == InjectedInputEvent::FOCUS_LOST) {
            setFocused(false);
        } else if (event.type == InjectedInputEvent::MOUSE_ENTERED) {
            updatePointerViewportState(pixel);
        } else if (event.type == InjectedInputEvent::MOUSE_LEFT) {
            pointer_.injectedPixel_.reset();
            pointer_.injectedTransitionPending_.reset();
            updatePointerViewportState(false);
            if (pointer_.mouseTriggers_.empty()) {
                const int outside = std::numeric_limits<int>::lowest() / 2;
                pointer_.mousePosition_ = {outside, outside};
                pointer_.mouseMoved_ = false;
                pointer_.mouseMovedDelta_.reset();
            }
        }
    }
}

bool InputImpl::processNativeEvent(sf::RenderWindow& window,
                                   const sf::Event& event) {
    observeInputHintEvent(event);
    if (event.is<sf::Event::Closed>()) {
        window.close();
    }
    if (const auto* device = event.getIf<sf::Event::JoystickDisconnected>()) {
        clearJoystickDevice(device->joystickId);
        joystick_.disconnected_ = true;
    }
    if (const auto* device = event.getIf<sf::Event::JoystickConnected>()) {
        clearJoystickDevice(device->joystickId);
        joystick_.connected_ = true;
        ludork::engine::joystick_device::synchronize();
    }
    const auto* pressedJoystick =
        event.getIf<sf::Event::JoystickButtonPressed>();
    const auto* releasedJoystick =
        event.getIf<sf::Event::JoystickButtonReleased>();
    const auto* movedJoystick = event.getIf<sf::Event::JoystickMoved>();
    if ((pressedJoystick &&
         !sf::Joystick::isConnected(pressedJoystick->joystickId)) ||
        (releasedJoystick &&
         !sf::Joystick::isConnected(releasedJoystick->joystickId)) ||
        (movedJoystick &&
         !sf::Joystick::isConnected(movedJoystick->joystickId))) {
        return true;
    }
    if (const auto* button = event.getIf<sf::Event::JoystickButtonPressed>()) {
        ludork::engine::joystick_device::activity(button->joystickId);
    }
    if (const auto* axis = event.getIf<sf::Event::JoystickMoved>();
        axis != nullptr &&
        ((axis->axis == sf::Joystick::Axis::X ||
          axis->axis == sf::Joystick::Axis::Y) &&
             std::abs(axis->position) >= StickDeadZone ||
         (axis->axis == sf::Joystick::Axis::PovX ||
          axis->axis == sf::Joystick::Axis::PovY) &&
             std::abs(axis->position) >= DpadActivationThreshold)) {
        ludork::engine::joystick_device::activity(axis->joystickId);
    }
    if (!eventPump_.useInjectedMouseOnly_ &&
        (event.is<sf::Event::FocusLost>() ||
         event.is<sf::Event::FocusGained>())) {
#if defined(__EMSCRIPTEN__)
        setFocused(ludork::engine::platform_input::hasWindowFocus(window));
#else
        setFocused(event.is<sf::Event::FocusGained>());
#endif
    }
    std::optional<sf::Vector2i> touchPixel;
#if defined(__EMSCRIPTEN__)
    if (event.is<sf::Event::TouchEnded>() &&
        ludork::engine::platform_input::consumeWebTouchCancellation()) {
        abortTwoFingerCancel();
        cancelTouchGesture();
        modal_.cancelNativeTouchGesture();
    }
#endif
    if (const auto* touch = event.getIf<sf::Event::TouchBegan>()) {
        touchPixel = touch->position;
    } else if (const auto* touch = event.getIf<sf::Event::TouchMoved>()) {
        touchPixel = touch->position;
    } else if (const auto* touch = event.getIf<sf::Event::TouchEnded>()) {
        touchPixel = touch->position;
    }
    const bool stickPointer =
        ludork::standard::isVirtualJoystickEnabled() &&
        virtualJoystick_.consume(
            event,
            eventPump_.focused_ && !isInputCaptured() &&
                !ludork::engine::text_input::service().blocksGameplay() &&
                !(touchPixel ? pointer_.touchBlocked_
                             : pointer_.mouseBlocked_));
    if (touchPixel.has_value()) {
        modal_.observeNativeTouch(
            event, pixelToWorld(window, *touchPixel),
            !stickPointer && eventPump_.focused_ &&
                (!event.is<sf::Event::TouchBegan>() ||
                 acceptsPointerPixel(*touchPixel)),
            TouchDragThreshold * engineState().getScale());
    }
    const auto* mousePress = event.getIf<sf::Event::MouseButtonPressed>();
    if (!modal_.observeNativeEvent(
            event,
            !eventPump_.useInjectedMouseOnly_ &&
                ludork::engine::platform_input::hasWindowFocus(window),
            eventPump_.focused_,
            !stickPointer && (mousePress == nullptr ||
                              acceptsPointerPixel(mousePress->position)))) {
        return true;
    }
    if (isInputCaptured() ||
        (stickPointer &&
         (!touchPixel ||
          ludork::engine::text_input::service().blocksGameplay()))) {
        return true;
    }
    if (!stickPointer && !eventPump_.useInjectedMouseOnly_ &&
        ludork::engine::text_input::service().processEvent(event)) {
        return true;
    }
    if (!eventPump_.useInjectedMouseOnly_ &&
        !ludork::engine::platform_input::hasWindowFocus(window)) {
        return false;
    }

    if (!eventPump_.useInjectedMouseOnly_) {
        if (const sf::Event::KeyPressed* keyEvent =
                event.getIf<sf::Event::KeyPressed>()) {
            setKeyPressed(resolveKeyCode(keyEvent->code, keyEvent->scancode),
                          keyEvent->scancode,
                          {keyEvent->alt, keyEvent->control, keyEvent->shift,
                           keyEvent->system});
        }
        if (const sf::Event::KeyReleased* keyEvent =
                event.getIf<sf::Event::KeyReleased>()) {
            setKeyReleased(resolveKeyCode(keyEvent->code, keyEvent->scancode),
                           keyEvent->scancode,
                           {keyEvent->alt, keyEvent->control, keyEvent->shift,
                            keyEvent->system});
        }
        if (const sf::Event::MouseWheelScrolled* mouseEvent =
                event.getIf<sf::Event::MouseWheelScrolled>()) {
            processMouseWheel(mouseEvent->wheel, mouseEvent->delta,
                              mouseEvent->position,
                              pixelToWorld(window, mouseEvent->position));
        }
        if (const sf::Event::MouseButtonPressed* mouseEvent =
                event.getIf<sf::Event::MouseButtonPressed>()) {
            processMouseButtonPressed(
                mouseEvent->button, mouseEvent->position,
                pixelToWorld(window, mouseEvent->position));
        }
        if (const sf::Event::MouseButtonReleased* mouseEvent =
                event.getIf<sf::Event::MouseButtonReleased>()) {
            processMouseButtonReleased(
                mouseEvent->button, mouseEvent->position,
                pixelToWorld(window, mouseEvent->position));
        }
        if (const sf::Event::MouseMoved* mouseEvent =
                event.getIf<sf::Event::MouseMoved>()) {
            processMouseMoved(mouseEvent->position,
                              pixelToWorld(window, mouseEvent->position));
        }
        if (event.is<sf::Event::MouseEntered>()) {
            updatePointerViewportState(sf::Mouse::getPosition(window));
        }
        if (event.is<sf::Event::MouseLeft>()) {
            updatePointerViewportState(false);
        }
    }

    if (!pointer_.touchBlocked_) {
        if (const sf::Event::TouchBegan* touchEvent =
                event.getIf<sf::Event::TouchBegan>()) {
            if (!stickPointer && !acceptsPointerPixel(touchEvent->position)) {
                return true;
            }
            const sf::Vector2i position =
                pixelToWorld(window, touchEvent->position);
            const bool hadTrackedTouches = !pointer_.touchFingers_.empty();
            pointer_.touchFingers_[touchEvent->finger] = position;
            if (!stickPointer && !pointer_.touchBegan_ &&
                !pointer_.touchEnded_ && !hadTrackedTouches &&
                !pointer_.primaryTouchFinger_.has_value()) {
                pointer_.primaryTouchFinger_ = touchEvent->finger;
                pointer_.touchBegan_ = true;
                pointer_.touchActive_ = true;
                pointer_.touchBeganPosition_ = position;
                pointer_.touchPosition_ = position;
                pointer_.touchTravelDistance_ = 0.0f;
                pointer_.touchDragged_ = false;
                pointer_.touchGestureSuppressed_ = false;
                pointer_.touchHoldStart_ = std::chrono::steady_clock::now();
                pointer_.touchLongPressFired_ = false;
                pointer_.touchLongPressConsumed_ = false;
                ++pointer_.touchTrigger_.count;
                pointer_.touchTrigger_.handled = false;
            }
            if (pointer_.touchFingers_.size() >= 2) {
                beginTwoFingerCancel(position);
            }
        }
        if (const sf::Event::TouchMoved* touchEvent =
                event.getIf<sf::Event::TouchMoved>()) {
            const sf::Vector2i position =
                pixelToWorld(window, touchEvent->position);
            const auto finger = pointer_.touchFingers_.find(touchEvent->finger);
            if (finger != pointer_.touchFingers_.end()) {
                finger->second = position;
            }
            if (pointer_.primaryTouchFinger_.has_value() &&
                touchEvent->finger == *pointer_.primaryTouchFinger_ &&
                finger != pointer_.touchFingers_.end() &&
                pointer_.touchActive_) {
                const std::optional<sf::Vector2i> previous =
                    pointer_.touchPosition_;
                pointer_.touchMoved_ = true;
                pointer_.touchPosition_ = position;
                if (previous.has_value() && position != *previous) {
                    const sf::Vector2i delta = position - *previous;
                    pointer_.touchMovedDelta_ = delta;
                    pointer_.touchTravelDistance_ +=
                        std::hypot(static_cast<float>(delta.x),
                                   static_cast<float>(delta.y));
                    if (pointer_.touchTravelDistance_ >
                        TouchDragThreshold * engineState().getScale()) {
                        pointer_.touchDragged_ = true;
                        pointer_.touchTrigger_.handled = true;
                    }
                }
            }
        }
        if (const sf::Event::TouchEnded* touchEvent =
                event.getIf<sf::Event::TouchEnded>()) {
            const sf::Vector2i position =
                pixelToWorld(window, touchEvent->position);
            const auto finger = pointer_.touchFingers_.find(touchEvent->finger);
            const bool primaryFinger =
                pointer_.primaryTouchFinger_.has_value() &&
                touchEvent->finger == *pointer_.primaryTouchFinger_;
            const bool primaryGesture =
                primaryFinger && finger != pointer_.touchFingers_.end() &&
                pointer_.touchActive_;
            if (finger != pointer_.touchFingers_.end()) {
                pointer_.touchFingers_.erase(finger);
            }
            if (primaryGesture) {
                const std::optional<sf::Vector2i> previous =
                    pointer_.touchPosition_;
                if (previous.has_value() && position != *previous) {
                    const sf::Vector2i delta = position - *previous;
                    pointer_.touchMoved_ = true;
                    pointer_.touchMovedDelta_ = delta;
                    pointer_.touchTravelDistance_ +=
                        std::hypot(static_cast<float>(delta.x),
                                   static_cast<float>(delta.y));
                    if (pointer_.touchTravelDistance_ >
                        TouchDragThreshold * engineState().getScale()) {
                        pointer_.touchDragged_ = true;
                        pointer_.touchTrigger_.handled = true;
                    }
                }
                pointer_.touchEnded_ = true;
                pointer_.touchActive_ = false;
                pointer_.touchEndedPosition_ = position;
                pointer_.touchPosition_ = position;
                if (!pointer_.touchDragged_ &&
                    !pointer_.touchGestureSuppressed_ &&
                    !pointer_.touchLongPressConsumed_) {
                    pointer_.touchTap_ = true;
                    pointer_.touchTapPosition_ = position;
                }
                pointer_.touchTrigger_ = {};
            }
            if (primaryFinger) {
                pointer_.touchActive_ = false;
                pointer_.touchTrigger_ = {};
                pointer_.primaryTouchFinger_.reset();
            }
            if (pointer_.touchCancelMouseActive_ &&
                pointer_.touchFingers_.size() < 2) {
                endTwoFingerCancel(position);
            }
        }
    }

    if (const sf::Event::JoystickButtonPressed* joystickEvent =
            event.getIf<sf::Event::JoystickButtonPressed>()) {
        joystick_.buttonPressed_ = true;
        joystick_
            .pressedEvents_[joystickEvent->joystickId][joystickEvent->button] =
            true;
        InputTriggerEntry& entry =
            joystick_.buttonTriggers_[joystickEvent->joystickId]
                                     [joystickEvent->button];
        if (joystick_.pendingButtonReleases_[joystickEvent->joystickId].erase(
                joystickEvent->button) != 0) {
            entry = {};
        }
        ++entry.count;
    }
    if (const sf::Event::JoystickButtonReleased* joystickEvent =
            event.getIf<sf::Event::JoystickButtonReleased>()) {
        auto& buttons = joystick_.buttonTriggers_[joystickEvent->joystickId];
        const auto held = buttons.find(joystickEvent->button);
        if (held != buttons.end() && held->second.consumedUntilRelease) {
            buttons.erase(held);
            return true;
        }
        joystick_.buttonReleased_ = true;
        joystick_
            .releasedEvents_[joystickEvent->joystickId][joystickEvent->button] =
            true;
        joystick_.pendingButtonReleases_[joystickEvent->joystickId].insert(
            joystickEvent->button);
    }
    if (const sf::Event::JoystickMoved* joystickEvent =
            event.getIf<sf::Event::JoystickMoved>()) {
        joystick_.axisMoved_ = true;
        joystick_.axisEvents_[joystickEvent->joystickId][joystickEvent->axis] =
            joystickEvent->position;
        joystick_.axisStatus_[joystickEvent->joystickId][joystickEvent->axis] =
            joystickEvent->position;
    }
    if (!eventPump_.useInjectedMouseOnly_) {
        if (const sf::Event::TextEntered* textEvent =
                event.getIf<sf::Event::TextEntered>()) {
            keyboard_.enteredText_ += toUtf8(textEvent->unicode);
        }
    }
    return true;
}

void InputImpl::initializeNativePolling() {
    if (eventPump_.useInjectedMouseOnly_) {
        return;
    }
    synchronizeHintConnections();
    resolveInputHintDevice();
    static_cast<void>(sf::Keyboard::isKeyPressed(sf::Keyboard::Key::A));
    ludork::engine::platform_input::initialize();
}

bool InputImpl::isFocused() const {
    return eventPump_.focused_;
}

bool InputImpl::isFocusLost() const {
    return eventPump_.focusLost_;
}

bool InputImpl::isFocusGained() const {
    return eventPump_.focusGained_;
}

}  // namespace ludork::engine::input_impl
