#include "ResourceFileInfo.hpp"

#include <limits>
#include <stdexcept>
#include <string>

namespace ludork::runtime::detail {

std::uint64_t resourceFileSize(const std::filesystem::path& path,
                               std::string_view failurePrefix,
                               std::string_view overflowMessage) {
    std::error_code error;
    const std::uintmax_t size = std::filesystem::file_size(path, error);
    if (error) {
        throw std::runtime_error(std::string(failurePrefix) + error.message());
    }
    if (size > std::numeric_limits<std::uint64_t>::max()) {
        throw std::runtime_error(std::string(overflowMessage));
    }
    return static_cast<std::uint64_t>(size);
}

}  // namespace ludork::runtime::detail
