#pragma once

#include <Runtime/AssetInputStream.hpp>
#include <SFML/Graphics/Font.hpp>

#include <cstdint>
#include <memory>
#include <string>
#include <vector>

namespace ludork::engine {

struct FontResource {
    struct PackedData {
        PackedData(runtime::AssetInputStream& stream, const std::string& path);
        ~PackedData();
        PackedData(const PackedData&) = delete;
        PackedData& operator=(const PackedData&) = delete;

        std::vector<std::uint8_t> bytes;
    };

    std::unique_ptr<runtime::AssetInputStream> stream;
    std::shared_ptr<const PackedData> packed;
    sf::Font font;
};

}  // namespace ludork::engine
