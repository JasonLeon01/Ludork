#pragma once

#include <cstdint>
#include <string_view>

namespace ludork::standard {
namespace detail {

template <typename Hash>
constexpr Hash fnv1a(std::string_view bytes, Hash seed, Hash prime) noexcept {
    for (const unsigned char byte : bytes) {
        seed = (seed ^ byte) * prime;
    }
    return seed;
}

}  // namespace detail

constexpr std::uint32_t fnv1a32(std::string_view bytes,
                                std::uint32_t seed = 2166136261U) noexcept {
    return detail::fnv1a<std::uint32_t>(bytes, seed, 16777619U);
}

constexpr std::uint64_t fnv1a64(
    std::string_view bytes,
    std::uint64_t seed = 14695981039346656037ULL) noexcept {
    return detail::fnv1a<std::uint64_t>(bytes, seed, 1099511628211ULL);
}

}  // namespace ludork::standard
