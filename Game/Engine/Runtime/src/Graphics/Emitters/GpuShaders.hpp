#pragma once
#include <string>

namespace ludork::runtime::graphics {
std::string emitterUpdateShader(bool child = false);
std::string emitterDrawShader(bool distortion = false);
std::string emitterDistortionFragmentShader();
std::string emitterFragmentShader(bool textured);
}  // namespace ludork::runtime::graphics
