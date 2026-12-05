#pragma once

#include <SFML/Window/WindowBase.hpp>

namespace ludork::engine::platform_input {

void attachWebInput(sf::WindowBase& window);
void detachWebInput() noexcept;
bool consumeWebFocusLoss();
bool consumeWebTouchCancellation();

}  // namespace ludork::engine::platform_input
