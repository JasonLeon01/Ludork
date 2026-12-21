#pragma once

#include <StandardApi.hpp>

#include <cstdint>
#include <span>
#include <vector>

namespace ludork::standard {

inline constexpr int BestZlibCompression = 9;
inline constexpr int DetectZlibOrGzipWindowBits = 15 + 32;

enum class ZlibDecodeResult {
    Success,
    TooLarge,
    InitializationFailed,
    InvalidData
};

LUDORK_STANDARD_API std::vector<std::uint8_t> compressZlib(
    std::span<const std::uint8_t> bytes, int level = -1);

LUDORK_STANDARD_API std::vector<std::uint8_t> decompressZlib(
    std::span<const std::uint8_t> bytes, int windowBits);

[[nodiscard]] LUDORK_STANDARD_API ZlibDecodeResult
decompressZlibExact(std::span<const std::uint8_t> bytes,
                    std::span<std::uint8_t> destination) noexcept;

[[nodiscard]] LUDORK_STANDARD_API std::uint32_t crc32Bytes(
    std::span<const std::uint8_t> bytes, std::uint32_t seed = 0) noexcept;

}  // namespace ludork::standard
