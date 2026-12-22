#pragma once

#include <filesystem>
#include <functional>
#include <optional>
#include <string>
#include <string_view>
#include <unordered_map>
#include <utility>

namespace ludork::runtime::detail {

[[nodiscard]] bool validResourceSegment(std::string_view segment);
[[nodiscard]] bool validResourcePath(std::string_view path);
[[nodiscard]] bool validResourceGroup(std::string_view group);
[[nodiscard]] bool isResourceMetadata(std::string_view name);

struct LooseResource {
    const std::filesystem::path& path;
    const std::string& relative;
    bool directory;
};

void scanLooseResources(const std::filesystem::path& root,
                        std::string_view group,
                        const std::function<void(const LooseResource&)>& visit,
                        bool (*exclude)(std::string_view) = nullptr);

using FoldedResourcePaths = std::unordered_map<std::string, std::string>;

void registerResourcePath(FoldedResourcePaths& paths, const std::string& key,
                          std::string_view group);

template <typename Entry>
void addResourceEntry(std::unordered_map<std::string, Entry>& entries,
                      FoldedResourcePaths& paths, std::string_view group,
                      const std::string& key, Entry entry) {
    registerResourcePath(paths, key, group);
    entries.emplace(key, std::move(entry));
}

[[nodiscard]] std::filesystem::path resourceStoreRoot(
    const std::filesystem::path& runtimeRoot, const std::string& name,
    bool packed);

[[nodiscard]] std::filesystem::path resourceUserDataRoot(
    const std::filesystem::path& root);

[[nodiscard]] std::optional<std::filesystem::directory_entry> findLooseResource(
    const std::filesystem::path& root, const std::filesystem::path& relative);

}  // namespace ludork::runtime::detail
