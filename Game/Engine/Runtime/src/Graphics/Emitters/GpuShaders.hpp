#pragma once
#include <string>

namespace ludork::runtime::graphics {
std::string emitterUpdateShader(bool child = false);
std::string emitterDrawShader();
std::string emitterFragmentShader(bool textured);
}  // namespace ludork::runtime::graphics
