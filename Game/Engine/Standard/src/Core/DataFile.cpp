#include <chrono>
#include <optional>
#ifdef __EMSCRIPTEN__
#include "BrowserStorageGuard.hpp"
#endif
#include <DataFile.hpp>
#include <FileAccess.hpp>
#include <FileOperations.hpp>
#include <StringUtils.hpp>
#include <LudorkGenerated/EncryptedPayloadConstants.hpp>
#include <LudorkGenerated/ResourceFileConstants.hpp>
#include <EncryptedPayload.hpp>
#include <ReadOnlyFileProvider.hpp>
#include <Utf8Path.hpp>

#include <algorithm>
#include <atomic>
#include <cerrno>
#include <cstdint>
#include <cstdio>
#include <filesystem>
#include <fstream>
#include <stdexcept>
#include <string>
#include <system_error>
#include <vector>

namespace ludork::standard {

namespace {

constexpr EncryptedPayloadFormat DataFormat{
    .magic = ludork::generated::encrypted::DataMagic,
    .maximumSourceSize = ludork::generated::encrypted::MaximumDataSize,
    .formatName = "data",
};

}  // namespace

bool isEncryptedDataPath(const std::filesystem::path& path) {
    return ludork::standard::lowercase(pathToUtf8(path.extension())) ==
           ludork::generated::resources::EncryptedDataExtension;
}

std::optional<std::filesystem::path> encryptedDataAlternative(
    const std::filesystem::path& path) {
    if (lowercase(pathToUtf8(path.extension())) !=
        ludork::generated::resources::DataExtension) {
        return std::nullopt;
    }
    std::filesystem::path encrypted = path;
    encrypted.replace_extension(
        ludork::generated::resources::EncryptedDataExtension);
    return encrypted;
}

std::filesystem::path resolveDataPath(const std::filesystem::path& path) {
    if (const auto resolved = resolveReadOnlyDataPath(path)) {
        return *resolved;
    }
    if (fileExists(path)) {
        return path;
    }
    if (auto encrypted = encryptedDataAlternative(path);
        encrypted && fileExists(*encrypted)) {
        return *encrypted;
    }
    return path;
}

std::filesystem::path logicalDataPath(const std::filesystem::path& path) {
    if (!isEncryptedDataPath(path)) {
        return path;
    }
    std::filesystem::path logical = path;
    logical.replace_extension(ludork::generated::resources::DataExtension);
    return logical;
}

bool dataFileExists(const std::filesystem::path& path) {
    return fileExists(resolveDataPath(path));
}

void writeFileBytes(const std::filesystem::path& path, std::string_view bytes) {
    std::ofstream output(path, std::ios::binary | std::ios::trunc);
    if (!output) {
        throw std::runtime_error("Failed to open data file for writing: " +
                                 pathToUtf8(path));
    }
    output.write(bytes.data(), static_cast<std::streamsize>(bytes.size()));
    output.close();
    if (!output) {
        throw std::runtime_error("Failed to write data file: " +
                                 pathToUtf8(path));
    }
}

bool isLdcData(std::string_view bytes) {
    return bytes.size() >= DataFormat.magic.size() &&
           std::equal(DataFormat.magic.begin(), DataFormat.magic.end(),
                      bytes.begin());
}

std::optional<std::string> decodeBinaryPayload(std::string_view bytes,
                                               bool encrypted,
                                               std::string_view context) {
    if (encrypted || isLdcData(bytes)) {
        return decodeDataPayload(bytes, context);
    }
    return std::nullopt;
}

void replaceFileBytes(const std::filesystem::path& path,
                      std::string_view bytes) {
    static std::atomic<std::uint64_t> sequence{};
    std::filesystem::path temporary;
    std::FILE* output;
    do {
        temporary =
            path.parent_path() /
            (".ludork-save-" + std::to_string(sequence.fetch_add(1)) + ".tmp");
#ifdef _WIN32
        output = _wfopen(temporary.c_str(), L"wbx");
#else
        output = std::fopen(temporary.c_str(), "wbx");
#endif
    } while (!output && errno == EEXIST);
    if (!output) {
        const std::error_code error(errno, std::generic_category());
        throw std::system_error(
            error, "Cannot create temporary file " + pathToUtf8(temporary));
    }
    const bool written =
        std::fwrite(bytes.data(), 1, bytes.size(), output) == bytes.size();
    const bool closed = std::fclose(output) == 0;
    const auto error = written && closed
                           ? replaceFile(temporary, path, {.retry = true})
                           : std::make_error_code(std::errc::io_error);
    if (error) {
        std::error_code ignored;
        removePhysicalFile(temporary, ignored, {.retry = true});
        throw std::system_error(error,
                                "Cannot replace file " + pathToUtf8(path));
    }
}

void replacePersistentFileBytes(const std::filesystem::path& path,
                                std::string_view bytes) {
#ifdef __EMSCRIPTEN__
    const detail::BrowserStorageGuard storage;
    std::optional<std::string> previous;
    std::filesystem::file_time_type previousTime;
    if (std::filesystem::is_regular_file(path)) {
        previous = readFileBytes(path);
        previousTime = std::filesystem::last_write_time(path);
    }
#endif
    replaceFileBytes(path, bytes);
#ifdef __EMSCRIPTEN__
    try {
        // IDBFS compares millisecond timestamps to decide which files to sync.
        if (previous &&
            std::filesystem::last_write_time(path) <= previousTime) {
            std::filesystem::last_write_time(
                path, previousTime + std::chrono::milliseconds(1));
        }
        storage.persistFile(path);
    } catch (...) {
        // IndexedDB rejected the transaction. Restore the visible MEMFS file.
        if (previous) {
            replaceFileBytes(path, *previous);
            std::filesystem::last_write_time(path, previousTime);
        } else {
            std::error_code error;
            removePhysicalFile(path, error);
            if (error) {
                throw std::filesystem::filesystem_error(
                    "Cannot roll back new file", path, error);
            }
        }
        throw;
    }
#endif
}

std::string decodeDataPayload(std::string_view bytes,
                              std::string_view context) {
    return decodeEncryptedPayload(
        {reinterpret_cast<const std::uint8_t*>(bytes.data()), bytes.size()},
        DataFormat, context);
}

std::string encodeDataPayload(const std::filesystem::path& path,
                              const std::string& payload) {
    return encodeDataPayload(path, payload, BestZlibCompression);
}

std::string encodeDataPayload(const std::filesystem::path& path,
                              const std::string& payload,
                              int compressionLevel) {
    const std::vector<std::uint8_t> encoded = encodeEncryptedPayload(
        payload, pathToGenericUtf8(path), DataFormat, pathToUtf8(path),
        "binary data", compressionLevel);
    return {encoded.begin(), encoded.end()};
}

}  // namespace ludork::standard
