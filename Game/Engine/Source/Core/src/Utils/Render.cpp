#include <Utils/Render.hpp>

#include <SFML/Graphics/BlendMode.hpp>

#include <algorithm>
#include <array>
#include <cmath>
#include <limits>
#include <stdexcept>

sf::RenderStates canvasRenderStates() {
    const sf::BlendMode blend(
        sf::BlendMode::Factor::SrcAlpha,
        sf::BlendMode::Factor::OneMinusSrcAlpha, sf::BlendMode::Equation::Add,
        sf::BlendMode::Factor::One, sf::BlendMode::Factor::OneMinusSrcAlpha,
        sf::BlendMode::Equation::Add);
    return sf::RenderStates(blend);
}

sf::VertexArray buildPixelGridVertices(const sf::Vector2f& origin,
                                       const sf::Vector2u& size) {
    if (size.x == 0 || size.y == 0) {
        return sf::VertexArray(sf::PrimitiveType::Triangles);
    }
    const std::size_t width = size.x;
    const std::size_t height = size.y;
    const std::size_t maximum = std::numeric_limits<std::size_t>::max();
    if (width > maximum / height || width * height > maximum / 6) {
        throw std::length_error("Pixel grid vertex count is too large");
    }
    sf::VertexArray vertices(sf::PrimitiveType::Triangles, width * height * 6);
    for (std::size_t y = 0; y < height; ++y) {
        for (std::size_t x = 0; x < width; ++x) {
            const float left = origin.x + static_cast<float>(x);
            const float top = origin.y + static_cast<float>(y);
            const float right = left + 1.0f;
            const float bottom = top + 1.0f;
            const sf::Vector2f textureCoordinate(static_cast<float>(x) + 0.5f,
                                                 static_cast<float>(y) + 0.5f);
            const std::size_t base = (y * width + x) * 6;
            vertices[base + 0] = {
                {left, top}, sf::Color::White, textureCoordinate};
            vertices[base + 1] = {
                {right, top}, sf::Color::White, textureCoordinate};
            vertices[base + 2] = {
                {right, bottom}, sf::Color::White, textureCoordinate};
            vertices[base + 3] = {
                {left, top}, sf::Color::White, textureCoordinate};
            vertices[base + 4] = {
                {right, bottom}, sf::Color::White, textureCoordinate};
            vertices[base + 5] = {
                {left, bottom}, sf::Color::White, textureCoordinate};
        }
    }
    return vertices;
}

bool intersectsCamera(const sf::FloatRect& bounds,
                      const sf::Transform& clipTransform) {
    const sf::Vector2f end = bounds.position + bounds.size;
    const std::array<sf::Vector2f, 4> corners = {
        clipTransform.transformPoint(bounds.position),
        clipTransform.transformPoint({end.x, bounds.position.y}),
        clipTransform.transformPoint(end),
        clipTransform.transformPoint({bounds.position.x, end.y})};
    const auto separated = [&](sf::Vector2f axis) {
        float minimum = std::numeric_limits<float>::max();
        float maximum = std::numeric_limits<float>::lowest();
        for (const sf::Vector2f& corner : corners) {
            const float projection = corner.x * axis.x + corner.y * axis.y;
            minimum = std::min(minimum, projection);
            maximum = std::max(maximum, projection);
        }
        const float clipExtent = std::abs(axis.x) + std::abs(axis.y);
        return minimum > clipExtent || maximum < -clipExtent;
    };
    if (separated({1.0f, 0.0f}) || separated({0.0f, 1.0f})) {
        return false;
    }
    for (std::size_t index = 0; index < corners.size(); ++index) {
        const sf::Vector2f edge =
            corners[(index + 1) % corners.size()] - corners[index];
        if (separated({-edge.y, edge.x})) {
            return false;
        }
    }
    return true;
}

sf::RenderStates premultipliedRenderStates() {
    const sf::BlendMode blend(
        sf::BlendMode::Factor::One, sf::BlendMode::Factor::OneMinusSrcAlpha,
        sf::BlendMode::Equation::Add, sf::BlendMode::Factor::One,
        sf::BlendMode::Factor::OneMinusSrcAlpha, sf::BlendMode::Equation::Add);
    return sf::RenderStates(blend);
}

sf::Vector2u nonZeroRenderTextureSize(const sf::Vector2u& size) {
    return {std::max(1u, size.x), std::max(1u, size.y)};
}
