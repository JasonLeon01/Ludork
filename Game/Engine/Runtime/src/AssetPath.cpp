#include <Runtime/AssetPath.hpp>
#include <LudorkGenerated/ResourceFileConstants.hpp>

#include <Utf8Path.hpp>
#include "ResourceStorePaths.hpp"

#include <stdexcept>
#include <string_view>

namespace {

constexpr std::string_view AssetPrefix =
    ludork::generated::resources::AssetPathPrefix;

void validateRelative(std::string_view value, const std::string& source) {
    if (!ludork::runtime::detail::validResourcePath(value)) {
        throw std::invalid_argument("Invalid asset path: " + source);
    }
}

void validateGroup(std::string_view group, const std::string& source) {
    if (!ludork::runtime::detail::validResourceGroup(group)) {
        throw std::invalid_argument("Invalid asset group in: " + source);
    }
}

}  // namespace

namespace ludork::runtime {

AssetPath AssetPath::parse(const std::string& value) {
    static_cast<void>(ludork::standard::pathFromUtf8(value));
    if (!value.starts_with(AssetPrefix)) {
        throw std::invalid_argument(
            "Asset path must start with /Game/Assets/: " + value);
    }
    const std::string_view relative(value.data() + AssetPrefix.size(),
                                    value.size() - AssetPrefix.size());
    validateRelative(relative, value);
    const std::size_t separator = relative.find('/');
    if (separator == std::string_view::npos) {
        validateGroup(relative, value);
        return {value, std::string(relative), {}};
    }
    validateGroup(relative.substr(0, separator), value);
    return {value, std::string(relative.substr(0, separator)),
            std::string(relative.substr(separator + 1))};
}

std::string makeAssetPath(const std::string& group,
                          const std::string& relativePath) {
    static_cast<void>(ludork::standard::pathFromUtf8(group));
    static_cast<void>(ludork::standard::pathFromUtf8(relativePath));
    validateGroup(group, group);
    validateRelative(relativePath, relativePath);
    return std::string(AssetPrefix) + group + '/' + relativePath;
}

}  // namespace ludork::runtime
