#include <UI/UIState.hpp>
#include <UI/UiResources.hpp>

#include <utility>

int defaultFontSize = 32;
std::shared_ptr<sf::Font> defaultFont;
std::optional<std::string> defaultWindowskinName;

void setDefaultFont(std::shared_ptr<sf::Font> font) noexcept {
    uiResources().setDefaultFont(std::move(font));
}
