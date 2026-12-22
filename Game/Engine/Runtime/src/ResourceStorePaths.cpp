#include "ResourceStorePaths.hpp"
#include <LudorkGenerated/ResourceFileConstants.hpp>
#include <Utf8Path.hpp>
#include <StringUtils.hpp>
#include <FileOperations.hpp>

#include <stdexcept>
#include <system_error>

namespace ludork::runtime::detail {

bool validResourceSegment(std::string_view segment) {
    return !segment.empty() && segment != "." && segment != ".." &&
           segment.find_first_of("/\\") == std::string_view::npos &&
           segment.find('\0') == std::string_view::npos;
}

bool validResourcePath(std::string_view path) {
    for (;;) {
        const auto end = path.find('/');
        if (!validResourceSegment(path.substr(0, end))) {
            return false;
        }
        if (end == std::string_view::npos) {
            return true;
        }
        path.remove_prefix(end + 1);
    }
}

bool validResourceGroup(std::string_view group) {
    return validResourceSegment(group) &&
           !standard::asciiLowercase(group).ends_with(
               generated::resources::PackageExtension);
}

bool isResourceMetadata(std::string_view name) {
    return name == ".DS_Store" || name.ends_with("/.DS_Store");
}

void registerResourcePath(FoldedResourcePaths& paths, const std::string& key,
                          std::string_view group) {
    const auto [it, inserted] =
        paths.try_emplace(standard::asciiLowercase(key), key);
    if (inserted) {
        return;
    }
    if (it->second == key) {
        throw std::runtime_error("Duplicate " + std::string(group) +
                                 " path: " + key);
    }
    throw std::runtime_error(std::string(group) +
                             " paths differ only by case: " + it->second +
                             " and " + key);
}

void scanLooseResources(const std::filesystem::path& root,
                        std::string_view group,
                        const std::function<void(const LooseResource&)>& visit,
                        bool (*exclude)(std::string_view)) {
    const auto check = [group](const std::error_code& error) {
        if (error) {
            throw std::runtime_error("Failed to enumerate " +
                                     std::string(group) + ": " +
                                     error.message());
        }
    };
    const std::string inspectError = "Failed to inspect " + std::string(group);
    std::error_code error;
    std::filesystem::recursive_directory_iterator it(root, error), end;
    check(error);
    while (it != end) {
        const auto& path = it->path();
        const auto status = standard::inspectFile(path, inspectError);
        if (std::filesystem::is_symlink(status)) {
            throw std::runtime_error(
                std::string(group) +
                " symlinks are not supported: " + standard::pathToUtf8(path));
        }
        const bool directory = std::filesystem::is_directory(status);
        const auto relative =
            standard::pathToGenericUtf8(path.lexically_relative(root));
        if (exclude && exclude(relative)) {
            if (directory) {
                it.disable_recursion_pending();
            }
        } else if (!directory && !std::filesystem::is_regular_file(status)) {
            throw std::runtime_error("Unsupported " + std::string(group) +
                                     " entry: " + standard::pathToUtf8(path));
        } else if (directory || !isResourceMetadata(relative)) {
            visit({path, relative, directory});
        }
        it.increment(error);
        check(error);
    }
}

std::filesystem::path resourceUserDataRoot(const std::filesystem::path& root) {
    if (root.empty()) {
        return {};
    }
    if (!root.is_absolute()) {
        throw std::invalid_argument("User data root must be absolute");
    }
    const auto status =
        standard::inspectFile(root, "Failed to inspect user data root");
    if (std::filesystem::exists(status) &&
        !std::filesystem::is_directory(status)) {
        throw std::invalid_argument("User data root must be a real directory");
    }
    std::error_code error;
    const std::filesystem::path normalized =
        std::filesystem::weakly_canonical(root, error);
    if (error || normalized.empty()) {
        throw std::invalid_argument("Invalid user data root");
    }
    return normalized;
}

std::optional<std::filesystem::directory_entry> findLooseResource(
    const std::filesystem::path& root, const std::filesystem::path& relative) {
    if (root.empty()) {
        return std::nullopt;
    }
    if (relative.empty() || relative.is_absolute()) {
        throw std::invalid_argument("Resource path must be relative");
    }
    std::filesystem::path current = root;
    std::optional<std::filesystem::directory_entry> matched;
    for (const std::filesystem::path& segment : relative) {
        const std::string name = ludork::standard::pathToUtf8(segment);
        if (!validResourceSegment(name) ||
            name.find(':') != std::string::npos) {
            throw std::invalid_argument("Resource path is not canonical");
        }
        const auto currentStatus = standard::inspectFile(
            current, "Failed to inspect resource directory");
        if (!std::filesystem::exists(currentStatus)) {
            return std::nullopt;
        }
        if (std::filesystem::is_symlink(currentStatus)) {
            throw std::runtime_error("Resource symlinks are not supported: " +
                                     ludork::standard::pathToUtf8(current));
        }
        if (!std::filesystem::is_directory(currentStatus)) {
            throw std::runtime_error("Resource ancestor is not a directory: " +
                                     ludork::standard::pathToUtf8(current));
        }
        std::error_code error;
#ifdef __EMSCRIPTEN__
        // MEMFS and IDBFS look up names case-sensitively.
        matched.emplace(current / segment, error);
        if (error == std::errc::no_such_file_or_directory) {
            return std::nullopt;
        }
        if (error) {
            throw std::runtime_error("Failed to inspect resource: " +
                                     error.message());
        }
#else
        std::filesystem::directory_iterator iterator(current, error);
        if (error) {
            throw std::runtime_error(
                "Failed to enumerate resource directory: " + error.message());
        }
        matched.reset();
        const std::filesystem::directory_iterator end;
        while (iterator != end) {
            if (ludork::standard::pathToUtf8(iterator->path().filename()) ==
                name) {
                matched = *iterator;
                break;
            }
            iterator.increment(error);
            if (error) {
                throw std::runtime_error(
                    "Failed to enumerate resource directory: " +
                    error.message());
            }
        }
        if (!matched) {
            return std::nullopt;
        }
#endif
        const auto status = standard::inspectFile(matched->path(),
                                                  "Failed to inspect resource");
        if (!std::filesystem::exists(status)) {
            return std::nullopt;
        }
        if (std::filesystem::is_symlink(status)) {
            throw std::runtime_error(
                "Resource symlinks are not supported: " +
                ludork::standard::pathToUtf8(matched->path()));
        }
        if (!std::filesystem::is_directory(status) &&
            !std::filesystem::is_regular_file(status)) {
            throw std::runtime_error(
                "Unsupported resource entry: " +
                ludork::standard::pathToUtf8(matched->path()));
        }
        if (isResourceMetadata(name) &&
            std::filesystem::is_regular_file(status)) {
            return std::nullopt;
        }
        current = matched->path();
    }
    return matched;
}

std::filesystem::path resourceStoreRoot(
    const std::filesystem::path& runtimeRoot, const std::string& name,
    const bool packed) {
    std::error_code error;
    const std::filesystem::path normalized =
        std::filesystem::weakly_canonical(runtimeRoot, error);
    if (error || normalized.empty()) {
        throw std::invalid_argument("Invalid runtime root for " + name);
    }
    const std::filesystem::path selected =
        normalized /
        (name + (packed ? ludork::generated::resources::PackageExtension : ""));
    const std::filesystem::path alternate =
        normalized /
        (name + (packed ? "" : ludork::generated::resources::PackageExtension));
    const auto alternateStatus =
        standard::inspectFile(alternate, "Failed to inspect " + name);
    if (std::filesystem::exists(alternateStatus)) {
        throw std::runtime_error(
            "Runtime root must contain only " + name +
            (packed ? ludork::generated::resources::PackageExtension : "") +
            " for the selected resource layout");
    }
    const auto status =
        standard::inspectFile(selected, "Failed to inspect resource root");
    if (std::filesystem::is_symlink(status)) {
        throw std::runtime_error(name + " must not be a filesystem link");
    }
    if (packed ? !std::filesystem::is_regular_file(status)
               : !std::filesystem::is_directory(status)) {
        throw std::runtime_error(
            "Runtime root must contain " + name +
            (packed ? ludork::generated::resources::PackageExtension : ""));
    }
    return normalized;
}

}  // namespace ludork::runtime::detail
