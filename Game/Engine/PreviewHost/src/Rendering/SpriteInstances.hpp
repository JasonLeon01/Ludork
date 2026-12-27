#pragma once

#include <Runtime/RuntimeData.hpp>
#include <SFML/Graphics/Texture.hpp>

#include <functional>
#include <memory>
#include <string>
#include <vector>

class InstancedSpriteBatch;
struct SpriteInstance;

namespace ludork::preview_host {

std::shared_ptr<InstancedSpriteBatch> previewSpriteInstances(
    const RuntimeData::Map& visual, const sf::IntRect& hostFrame,
    const std::function<std::shared_ptr<sf::Texture>(const std::string&)>&
        loadTexture,
    std::shared_ptr<InstancedSpriteBatch> batch = {},
    std::vector<SpriteInstance>* animated = nullptr);

}
