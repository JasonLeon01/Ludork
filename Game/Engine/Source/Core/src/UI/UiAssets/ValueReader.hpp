#pragma once

#include <string>
#include <string_view>
#include <unordered_set>
#include <Runtime/RuntimeData.hpp>

namespace ludork::engine::ui_asset_runtime_impl {

void requireOnlyKeys(const RuntimeData::Map& values,
                     const std::unordered_set<std::string>& allowed,
                     const std::string& source);

inline constexpr std::string_view VectorSizeError = " must contain two numbers";

}  // namespace ludork::engine::ui_asset_runtime_impl
