#pragma once

#include <algorithm>
#include <array>
#include <bit>
#include <concepts>
#include <cstddef>
#include <cstdint>
#include <type_traits>

namespace ludork::standard {

template <typename T>
concept ArchiveScalar =
    std::same_as<T, std::uint8_t> || std::same_as<T, std::int8_t> ||
    std::same_as<T, std::uint16_t> || std::same_as<T, std::int16_t> ||
    std::same_as<T, std::uint32_t> || std::same_as<T, std::int32_t> ||
    std::same_as<T, std::uint64_t> || std::same_as<T, std::int64_t> ||
    std::same_as<T, float> || std::same_as<T, double>;

class Archive {
public:
    [[nodiscard]] std::size_t tell() const noexcept {
        return position_;
    }

    [[nodiscard]] std::size_t remaining() const noexcept {
        return limit_ - position_;
    }

    template <std::endian Order = std::endian::little, typename Stream,
              typename... Fields>
        requires std::derived_from<Stream, Archive>
    static void serialize(Stream& stream, Fields&... fields) {
        (transfer<Order>(stream, fields), ...);
    }

protected:
    explicit Archive(std::size_t limit) : limit_(limit) {}
    Archive(const Archive&) = default;
    Archive& operator=(const Archive&) = default;
    ~Archive() = default;

    template <std::endian Order, std::size_t N>
    static void convertByteOrder(std::array<std::uint8_t, N>& bytes) noexcept {
        static_assert(std::endian::native == std::endian::little ||
                      std::endian::native == std::endian::big);
        static_assert(Order == std::endian::little ||
                      Order == std::endian::big);
        if constexpr (Order != std::endian::native) {
            std::reverse(bytes.begin(), bytes.end());
        }
    }

    std::size_t position_ = 0;

private:
    template <std::endian Order, typename Stream, typename T>
        requires ArchiveScalar<std::remove_const_t<T>> &&
                 (!Stream::loading || !std::is_const_v<T>)
    static void transfer(Stream& stream, T& value) {
        if constexpr (Stream::loading) {
            value = stream.template read<T, Order>();
        } else {
            stream.template write<std::remove_const_t<T>, Order>(value);
        }
    }

    template <std::endian Order, typename Stream, typename T, std::size_t N>
    static void transfer(Stream& stream, std::array<T, N>& values) {
        for (auto& value : values) {
            transfer<Order>(stream, value);
        }
    }

    template <std::endian Order, typename Stream, typename T, std::size_t N>
        requires(!Stream::loading)
    static void transfer(Stream& stream, const std::array<T, N>& values) {
        for (const auto& value : values) {
            transfer<Order>(stream, value);
        }
    }

    std::size_t limit_;
};

}  // namespace ludork::standard
