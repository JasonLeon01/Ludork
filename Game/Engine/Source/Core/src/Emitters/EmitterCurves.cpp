#include <Emitters/EmitterCurves.hpp>

EmitterCurves::EmitterCurves() {
    width.defaultValue = 1;
    progress.keys = {{0, 0}, {1, 1}};
    distortion.defaultValue = 1;
    speed.defaultValue = sizeX.defaultValue = sizeY.defaultValue = 1;
    red.defaultValue = green.defaultValue = blue.defaultValue =
        alpha.defaultValue = 1;
    gradient.defaultValue = gradientMin.defaultValue =
        gradientMax.defaultValue = {1, 1, 1, 1};
}
