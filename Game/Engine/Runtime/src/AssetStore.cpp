#include <Runtime/AssetStore.hpp>
#include <LudorkGenerated/ResourceFileConstants.hpp>
#include <Runtime/AssetInputStream.hpp>

#include "AssetStoreImpl.hpp"
#include "LdPakArchive.hpp"
#include "ResourceFileInfo.hpp"
#include "ResourceStorePaths.hpp"
#include <Runtime/AssetPath.hpp>
#include <Utf8Path.hpp>
#include <FileAccess.hpp>

#include <algorithm>
#include <mutex>
#include <set>
#include <shared_mutex>
#include <stdexcept>
#include <unordered_map>
#include <unordered_set>
#include <utility>

namespace ludork::runtime {
namespace {

asset_store_impl::StoreEntry looseEntry(const std::filesystem::path& path,
                                        bool directory) {
    return {path,
            directory ? 0
                      : detail::resourceFileSize(
                            path, "Failed to read asset file size: ",
                            "Asset file is too large"),
            standard::physicalModificationTime(
                path, "Failed to read asset modification time: "),
            directory,
            {},
            {}};
}

std::optional<asset_store_impl::StoreEntry> findLooseEntry(
    const std::filesystem::path& root, const AssetPath& assetPath) {
    std::filesystem::path relative =
        std::filesystem::path(ludork::generated::resources::AssetGroup) /
        ludork::standard::pathFromUtf8(assetPath.group);
    if (!assetPath.relativePath.empty()) {
        relative /= ludork::standard::pathFromUtf8(assetPath.relativePath);
    }
    const auto entry = detail::findLooseResource(root, relative);
    if (!entry) {
        return std::nullopt;
    }
    return looseEntry(entry->path(), entry->is_directory());
}

std::vector<std::uint8_t> readStream(AssetInputStream& stream,
                                     const std::string& assetPath) {
    const std::optional<std::size_t> size = stream.getSize();
    if (!size.has_value()) {
        throw std::runtime_error("Failed to inspect asset stream: " +
                                 assetPath);
    }
    std::vector<std::uint8_t> result(*size);
    std::size_t position = 0;
    while (position < result.size()) {
        const std::optional<std::size_t> count =
            stream.read(result.data() + position, result.size() - position);
        if (!count.has_value() || *count == 0) {
            throw std::runtime_error("Failed to read complete asset: " +
                                     assetPath);
        }
        position += *count;
    }
    return result;
}

void loadLooseTree(
    const std::filesystem::path& assetsRoot,
    std::unordered_map<std::string, asset_store_impl::StoreEntry>& entries,
    detail::FoldedResourcePaths& foldedPaths,
    std::string_view prefix = ludork::generated::resources::AssetPathPrefix) {
    detail::scanLooseResources(
        assetsRoot, "Asset", [&](const detail::LooseResource& item) {
            const std::string key = std::string(prefix) + item.relative;
            static_cast<void>(AssetPath::parse(key));
            detail::addResourceEntry(entries, foldedPaths, "Asset", key,
                                     looseEntry(item.path, item.directory));
        });
}

void loadPackage(
    const std::filesystem::path& packagePath,
    std::unordered_map<std::string, asset_store_impl::StoreEntry>& entries,
    detail::FoldedResourcePaths& foldedPaths) {
    auto archive = std::make_shared<detail::LdPakArchive>(packagePath);
    if (archive->group() != ludork::generated::resources::AssetGroup) {
        throw std::runtime_error("Assets.ldpak must use the Assets group");
    }
    for (const detail::LdPakEntry& archiveEntry : archive->entries()) {
        const std::string key =
            ludork::generated::resources::AssetPathPrefix + archiveEntry.path;
        static_cast<void>(AssetPath::parse(key));
        detail::addResourceEntry(
            entries, foldedPaths, "Asset", key,
            {archive->path(), archiveEntry.size, archive->modificationTime(),
             archiveEntry.directory, archive, archiveEntry.path});
    }
}

}  // namespace

AssetStore::AssetStore() : impl_(std::make_unique<Impl>()) {}
AssetStore::~AssetStore() = default;

void AssetStore::configure(const std::filesystem::path& runtimeRoot,
                           const AssetStoreMode mode) {
    const std::filesystem::path normalized = detail::resourceStoreRoot(
        runtimeRoot, ludork::generated::resources::AssetGroup,
        mode == AssetStoreMode::Packed);
    std::unordered_map<std::string, asset_store_impl::StoreEntry> loadedEntries;
    detail::FoldedResourcePaths foldedPaths;
    if (mode == AssetStoreMode::Loose) {
        loadLooseTree(normalized / ludork::generated::resources::AssetGroup,
                      loadedEntries, foldedPaths);
    } else {
        loadPackage(normalized /
                        (std::string(ludork::generated::resources::AssetGroup) +
                         ludork::generated::resources::PackageExtension),
                    loadedEntries, foldedPaths);
    }

    std::unique_lock lock(impl_->mutex);
    impl_->runtimeRoot = normalized;
    impl_->userDataRoot.clear();
    impl_->mode = mode;
    impl_->entries = std::move(loadedEntries);
    impl_->configured = true;
}

void AssetStore::setUserDataRoot(const std::filesystem::path& root) {
    const std::filesystem::path normalized = detail::resourceUserDataRoot(root);
    std::unique_lock lock(impl_->mutex);
    if (!impl_->configured) {
        throw std::logic_error("AssetStore is not configured");
    }
    impl_->userDataRoot = normalized;
}

std::optional<std::pair<std::string, asset_store_impl::StoreEntry>>
AssetStore::Impl::resolve(
    const std::vector<std::string>& candidatePaths) const {
    if (!configured) {
        throw std::logic_error("AssetStore is not configured");
    }
    std::vector<AssetPath> parsed;
    parsed.reserve(candidatePaths.size());
    for (const std::string& path : candidatePaths) {
        parsed.push_back(AssetPath::parse(path));
    }
    for (const bool user : {true, false}) {
        for (const AssetPath& path : parsed) {
            if (user || mode == AssetStoreMode::Loose) {
                if (auto entry = findLooseEntry(
                        user ? userDataRoot : runtimeRoot, path)) {
                    entry->fromUserData = user;
                    return std::make_pair(path.value, std::move(*entry));
                }
            } else {
                const auto entry = entries.find(path.value);
                if (entry != entries.end()) {
                    return std::make_pair(path.value, entry->second);
                }
            }
        }
    }
    return std::nullopt;
}

void AssetStore::reset() noexcept {
    std::unique_lock lock(impl_->mutex);
    impl_->runtimeRoot.clear();
    impl_->userDataRoot.clear();
    impl_->entries.clear();
    impl_->mode = AssetStoreMode::Loose;
    impl_->configured = false;
}

bool AssetStore::isConfigured() const noexcept {
    std::shared_lock lock(impl_->mutex);
    return impl_->configured;
}

AssetStoreMode AssetStore::mode() const {
    std::shared_lock lock(impl_->mutex);
    if (!impl_->configured) {
        throw std::logic_error("AssetStore is not configured");
    }
    return impl_->mode;
}

bool AssetStore::exists(const std::string& assetPath) const {
    return stat(assetPath).has_value();
}

std::vector<std::string> AssetStore::listFiles(
    const std::string& assetDirectory) const {
    const AssetPath directory = AssetPath::parse(assetDirectory);
    const std::string prefix = directory.value + '/';
    std::shared_lock lock(impl_->mutex);
    if (!impl_->configured) {
        throw std::logic_error("AssetStore is not configured");
    }
    std::set<std::string> files;
    const auto collectLoose = [&](const std::filesystem::path& root) {
        const auto entry = findLooseEntry(root, directory);
        if (!entry) {
            return;
        }
        if (!entry->directory) {
            throw std::runtime_error("Asset directory is a file: " +
                                     assetDirectory);
        }
        std::unordered_map<std::string, asset_store_impl::StoreEntry> entries;
        detail::FoldedResourcePaths folded;
        loadLooseTree(entry->source, entries, folded, prefix);
        for (const auto& [path, child] : entries) {
            if (!child.directory) {
                files.insert(path);
            }
        }
    };
    if (impl_->mode == AssetStoreMode::Packed) {
        for (const auto& [path, entry] : impl_->entries) {
            if (path.starts_with(prefix) && !entry.directory) {
                files.insert(path);
            }
        }
    } else {
        collectLoose(impl_->runtimeRoot);
    }
    collectLoose(impl_->userDataRoot);
    return {files.begin(), files.end()};
}

std::optional<AssetStore::AssetStat> AssetStore::stat(
    const std::string& assetPath) const {
    std::shared_lock lock(impl_->mutex);
    const auto resolved = impl_->resolve({assetPath});
    if (!resolved) {
        return std::nullopt;
    }
    const asset_store_impl::StoreEntry& entry = resolved->second;
    return AssetStat{entry.directory, entry.size, entry.modificationTime,
                     entry.fromUserData};
}

std::unique_ptr<AssetInputStream> AssetStore::Impl::openStream(
    const asset_store_impl::StoreEntry& entry) {
    if (entry.archive) {
        return std::unique_ptr<AssetInputStream>(
            new AssetInputStream(entry.archive, entry.archivePath));
    }
    return std::unique_ptr<AssetInputStream>(
        new AssetInputStream(entry.source, 0, entry.size));
}

std::unique_ptr<AssetInputStream> AssetStore::prepareStream(
    const std::string& assetPath) const {
    std::shared_lock lock(impl_->mutex);
    const auto resolved = impl_->resolve({assetPath});
    if (!resolved || resolved->second.directory) {
        throw std::runtime_error("Asset file not found: " + assetPath);
    }
    return Impl::openStream(resolved->second);
}

std::unique_ptr<AssetInputStream> AssetStore::open(
    const std::string& assetPath) const {
    auto stream = prepareStream(assetPath);
    stream->openArchive();
    return stream;
}

std::vector<std::uint8_t> AssetStore::readAll(
    const std::string& assetPath) const {
    std::unique_ptr<AssetInputStream> stream = open(assetPath);
    return readStream(*stream, assetPath);
}

std::optional<AssetStore::AssetContents> AssetStore::readFirst(
    const std::vector<std::string>& candidatePaths) const {
    std::shared_lock lock(impl_->mutex);
    const auto resolved = impl_->resolve(candidatePaths);
    if (!resolved) {
        return std::nullopt;
    }
    const auto& [path, entry] = *resolved;
    if (entry.directory) {
        throw std::runtime_error("Asset is not a file: " + path);
    }
    auto stream = Impl::openStream(entry);
    stream->openArchive();
    lock.unlock();
    return AssetContents{path, readStream(*stream, path)};
}

AssetStore& assetStore() {
    static AssetStore store;
    return store;
}

}  // namespace ludork::runtime
