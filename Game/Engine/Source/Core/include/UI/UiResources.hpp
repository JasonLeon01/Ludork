#pragma once

#include <EngineRuntimeApi.hpp>

#include <SFML/Graphics/Font.hpp>
#include <SFML/Graphics/Text.hpp>

#include <array>
#include <cstddef>
#include <memory>
#include <optional>
#include <string>

class LUDORK_ENGINE_API UiResources {
public:
    std::shared_ptr<sf::Font> loadFont(const std::string& assetKey) const;
    std::size_t getPackedFontMemory() const noexcept;

    const std::shared_ptr<sf::Font>& getDefaultFont() const;
    void setDefaultFont(std::shared_ptr<sf::Font> font) noexcept;
    void retainDefaultFontLayout(unsigned int characterSize);

    int getDefaultFontSize() const;
    void setDefaultFontSize(int size);

    const std::optional<std::string>& getDefaultWindowskinName() const;
    void setDefaultWindowskinName(std::optional<std::string> name);

    void reset() noexcept;

private:
    void clearDefaultFontLayouts() noexcept;
    std::shared_ptr<sf::Font> layoutFont_;
    std::array<std::optional<sf::Text>, 8> layouts_;
    std::size_t nextLayout_ = 0;
};

LUDORK_ENGINE_API UiResources& uiResources();
