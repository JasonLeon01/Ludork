#include <Runtime/CacheFiles.hpp>
#include <FileAccess.hpp>
#include <FileOperations.hpp>
#include <Utf8Path.hpp>

#include <stdexcept>

namespace ludork::runtime {

void CacheFiles::rename(const std::filesystem::path& source,
                        const std::filesystem::path& destination,
                        const std::atomic<bool>& stop) {
    const auto error = standard::replaceFile(source, destination,
                                             {.retry = true, .stop = &stop});
    if (error) {
        throw std::filesystem::filesystem_error("Cannot rename cache", source,
                                                destination, error);
    }
}

void CacheFiles::remove(const std::filesystem::path& path,
                        const std::atomic<bool>& stop) {
    std::error_code error;
    standard::removePhysicalFile(path, error, {.retry = true, .stop = &stop});
    if (error) {
        throw std::filesystem::filesystem_error("Cannot remove cache", path,
                                                error);
    }
}

std::string CacheFiles::read(const std::filesystem::path& path) {
    requireOrdinary(path);
    return standard::readPhysicalFileBytes(
        path, "Cannot read cache: ", "Cannot read complete cache: ");
}

bool CacheFiles::requireOrdinary(const std::filesystem::path& path) {
    const auto status = standard::inspectFile(path, "Cannot inspect cache");
    if (!std::filesystem::exists(status)) {
        return false;
    }
    if (!std::filesystem::is_directory(status) &&
        !std::filesystem::is_regular_file(status)) {
        throw std::runtime_error("Unsupported cache entry: " +
                                 ludork::standard::pathToUtf8(path));
    }
    return std::filesystem::is_directory(status);
}

void CacheFiles::requireTree(const std::filesystem::path& path) {
    if (requireOrdinary(path)) {
        for (const auto& child : std::filesystem::directory_iterator(path)) {
            requireTree(child.path());
        }
    }
}

}  // namespace ludork::runtime
