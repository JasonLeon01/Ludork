#pragma once

#include <CoreMinimal.hpp>
#include <EngineRuntimeApi.hpp>
#include <Runtime/RuntimeObject.hpp>

BIND_CLASS(metadata = false)
class LUDORK_ENGINE_API VirtualJoystick : public RuntimeObject {
public:
    LUDORK_CAST_DERIVED(VirtualJoystick, RuntimeObject)

    /// The joystick starts hidden, even on enabled platforms.
    BIND_METHOD(Pure = true)
    bool getVisible() const;

    /// Hiding releases held pointers without changing the movement setting.
    BIND_METHOD()
    void setVisible(bool visible);
};
