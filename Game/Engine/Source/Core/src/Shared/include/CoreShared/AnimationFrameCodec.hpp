#pragma once

#include <cstdint>
#include <span>
#include <string>
#include <string_view>
#include <vector>

namespace ludork::engine::animation_format {

std::string encodeFrame(std::span<const std::uint8_t> image, bool base64);
std::vector<std::uint8_t> decodeFrame(std::string_view encoded, bool base64);

}  // namespace ludork::engine::animation_format
