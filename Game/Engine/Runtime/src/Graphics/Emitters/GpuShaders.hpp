#pragma once
#include <string>

namespace ludork::runtime::graphics {
std::string emitterUpdateShader(bool child = false);
std::string emitterDrawShader(bool distortion = false);
std::string emitterRibbonShader(bool distortion);
std::string emitterDistortionFragmentShader(bool ribbon = false);
std::string emitterFragmentShader(bool textured, bool ribbon = false);
}  // namespace ludork::runtime::graphics
