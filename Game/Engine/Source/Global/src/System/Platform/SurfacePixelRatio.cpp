#include "NativeDisplay.hpp"

#if defined(SFML_SYSTEM_ANDROID)
#include <SFML/System/NativeActivity.hpp>
#include <android/configuration.h>
#include <android/native_activity.h>
#elif defined(SFML_SYSTEM_HARMONY)
#include <window_manager/oh_display_manager.h>
#elif defined(SFML_SYSTEM_EMSCRIPTEN)
#include <emscripten/emscripten.h>
#endif

namespace ludork::global {

#if !defined(SFML_SYSTEM_IOS)
float surfacePixelRatio(sf::WindowHandle) noexcept {
#if defined(SFML_SYSTEM_ANDROID)
    AConfiguration* config = AConfiguration_new();
    AConfiguration_fromAssetManager(config,
                                    sf::getNativeActivity()->assetManager);
    const int density = AConfiguration_getDensity(config);
    AConfiguration_delete(config);
    if (density > 0 && density < ACONFIGURATION_DENSITY_ANY) {
        return static_cast<float>(density) /
               static_cast<float>(ACONFIGURATION_DENSITY_MEDIUM);
    }
#elif defined(SFML_SYSTEM_HARMONY)
    float density;
    if (OH_NativeDisplayManager_GetDefaultDisplayVirtualPixelRatio(&density) ==
            DISPLAY_MANAGER_OK &&
        density > 0.0f) {
        return density;
    }
#elif defined(SFML_SYSTEM_EMSCRIPTEN)
    return static_cast<float>(emscripten_get_device_pixel_ratio());
#endif
    return 1.0f;
}
#endif

}  // namespace ludork::global
