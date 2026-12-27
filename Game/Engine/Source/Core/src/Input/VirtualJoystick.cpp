#include <Input/VirtualJoystick.hpp>

#include "InputService/InputImpl.hpp"

bool VirtualJoystick::getVisible() const {
    return ludork::engine::input_impl::inputImpl()
        .virtualJoystick()
        .getVisible();
}

void VirtualJoystick::setVisible(bool visible) {
    ludork::engine::input_impl::inputImpl().setVirtualJoystickVisible(visible);
}
