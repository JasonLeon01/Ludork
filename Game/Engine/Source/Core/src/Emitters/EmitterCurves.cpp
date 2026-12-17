#include <Emitters/EmitterCurves.hpp>

EmitterCurves::EmitterCurves() {
    distortion.defaultValue = 1;
    speed.defaultValue = sizeX.defaultValue = sizeY.defaultValue = 1;
    red.defaultValue = green.defaultValue = blue.defaultValue =
        alpha.defaultValue = 1;
    gradient.defaultValue = gradientMin.defaultValue =
        gradientMax.defaultValue = {1, 1, 1, 1};
}
