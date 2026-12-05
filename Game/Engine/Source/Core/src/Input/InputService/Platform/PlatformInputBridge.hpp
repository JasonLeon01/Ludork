#pragma once

#include <SFML/System/Vector2.hpp>
#include <SFML/Window/WindowBase.hpp>

#include <vector>

namespace ludork::engine::platform_input {

struct ScrollEvent {
    sf::Vector2f delta;
    sf::Vector2i position;
    bool precise = false;
};

void initialize();
void shutdown() noexcept;
#if defined(__EMSCRIPTEN__)
bool hasWindowFocus(const sf::WindowBase& window);
#else
inline bool hasWindowFocus(const sf::WindowBase& window) {
    return window.hasFocus();
}
#endif
bool setMousePosition(sf::WindowBase& window, const sf::Vector2i& position);
bool isScrollCaptureAvailable();
std::vector<ScrollEvent> consumeScrollEvents(sf::WindowBase& window);

}  // namespace ludork::engine::platform_input
