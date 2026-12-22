#include <Runtime/DataStore.hpp>
#include <LudorkGenerated/ResourceFileConstants.hpp>

#include "DataStoreImpl.hpp"
#include "LdPakArchive.hpp"
#include "ResourceFileInfo.hpp"
#include "ResourceStorePaths.hpp"
#include <ReadOnlyFileProvider.hpp>
#include <DataFile.hpp>
#include <FileAccess.hpp>
#include <FileReadError.hpp>
#include <Utf8Path.hpp>

#include <algorithm>
#include <mutex>
#include <map>
#include <shared_mutex>
#include <stdexcept>
#include <string>
#include <system_error>
#include <unordered_map>
#include <utility>

namespace ludork::runtime {
namespace {

void validateGroup(const std::string& group) {
    if (!detail::validResourceGroup(group)) {
        throw std::runtime_error("Invalid Data group: " + group);
    }
}

data_store_impl::StoreEntry looseEntry(const std::filesystem::path& path,
                                       bool directory) {
    return {path,
            nullptr,
            {},
            {directory,
             directory ? 0
                       : detail::resourceFileSize(
                             path, "Failed to read Data file size: ",
                             "Data file is too large"),
             standard::physicalModificationTime(
                 path, "Failed to read Data modification time: ")}};
}

void loadLooseTree(
    const std::filesystem::path& dataRoot,
    std::unordered_map<std::string, data_store_impl::StoreEntry>& entries,
    detail::FoldedResourcePaths& foldedPaths) {
    detail::addResourceEntry(entries, foldedPaths, "Data",
                             generated::resources::DataGroup,
                             looseEntry(dataRoot, true));
    detail::scanLooseResources(
        dataRoot, "Data", [&](const detail::LooseResource& item) {
            validateGroup(item.relative.substr(0, item.relative.find('/')));
            detail::addResourceEntry(
                entries, foldedPaths, "Data",
                generated::resources::DataPathPrefix + item.relative,
                looseEntry(item.path, item.directory));
        });
}

void loadPackage(
    const std::filesystem::path& packagePath,
    std::unordered_map<std::string, data_store_impl::StoreEntry>& entries,
    detail::FoldedResourcePaths& foldedPaths) {
    std::shared_ptr<detail::LdPakArchive> archive =
        std::make_shared<detail::LdPakArchive>(packagePath);
    if (archive->group() != ludork::generated::resources::DataGroup) {
        throw std::runtime_error("Data.ldpak must use the Data group");
    }
    detail::addResourceEntry(
        entries, foldedPaths, "Data", ludork::generated::resources::DataGroup,
        {archive->path(), archive, {}, {true, 0, archive->modificationTime()}});
    for (const detail::LdPakEntry& archiveEntry : archive->entries()) {
        validateGroup(archiveEntry.path.substr(0, archiveEntry.path.find('/')));
        detail::addResourceEntry(
            entries, foldedPaths, "Data",
            ludork::generated::resources::DataPathPrefix + archiveEntry.path,
            {archive->path(),
             archive,
             archiveEntry.path,
             {archiveEntry.directory, archiveEntry.size,
              archive->modificationTime()}});
    }
}

std::unordered_map<std::string, std::vector<std::filesystem::path>>
buildDirectoryEntries(
    const std::unordered_map<std::string, data_store_impl::StoreEntry>&
        entries) {
    std::unordered_map<std::string, std::vector<std::filesystem::path>> result;
    for (const auto& [key, entry] : entries) {
        static_cast<void>(entry);
        if (key == ludork::generated::resources::DataGroup) {
            continue;
        }
        const std::size_t separator = key.rfind('/');
        if (separator == std::string::npos) {
            throw std::runtime_error("Invalid indexed Data path: " + key);
        }
        result[key.substr(0, separator)].push_back(
            ludork::standard::pathFromUtf8(key.substr(separator + 1)));
    }
    for (auto& [directory, children] : result) {
        static_cast<void>(directory);
        std::sort(children.begin(), children.end());
    }
    return result;
}

bool virtualDataPath(const std::filesystem::path& path) {
    const std::string text = ludork::standard::pathToGenericUtf8(path);
    return text == "/Game/Data" || text.starts_with("/Game/Data/");
}

bool usesUserData(const std::filesystem::path& path) {
    return !path.is_absolute() || virtualDataPath(path);
}

std::optional<std::string> normalizeDataPath(
    const std::filesystem::path& runtimeRoot,
    const std::filesystem::path& path) {
    if (path.empty()) {
        return std::nullopt;
    }
    std::filesystem::path relative;
    if (virtualDataPath(path)) {
        const std::string text = ludork::standard::pathToGenericUtf8(path);
        relative = ludork::standard::pathFromUtf8(text.substr(6));
        for (const auto& part : relative) {
            if (part == "." || part == ".." || part.empty()) {
                throw std::invalid_argument(
                    "Data resource path is not canonical");
            }
        }
    } else if (path.is_absolute()) {
        relative = path.lexically_normal().lexically_relative(runtimeRoot);
    } else {
        relative = path.lexically_normal();
    }
    if (relative.empty() || relative.is_absolute()) {
        return std::nullopt;
    }
    for (const std::filesystem::path& part : relative) {
        const std::string text = ludork::standard::pathToUtf8(part);
        if ((!text.empty() && !detail::validResourceSegment(text)) ||
            text.find(':') != std::string::npos) {
            return std::nullopt;
        }
    }
    const std::string key = ludork::standard::pathToGenericUtf8(relative);
    if (key != ludork::generated::resources::DataGroup &&
        !key.starts_with(ludork::generated::resources::DataPathPrefix)) {
        return std::nullopt;
    }
    return key;
}

std::optional<data_store_impl::StoreEntry> findLooseEntry(
    const std::filesystem::path& root, const std::string& key) {
    const auto entry =
        detail::findLooseResource(root, ludork::standard::pathFromUtf8(key));
    if (!entry) {
        return std::nullopt;
    }
    return looseEntry(entry->path(), entry->is_directory());
}

}  // namespace

DataStore::DataStore() : impl_(std::make_unique<Impl>()) {}
DataStore::~DataStore() = default;

void DataStore::configure(const std::filesystem::path& runtimeRoot,
                          const DataStoreMode mode) {
    const std::filesystem::path normalized = detail::resourceStoreRoot(
        runtimeRoot, ludork::generated::resources::DataGroup,
        mode == DataStoreMode::Packed);
    std::unordered_map<std::string, data_store_impl::StoreEntry> loadedEntries;
    detail::FoldedResourcePaths foldedPaths;
    if (mode == DataStoreMode::Loose) {
        loadLooseTree(normalized / ludork::generated::resources::DataGroup,
                      loadedEntries, foldedPaths);
    } else {
        loadPackage(
            normalized / (std::string(ludork::generated::resources::DataGroup) +
                          ludork::generated::resources::PackageExtension),
            loadedEntries, foldedPaths);
    }
    auto loadedDirectoryEntries = buildDirectoryEntries(loadedEntries);

    {
        std::unique_lock lock(impl_->mutex);
        impl_->runtimeRoot = normalized;
        impl_->userDataRoot.clear();
        impl_->mode = mode;
        impl_->entries = std::move(loadedEntries);
        impl_->directoryEntries = std::move(loadedDirectoryEntries);
        impl_->configured = true;
    }

    ludork::standard::configureReadOnlyFileProvider({
        [this](const std::filesystem::path& path) {
            ludork::standard::ReadOnlyFileStatus result;
            if (!handles(path)) {
                return result;
            }
            result.handled = true;
            const std::optional<DataStat> value = stat(path);
            if (!value.has_value()) {
                return result;
            }
            result.type = value->directory
                              ? ludork::standard::ReadOnlyFileType::Directory
                              : ludork::standard::ReadOnlyFileType::Regular;
            result.size = value->size;
            result.modificationTime = value->modificationTime;
            return result;
        },
        [this](const std::filesystem::path& path) {
            return listDirectory(path);
        },
        [this](const std::filesystem::path& path) {
            return readAll(path);
        },
        [this](const std::filesystem::path& path)
            -> std::optional<std::filesystem::path> {
            return handles(path) ? std::optional(resolve(path)) : std::nullopt;
        },
    });
}

void DataStore::setUserDataRoot(const std::filesystem::path& root) {
    const std::filesystem::path normalized = detail::resourceUserDataRoot(root);
    std::unique_lock lock(impl_->mutex);
    if (!impl_->configured) {
        throw std::logic_error("DataStore is not configured");
    }
    impl_->userDataRoot = normalized;
}

std::optional<data_store_impl::StoreEntry> DataStore::Impl::find(
    const std::string& key, bool user) const {
    if (user || mode == DataStoreMode::Loose) {
        return findLooseEntry(user ? userDataRoot : runtimeRoot, key);
    }
    const auto entry = entries.find(key);
    return entry == entries.end() ? std::nullopt : std::optional(entry->second);
}

std::optional<data_store_impl::StoreEntry> DataStore::Impl::find(
    const std::filesystem::path& path) const {
    if (!configured) {
        throw std::logic_error("DataStore is not configured");
    }
    const auto key = normalizeDataPath(runtimeRoot, path);
    if (!key) {
        throw std::invalid_argument("Path is outside Data");
    }
    if (usesUserData(path)) {
        if (auto entry = find(*key, true)) {
            return entry;
        }
    }
    return find(*key, false);
}

void DataStore::reset() noexcept {
    ludork::standard::clearReadOnlyFileProvider();
    std::unique_lock lock(impl_->mutex);
    impl_->runtimeRoot.clear();
    impl_->userDataRoot.clear();
    impl_->entries.clear();
    impl_->directoryEntries.clear();
    impl_->mode = DataStoreMode::Loose;
    impl_->configured = false;
}

bool DataStore::isConfigured() const noexcept {
    std::shared_lock lock(impl_->mutex);
    return impl_->configured;
}

DataStoreMode DataStore::mode() const {
    std::shared_lock lock(impl_->mutex);
    if (!impl_->configured) {
        throw std::logic_error("DataStore is not configured");
    }
    return impl_->mode;
}

bool DataStore::handles(const std::filesystem::path& path) const {
    std::shared_lock lock(impl_->mutex);
    return impl_->configured &&
           normalizeDataPath(impl_->runtimeRoot, path).has_value();
}

std::filesystem::path DataStore::resolve(
    const std::filesystem::path& path) const {
    std::shared_lock lock(impl_->mutex);
    if (!impl_->configured) {
        throw std::logic_error("DataStore is not configured");
    }
    const auto key = normalizeDataPath(impl_->runtimeRoot, path);
    if (!key) {
        throw std::invalid_argument("Path is outside Data");
    }
    std::vector<std::string> candidates{*key};
    if (const auto encrypted =
            standard::encryptedDataAlternative(standard::pathFromUtf8(*key))) {
        candidates.push_back(standard::pathToGenericUtf8(*encrypted));
    }
    for (const bool user : {true, false}) {
        if (user && !usesUserData(path)) {
            continue;
        }
        for (const std::string& candidate : candidates) {
            if (auto entry = impl_->find(candidate, user)) {
                if (entry->stat.directory) {
                    throw std::runtime_error("Data is not a file: " +
                                             candidate);
                }
                return entry->archive
                           ? impl_->runtimeRoot /
                                 ludork::standard::pathFromUtf8(candidate)
                           : entry->source;
            }
        }
    }
    return path;
}

std::optional<DataStat> DataStore::stat(
    const std::filesystem::path& path) const {
    std::shared_lock lock(impl_->mutex);
    const auto entry = impl_->find(path);
    return entry ? std::optional(entry->stat) : std::nullopt;
}

std::vector<std::filesystem::path> DataStore::listDirectory(
    const std::filesystem::path& path) const {
    std::shared_lock lock(impl_->mutex);
    const auto directory = impl_->find(path);
    if (!directory || !directory->stat.directory) {
        throw std::runtime_error("Data directory not found: " +
                                 ludork::standard::pathToUtf8(path));
    }
    const std::string key = *normalizeDataPath(impl_->runtimeRoot, path);
    std::map<std::string, bool> children;
    for (const bool user : {true, false}) {
        if (user && !usesUserData(path)) {
            continue;
        }
        const auto sourceDirectory = impl_->find(key, user);
        if (!sourceDirectory || !sourceDirectory->stat.directory) {
            continue;
        }
        std::vector<std::filesystem::path> names;
        if (sourceDirectory->archive) {
            const auto sourceChildren = impl_->directoryEntries.find(key);
            if (sourceChildren != impl_->directoryEntries.end()) {
                names = sourceChildren->second;
            }
        } else {
            for (const auto& entry :
                 std::filesystem::directory_iterator(sourceDirectory->source)) {
                names.push_back(entry.path().filename());
            }
            std::sort(names.begin(), names.end());
        }
        for (const auto& name : names) {
            const std::string text = ludork::standard::pathToUtf8(name);
            const auto entry = impl_->find(key + '/' + text, user);
            if (entry &&
                (entry->stat.directory || !detail::isResourceMetadata(text))) {
                children.emplace(text, entry->stat.directory);
            }
        }
    }
    std::vector<std::filesystem::path> result;
    result.reserve(children.size());
    for (const auto& [name, directoryEntry] : children) {
        static_cast<void>(directoryEntry);
        result.push_back(ludork::standard::pathFromUtf8(name));
    }
    return result;
}

std::vector<std::uint8_t> DataStore::readAll(
    const std::filesystem::path& path) const {
    std::shared_lock lock(impl_->mutex);
    const auto entry = impl_->find(path);
    if (!entry || entry->stat.directory) {
        throw standard::detail::FileReadError(
            standard::detail::FileReadStatus::OpenFailed,
            std::make_error_code(!entry ? std::errc::no_such_file_or_directory
                                        : std::errc::is_a_directory),
            "Data file not found: " + ludork::standard::pathToUtf8(path));
    }
    lock.unlock();
    return entry->archive ? entry->archive->readAll(entry->archivePath)
                          : standard::readPhysicalFile(entry->source, "Data");
}

DataStore& dataStore() {
    static DataStore store;
    return store;
}

}  // namespace ludork::runtime
