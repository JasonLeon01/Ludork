#pragma once

#include <Runtime/Graphics/BuiltinShaders.hpp>

#include <memory>

namespace ludork::global {

std::shared_ptr<sf::Shader> loadBuiltinShader(
    runtime::graphics::BuiltinShaders::Kind kind);

}  // namespace ludork::global
