#include "InputImpl.hpp"
#include "InputThresholds.hpp"
#include <Input/TextInputService.hpp>
#include <Input/InputActionKey.hpp>
#include <Input/InputNamedValue.hpp>
#include <Input/JoystickButton.hpp>

#include <algorithm>
#include <cmath>
#include <utility>

namespace ludork::engine::input_impl {

namespace {

using Key = sf::Keyboard::Key;

InputActionKey keyboardKey(Key key) {
    InputActionKey result;
    result.kind = InputActionKind::Key;
    result.code = static_cast<int>(key);
    return result;
}

InputActionKey keyboardScan(sf::Keyboard::Scancode scan) {
    InputActionKey result;
    result.kind = InputActionKind::Scan;
    result.code = static_cast<int>(scan);
    return result;
}

InputActionKey joystickButton(const InputNamedValue& button) {
    InputActionKey result;
    result.kind = InputActionKind::JoystickButton;
    result.name = button.name;
    result.code = button.value;
    return result;
}

InputActionKey joystickAxis(sf::Joystick::Axis axis, float threshold,
                            const std::string& comparisonName) {
    InputActionKey result;
    result.kind = InputActionKind::JoystickAxis;
    result.code = static_cast<int>(axis);
    result.threshold = threshold;
    result.nativeComparison = &inputAxisComparisons.at(comparisonName);
    result.comparison = *result.nativeComparison;
    return result;
}

InputActionKey mouseButton(sf::Mouse::Button button) {
    InputActionKey result;
    result.kind = InputActionKind::MouseButton;
    result.code = static_cast<int>(button);
    return result;
}

InputActionKey touchTap() {
    InputActionKey result;
    result.kind = InputActionKind::TouchTap;
    return result;
}

bool repeatTrigger(InputTriggerEntry& entry,
                   std::chrono::steady_clock::time_point now, float repeatDelay,
                   float repeatInterval) {
    if (std::chrono::duration<float>(now - entry.repeatStart).count() >=
            repeatDelay &&
        std::chrono::duration<float>(now - entry.repeatLast).count() >=
            repeatInterval) {
        entry.repeatLast = now;
        return true;
    }
    return false;
}

}  // namespace

bool InputImpl::isDefaultDirectionalAxis(const InputActionKey& key) {
    if (key.kind != InputActionKind::JoystickAxis) {
        return false;
    }
    const sf::Joystick::Axis axis = static_cast<sf::Joystick::Axis>(key.code);
    const float magnitude = std::abs(key.threshold);
    if (axis == sf::Joystick::Axis::X || axis == sf::Joystick::Axis::Y) {
        return std::abs(magnitude - StickDeadZone) < AxisChangeTolerance;
    }
    if (axis == sf::Joystick::Axis::PovX || axis == sf::Joystick::Axis::PovY) {
        return std::abs(magnitude - DpadActivationThreshold) <
               AxisChangeTolerance;
    }
    return false;
}

bool InputImpl::axisMatches(float position, const InputActionKey& key) {
    return key.comparison ? key.comparison(position, key.threshold)
                          : position > key.threshold;
}

void InputImpl::dispatchActionMappings() {
    if (isInputCaptured() ||
        ludork::engine::text_input::service().blocksGameplay()) {
        return;
    }
    struct MoveAction {
        float position = 0.0f;
        InputActionCallback callback;
        RuntimeIdentityPtr object;
    };
    std::vector<MoveAction> moveActions;
    const std::vector<InputActionMapping> mappings = actions_.mappings_;
    for (const InputActionMapping& mapping : mappings) {
        if (!mapping.callback) {
            continue;
        }
        for (const InputActionKey& key : mapping.actionKeys) {
            if (isInputCaptured() ||
                ludork::engine::text_input::service().blocksGameplay()) {
                return;
            }
            if (key.kind == InputActionKind::JoystickButton) {
                if (isJoystickBlocked()) {
                    continue;
                }
                bool triggered = false;
                for (const auto& [joystickId, buttons] :
                     joystick_.pressedEvents_) {
                    const std::optional<unsigned int> raw =
                        JoystickButton::resolve(joystickId,
                                                {key.name, key.code});
                    if (!raw) {
                        continue;
                    }
                    const auto iterator = buttons.find(*raw);
                    if (iterator != buttons.end() && iterator->second) {
                        triggered = true;
                        break;
                    }
                }
                if (!triggered && mapping.triggerOnHold) {
                    triggered =
                        isAnyJoystickButtonValueDown({key.name, key.code});
                }
                if (triggered) {
                    mapping.callback(mapping.object, std::nullopt);
                }
            } else if (key.kind == InputActionKind::JoystickAxis) {
                if (isJoystickBlocked()) {
                    continue;
                }
                const sf::Joystick::Axis axis =
                    static_cast<sf::Joystick::Axis>(key.code);
                for (const auto& [joystickId, axes] : joystick_.axisStatus_) {
                    static_cast<void>(joystickId);
                    const auto iterator = axes.find(axis);
                    if (iterator != axes.end() &&
                        std::abs(iterator->second) > AxisChangeTolerance &&
                        axisMatches(iterator->second, key)) {
                        moveActions.push_back({iterator->second,
                                               mapping.callback,
                                               mapping.object});
                    }
                }
            } else if (key.kind == InputActionKind::MouseButton) {
                if (!isMouseBlocked() &&
                    (getMouseButtonPressed(
                         static_cast<sf::Mouse::Button>(key.code), false) ||
                     (mapping.triggerOnHold &&
                      isMouseButtonDown(
                          static_cast<sf::Mouse::Button>(key.code))))) {
                    mapping.callback(mapping.object, std::nullopt);
                }
            } else if (key.kind == InputActionKind::TouchTap) {
                if (isTouchTap(false)) {
                    mapping.callback(mapping.object, std::nullopt);
                }
            } else if (eventPump_.focused_ && !isKeyboardBlocked()) {
                bool triggered = false;
                const InputModifiers modifiers{};
                if (key.kind == InputActionKind::Scan) {
                    const std::string identifier = keyId(key.code, modifiers);
                    const auto iterator =
                        keyboard_.scanPressedEvents_.find(identifier);
                    triggered =
                        iterator != keyboard_.scanPressedEvents_.end() &&
                        iterator->second;
                    if (!triggered && mapping.triggerOnHold) {
                        triggered = isKeyboardScanDown(
                            static_cast<sf::Keyboard::Scancode>(key.code));
                    }
                } else if (key.kind == InputActionKind::Key) {
                    const std::string identifier = keyId(key.code, modifiers);
                    const auto iterator =
                        keyboard_.keyPressedEvents_.find(identifier);
                    triggered = iterator != keyboard_.keyPressedEvents_.end() &&
                                iterator->second;
                    if (!triggered && mapping.triggerOnHold) {
                        triggered = isKeyboardKeyDown(
                            static_cast<sf::Keyboard::Key>(key.code));
                    }
                } else if (key.kind == InputActionKind::KeyOrScan) {
                    const std::string identifier = keyId(key.code, modifiers);
                    const auto keyIterator =
                        keyboard_.keyPressedEvents_.find(identifier);
                    const auto scanIterator =
                        keyboard_.scanPressedEvents_.find(identifier);
                    const bool keyTriggered =
                        keyIterator != keyboard_.keyPressedEvents_.end() &&
                        keyIterator->second;
                    const bool scanTriggered =
                        scanIterator != keyboard_.scanPressedEvents_.end() &&
                        scanIterator->second;
                    triggered = keyTriggered || scanTriggered;
                    if (!triggered && mapping.triggerOnHold) {
                        triggered =
                            isKeyboardKeyDown(
                                static_cast<sf::Keyboard::Key>(key.code)) ||
                            isKeyboardScanDown(
                                static_cast<sf::Keyboard::Scancode>(key.code));
                    }
                }
                if (triggered) {
                    mapping.callback(mapping.object, std::nullopt);
                }
            }
        }
    }

    const auto finalAction = std::max_element(
        moveActions.begin(), moveActions.end(),
        [](const MoveAction& left, const MoveAction& right) {
            return std::abs(left.position) < std::abs(right.position);
        });
    if (!isInputCaptured() && finalAction != moveActions.end() &&
        finalAction->position != 0.0f) {
        finalAction->callback(finalAction->object, finalAction->position);
    }
}

bool InputImpl::triggerFromMap(
    std::unordered_map<std::string, InputTriggerEntry>& entries,
    const std::string& id, bool down, bool handled, float repeatDelay,
    float repeatInterval) {
    const auto iterator = entries.find(id);
    if (iterator == entries.end()) {
        return false;
    }
    InputTriggerEntry& entry = iterator->second;
    if (repeatInterval > 0.0f) {
        const auto now = std::chrono::steady_clock::now();
        if (!entry.handled) {
            entry.repeatStart = now;
            entry.repeatLast = now;
            if (handled) {
                entry.handled = true;
            }
            return true;
        }
        return down && repeatTrigger(entry, now, repeatDelay, repeatInterval);
    }
    if (entry.handled || entry.count < 1) {
        return false;
    }
    if (handled) {
        entry.handled = true;
    }
    return true;
}

bool InputImpl::isKeyTriggered(sf::Keyboard::Key key, bool alt, bool ctrl,
                               bool shift, bool system, bool handled,
                               float repeatDelay, float repeatInterval) {
    if (!eventPump_.focused_ || isKeyboardBlocked()) {
        return false;
    }
    return triggerFromMap(
        keyboard_.keyTriggers_,
        keyId(static_cast<int>(key), {alt, ctrl, shift, system}),
        isKeyboardKeyDown(key), handled, repeatDelay, repeatInterval);
}

bool InputImpl::joystickButtonTriggered(unsigned int joystickId,
                                        unsigned int button, bool handled,
                                        float repeatDelay,
                                        float repeatInterval) {
    if (isJoystickBlocked()) {
        return false;
    }
    const auto device = joystick_.buttonTriggers_.find(joystickId);
    if (device == joystick_.buttonTriggers_.end()) {
        return false;
    }
    const auto iterator = device->second.find(button);
    if (iterator == device->second.end()) {
        return false;
    }
    InputTriggerEntry& entry = iterator->second;
    if (!entry.handled && entry.count > 0) {
        const auto now = std::chrono::steady_clock::now();
        entry.repeatStart = now;
        entry.repeatLast = now;
        if (handled) {
            entry.handled = true;
        }
        return true;
    }
    if (repeatInterval > 0.0f && isJoystickButtonDown(joystickId, button)) {
        const auto now = std::chrono::steady_clock::now();
        return repeatTrigger(entry, now, repeatDelay, repeatInterval);
    }
    return false;
}

bool InputImpl::isAnyJoystickButtonTriggered(unsigned int button, bool handled,
                                             float repeatDelay,
                                             float repeatInterval) {
    bool triggered = false;
    for (unsigned int joystickId = 0; joystickId < sf::Joystick::Count;
         ++joystickId) {
        if (joystickButtonTriggered(joystickId, button, handled, repeatDelay,
                                    repeatInterval)) {
            triggered = true;
        }
    }
    return triggered;
}

bool InputImpl::isAnyJoystickButtonValueTriggered(const InputNamedValue& button,
                                                  bool handled,
                                                  float repeatDelay,
                                                  float repeatInterval) {
    bool triggered = false;
    for (unsigned int joystickId = 0; joystickId < sf::Joystick::Count;
         ++joystickId) {
        const std::optional<unsigned int> raw =
            JoystickButton::resolve(joystickId, button);
        if (raw && joystickButtonTriggered(joystickId, *raw, handled,
                                           repeatDelay, repeatInterval)) {
            triggered = true;
        }
    }
    return triggered;
}

bool InputImpl::actionTriggered(const InputActionKey& key, bool handled,
                                float repeatDelay, float repeatInterval) {
    if (key.kind == InputActionKind::KeyOrScan) {
        const bool keyTriggered =
            isKeyTriggered(static_cast<Key>(key.code), false, false, false,
                           false, handled, repeatDelay, repeatInterval);
        bool scanTriggered = false;
        if (eventPump_.focused_ && !isKeyboardBlocked()) {
            const sf::Keyboard::Scancode scan =
                static_cast<sf::Keyboard::Scancode>(key.code);
            scanTriggered = triggerFromMap(
                keyboard_.scanTriggers_, keyId(key.code, {}),
                isKeyboardScanDown(scan), handled, repeatDelay, repeatInterval);
        }
        return keyTriggered || scanTriggered;
    }
    if (key.kind == InputActionKind::Key) {
        return isKeyTriggered(static_cast<Key>(key.code), false, false, false,
                              false, handled, repeatDelay, repeatInterval);
    }
    if (key.kind == InputActionKind::Scan) {
        if (!eventPump_.focused_ || isKeyboardBlocked()) {
            return false;
        }
        const sf::Keyboard::Scancode scan =
            static_cast<sf::Keyboard::Scancode>(key.code);
        return triggerFromMap(keyboard_.scanTriggers_, keyId(key.code, {}),
                              isKeyboardScanDown(scan), handled, repeatDelay,
                              repeatInterval);
    }
    if (key.kind == InputActionKind::JoystickButton) {
        return isAnyJoystickButtonValueTriggered({key.name, key.code}, handled,
                                                 repeatDelay, repeatInterval);
    }
    if (key.kind == InputActionKind::MouseButton) {
        return isMouseButtonTriggered(static_cast<sf::Mouse::Button>(key.code),
                                      handled);
    }
    if (key.kind == InputActionKind::TouchTap) {
        return isTouchTap(handled);
    }
    if (isJoystickBlocked()) {
        return false;
    }
    const sf::Joystick::Axis axis = static_cast<sf::Joystick::Axis>(key.code);
    for (const auto& [joystickId, dominant] : joystick_.dominantAxis_) {
        if (!dominant.has_value() || *dominant != axis) {
            continue;
        }
        const auto trigger =
            joystick_.axisTriggers_.find(axisId(joystickId, axis));
        const auto status = joystick_.axisStatus_.find(joystickId);
        if (trigger == joystick_.axisTriggers_.end() ||
            trigger->second.handled || trigger->second.count < 1 ||
            status == joystick_.axisStatus_.end()) {
            continue;
        }
        const auto position = status->second.find(axis);
        if (position == status->second.end() ||
            !axisMatches(position->second, key)) {
            continue;
        }
        if (handled) {
            trigger->second.handled = true;
        }
        return true;
    }
    if (joystick_.axisMoved_ && !isDefaultDirectionalAxis(key)) {
        for (const auto& [joystickId, axes] : joystick_.axisEvents_) {
            static_cast<void>(joystickId);
            const auto position = axes.find(axis);
            if (position != axes.end() && axisMatches(position->second, key)) {
                return true;
            }
        }
    }
    return false;
}

bool InputImpl::isActionTriggered(const std::vector<InputActionKey>& actionKeys,
                                  bool handled, float repeatDelay,
                                  float repeatInterval) {
    bool result = false;
    for (const InputActionKey& key : actionKeys) {
        if (actionTriggered(key, handled, repeatDelay, repeatInterval)) {
            result = true;
        }
    }
    return result;
}

bool InputImpl::consumeModalConfirm() {
    auto consumeHold = [](auto& controls, const auto code) {
        const auto found = controls.find(code);
        if (found != controls.end()) {
            found->second.consumedUntilRelease = true;
        }
    };
    bool confirmed = false;
    for (const InputActionKey& key : getConfirmKeys()) {
        if (key.kind == InputActionKind::JoystickButton) {
            for (auto& [id, buttons] : joystick_.buttonTriggers_) {
                const auto button =
                    JoystickButton::resolve(id, {key.name, key.code});
                if (button &&
                    joystickButtonTriggered(id, *button, true, 0.0f, 0.0f)) {
                    consumeHold(buttons, *button);
                    confirmed = true;
                }
            }
        } else if (actionTriggered(key, true, 0.0f, 0.0f)) {
            confirmed = true;
            if (key.kind == InputActionKind::Key) {
                consumeHold(keyboard_.heldKeys_, key.code);
            } else if (key.kind == InputActionKind::Scan) {
                consumeHold(keyboard_.heldScans_, key.code);
            } else if (key.kind == InputActionKind::MouseButton) {
                consumeHold(pointer_.mouseTriggers_, key.code);
            }
        }
    }
    if (confirmed) {
        // A physical confirmation can have another logical name or scancode
        // (for example, Enter with the NumpadEnter scancode).
        for (auto& [scan, heldScan] : keyboard_.heldScans_) {
            const int key = static_cast<int>(heldScan.key);
            const auto heldKey = keyboard_.heldKeys_.find(key);
            if (heldKey == keyboard_.heldKeys_.end() ||
                (!heldScan.consumedUntilRelease &&
                 !heldKey->second.consumedUntilRelease)) {
                continue;
            }
            heldScan.consumedUntilRelease = true;
            heldKey->second.consumedUntilRelease = true;
            const auto consumeTrigger = [](auto& triggers,
                                           const std::string& identifier) {
                const auto trigger = triggers.find(identifier);
                if (trigger != triggers.end()) {
                    trigger->second.handled = true;
                }
            };
            consumeTrigger(keyboard_.scanTriggers_,
                           keyId(scan, heldScan.modifiers));
            consumeTrigger(keyboard_.keyTriggers_,
                           keyId(key, heldKey->second.modifiers));
        }
    }
    return confirmed;
}

bool InputImpl::actionHeld(const InputActionKey& key) const {
    if (key.kind == InputActionKind::KeyOrScan) {
        return eventPump_.focused_ && !isKeyboardBlocked() &&
               (isKeyboardKeyDown(static_cast<Key>(key.code)) ||
                isKeyboardScanDown(
                    static_cast<sf::Keyboard::Scancode>(key.code)));
    }
    if (key.kind == InputActionKind::Key) {
        return eventPump_.focused_ && !isKeyboardBlocked() &&
               isKeyboardKeyDown(static_cast<Key>(key.code));
    }
    if (key.kind == InputActionKind::Scan) {
        return eventPump_.focused_ && !isKeyboardBlocked() &&
               isKeyboardScanDown(
                   static_cast<sf::Keyboard::Scancode>(key.code));
    }
    if (key.kind == InputActionKind::JoystickButton) {
        return isAnyJoystickButtonValueDown({key.name, key.code});
    }
    if (key.kind == InputActionKind::MouseButton) {
        return isMouseButtonDown(static_cast<sf::Mouse::Button>(key.code));
    }
    if (key.kind == InputActionKind::TouchTap) {
        return false;
    }
    if (isJoystickBlocked()) {
        return false;
    }
    const sf::Joystick::Axis axis = static_cast<sf::Joystick::Axis>(key.code);
    if (isDefaultDirectionalAxis(key)) {
        for (const auto& [joystickId, dominant] : joystick_.dominantAxis_) {
            if (!dominant.has_value() || *dominant != axis) {
                continue;
            }
            const auto status = joystick_.axisStatus_.find(joystickId);
            if (status == joystick_.axisStatus_.end()) {
                continue;
            }
            const auto position = status->second.find(axis);
            if (position != status->second.end() &&
                axisMatches(position->second, key)) {
                return true;
            }
        }
        return false;
    }
    for (const auto& [joystickId, axes] : joystick_.axisStatus_) {
        static_cast<void>(joystickId);
        const auto position = axes.find(axis);
        if (position != axes.end() &&
            std::abs(position->second) > AxisChangeTolerance &&
            axisMatches(position->second, key)) {
            return true;
        }
    }
    return false;
}

bool InputImpl::isActionHeld(
    const std::vector<InputActionKey>& actionKeys) const {
    return std::any_of(actionKeys.begin(), actionKeys.end(),
                       [this](const InputActionKey& key) {
                           return actionHeld(key);
                       });
}

std::vector<InputActionKey> InputImpl::getConfirmKeys() const {
    return {
        keyboardKey(Key::Enter),
        keyboardKey(Key::Space),
        keyboardScan(sf::Keyboard::Scancode::Enter),
        keyboardScan(sf::Keyboard::Scancode::Space),
        joystickButton(JoystickButton::getA()),
        mouseButton(sf::Mouse::Button::Left),
        touchTap(),
    };
}

std::vector<InputActionKey> InputImpl::getCancelKeys() const {
    return {
        keyboardKey(Key::Escape),
        keyboardScan(sf::Keyboard::Scancode::Escape),
        joystickButton(JoystickButton::getB()),
        mouseButton(sf::Mouse::Button::Right),
    };
}

std::vector<InputActionKey> InputImpl::getUpKeys() const {
    return {
        keyboardKey(Key::Up),
        keyboardScan(sf::Keyboard::Scancode::Up),
        joystickAxis(sf::Joystick::Axis::Y, -StickDeadZone, "Less"),
        joystickAxis(sf::Joystick::Axis::PovY, DpadActivationThreshold,
                     "Greater"),
    };
}

std::vector<InputActionKey> InputImpl::getDownKeys() const {
    return {
        keyboardKey(Key::Down),
        keyboardScan(sf::Keyboard::Scancode::Down),
        joystickAxis(sf::Joystick::Axis::Y, StickDeadZone, "Greater"),
        joystickAxis(sf::Joystick::Axis::PovY, -DpadActivationThreshold,
                     "Less"),
    };
}

std::vector<InputActionKey> InputImpl::getLeftKeys() const {
    return {
        keyboardKey(Key::Left),
        keyboardScan(sf::Keyboard::Scancode::Left),
        joystickAxis(sf::Joystick::Axis::X, -StickDeadZone, "Less"),
        joystickAxis(sf::Joystick::Axis::PovX, -DpadActivationThreshold,
                     "Less"),
    };
}

std::vector<InputActionKey> InputImpl::getRightKeys() const {
    return {
        keyboardKey(Key::Right),
        keyboardScan(sf::Keyboard::Scancode::Right),
        joystickAxis(sf::Joystick::Axis::X, StickDeadZone, "Greater"),
        joystickAxis(sf::Joystick::Axis::PovX, DpadActivationThreshold,
                     "Greater"),
    };
}

void InputImpl::registerActionMapping(RuntimeIdentityPtr object,
                                      std::string actionName,
                                      std::vector<InputActionKey> actionKeys,
                                      InputActionCallback callback,
                                      bool triggerOnHold) {
    const auto iterator = std::find_if(
        actions_.mappings_.begin(), actions_.mappings_.end(),
        [&actionName, &actionKeys](const InputActionMapping& mapping) {
            return mapping.actionName == actionName &&
                   mapping.actionKeys == actionKeys;
        });
    InputActionMapping mapping{std::move(object), std::move(actionName),
                               std::move(actionKeys), std::move(callback),
                               triggerOnHold};
    if (iterator == actions_.mappings_.end()) {
        actions_.mappings_.push_back(std::move(mapping));
    } else {
        *iterator = std::move(mapping);
    }
}

void InputImpl::unregisterActionMapping(const RuntimeIdentityPtr& object,
                                        const std::string& actionName) {
    std::erase_if(actions_.mappings_,
                  [object, &actionName](const InputActionMapping& mapping) {
                      const bool sameObject =
                          mapping.object && object
                              ? mapping.object->equals(*object)
                              : mapping.object == object;
                      return sameObject && mapping.actionName == actionName;
                  });
}

}  // namespace ludork::engine::input_impl
