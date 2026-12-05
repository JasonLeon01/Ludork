#include <LudorkPlatform.hpp>

namespace ludork::standard {

bool isVirtualJoystickEnabled() {
#if defined(SFML_SYSTEM_EMSCRIPTEN)
    return LUDORK_ENABLE_VIRTUAL_JOYSTICK != 0;
#else
    return LUDORK_ENABLE_VIRTUAL_JOYSTICK != 0 && isMobileDevice();
#endif
}

}  // namespace ludork::standard
