#pragma once

#include <Runtime/StructuredArchive.hpp>
#include <SFML/Graphics/Color.hpp>
#include <SFML/Graphics/Rect.hpp>
#include <SFML/System/Vector2.hpp>
#include <SFML/System/Vector3.hpp>

#include <array>
#include <cstdint>
#include <stdexcept>
#include <string_view>

namespace ludork::runtime {

template <typename T>
struct StructuredCodec<sf::Vector2<T>> {
    static sf::Vector2<T> read(RuntimeValueView value,
                               const std::string& source,
                               std::string_view sizeError = {},
                               const std::string& elementSource = {}) {
        const auto items = StructuredArchive::read<std::array<T, 2>>(
            value, source, sizeError, elementSource);
        return {items[0], items[1]};
    }

    static RuntimeData write(const sf::Vector2<T>& value,
                             const std::string& source) {
        return StructuredArchive::write(std::array{value.x, value.y}, source);
    }
};

template <typename T>
struct StructuredCodec<sf::Vector3<T>> {
    static sf::Vector3<T> read(RuntimeValueView value,
                               const std::string& source) {
        const auto items =
            StructuredArchive::read<std::array<T, 3>>(value, source);
        return {items[0], items[1], items[2]};
    }

    static RuntimeData write(const sf::Vector3<T>& value,
                             const std::string& source) {
        return StructuredArchive::write(std::array{value.x, value.y, value.z},
                                        source);
    }
};

template <typename T>
struct StructuredCodec<sf::Rect<T>> {
    static sf::Rect<T> read(RuntimeValueView value, const std::string& source,
                            std::string_view sizeError = {},
                            const std::string& elementSource = {}) {
        const auto items = StructuredArchive::read<std::array<T, 4>>(
            value, source, sizeError, elementSource);
        return {{items[0], items[1]}, {items[2], items[3]}};
    }

    static RuntimeData write(const sf::Rect<T>& value,
                             const std::string& source) {
        return StructuredArchive::write(
            std::array{value.position.x, value.position.y, value.size.x,
                       value.size.y},
            source);
    }
};

template <>
struct StructuredCodec<sf::Color> {
    enum class Channels {
        Rgba,
        RgbOrRgba
    };

    static sf::Color read(RuntimeValueView value, const std::string& source,
                          Channels channels = Channels::Rgba) {
        const bool allowRgb = channels == Channels::RgbOrRgba;
        const auto array = value_reader::requireArray(value, source);
        if (array.size() != 4 && !(allowRgb && array.size() == 3)) {
            throw std::invalid_argument(
                source + (allowRgb
                              ? " must contain three or four integer channels"
                              : " must contain four RGBA values"));
        }
        const auto channel = [&](std::size_t index) {
            const int number = StructuredArchive::read<int>(
                array[index], StructuredArchive::elementPath(source, index));
            if (number < 0 || number > 255) {
                throw std::invalid_argument(
                    source + (allowRgb
                                  ? " channels must be between 0 and 255"
                                  : " components must be between 0 and 255"));
            }
            return static_cast<std::uint8_t>(number);
        };
        return {channel(0), channel(1), channel(2),
                array.size() == 4 ? channel(3) : std::uint8_t{255}};
    }

    static RuntimeData write(const sf::Color& value,
                             const std::string& source) {
        return StructuredArchive::write(
            std::array{value.r, value.g, value.b, value.a}, source);
    }
};

}  // namespace ludork::runtime
