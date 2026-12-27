#pragma once

#include <Graphics/InstancedSpriteBatch.hpp>
#include <SFML/Graphics/RHI/Device.hpp>
#include <SFML/Graphics/VertexArray.hpp>
#include <SFML/Graphics/VertexBuffer.hpp>

#include <vector>

class InstancedSpriteBatch::Impl {
public:
    struct Range {
        std::size_t first;
        std::size_t end;
    };

    static void mark(std::vector<Range>& ranges, std::size_t index);
    static void merge(std::vector<Range>& ranges);
    void applyCover(std::span<const std::size_t> slots, std::uint8_t alpha);
    void prepare(sf::Vector2u size, sf::Vector2f offset, bool useData);
    void build(std::size_t index);
    void upload();
    void uploadRecords(Range range);

    std::vector<SpriteInstance> sprites;
    std::vector<Range> changed;
    std::vector<Range> vertexUploads;
    std::vector<Range> recordUploads;
    std::vector<std::size_t> covered;
    std::uint8_t coverAlpha = 255;
    sf::Vector2u atlasSize;
    sf::Vector2f maximumOffset;
    bool usesData = false;
    std::vector<sf::FloatRect> bounds;
    sf::VertexArray vertices{sf::PrimitiveType::Triangles};
    sf::VertexBuffer buffer{sf::PrimitiveType::Triangles,
                            sf::VertexBuffer::Usage::Dynamic};
    std::vector<float> records;
    std::shared_ptr<sf::rhi::Texture> data;
    Statistics stats;
};
