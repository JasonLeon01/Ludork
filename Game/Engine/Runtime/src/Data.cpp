#include <PersistentStorage.hpp>
#include <Runtime/Data.hpp>
#include <Runtime/Json.hpp>

#include "BinaryData.hpp"

#include <DataFile.hpp>
#include <LudorkGenerated/ResourceFileConstants.hpp>
#include <StringUtils.hpp>
#include <Utf8Path.hpp>

#include <stdexcept>
#ifdef __EMSCRIPTEN__
#include <chrono>
#include <optional>
#endif

namespace {

std::string encodeFile(const std::filesystem::path& path,
                       const RuntimeData& value, int compressionLevel) {
    const std::string extension = ludork::standard::lowercase(
        ludork::standard::pathToUtf8(path.extension()));
    if (extension == ludork::generated::resources::DataExtension) {
        return stringifyJSON(value);
    }
    if (extension == ludork::generated::resources::EncryptedDataExtension) {
        return ludork::standard::encodeDataPayload(
            path, ludork::runtime::encodeBinaryData(value), compressionLevel);
    }
    throw std::invalid_argument("Data file must use .json or .ldc: " +
                                ludork::standard::pathToUtf8(path));
}

}  // namespace

RuntimeData loadData(const std::filesystem::path& path) {
    const std::filesystem::path resolved =
        ludork::standard::resolveDataPath(path);
    const std::string bytes = ludork::standard::readFileBytes(resolved);
    if (ludork::standard::lowercase(
            ludork::standard::pathToUtf8(resolved.extension())) ==
        ludork::generated::resources::EncryptedDataExtension) {
        return parseBinaryData(ludork::standard::decodeDataPayload(
            bytes, ludork::standard::pathToUtf8(resolved)));
    }
    return decodeData(bytes);
}

RuntimeData loadData(const std::string& path) {
    return loadData(ludork::standard::pathFromUtf8(path));
}

void ludork::runtime::writeDataFile(const std::filesystem::path& path,
                                    const RuntimeData& value) {
    ludork::standard::writeFileBytes(path, encodeFile(path, value, 9));
}

void ludork::runtime::writeSaveFile(const std::filesystem::path& path,
                                    const RuntimeData& value) {
    const auto bytes = encodeFile(path, value, 3);
    if (path.has_parent_path()) {
        std::filesystem::create_directories(path.parent_path());
    }
#ifdef __EMSCRIPTEN__
    std::optional<std::string> previous;
    std::filesystem::file_time_type previousTime;
    if (std::filesystem::is_regular_file(path)) {
        previous = ludork::standard::readFileBytes(path);
        previousTime = std::filesystem::last_write_time(path);
    }
#endif
    ludork::standard::replaceFileBytes(path, bytes);
#ifdef __EMSCRIPTEN__
    try {
        // IDBFS compares millisecond timestamps to decide which files to sync.
        if (previous &&
            std::filesystem::last_write_time(path) <= previousTime) {
            std::filesystem::last_write_time(
                path, previousTime + std::chrono::milliseconds(1));
        }
        ludork::standard::persistStorage(path);
    } catch (...) {
        // IndexedDB rejected the transaction. Restore the visible MEMFS slot.
        if (previous) {
            ludork::standard::replaceFileBytes(path, *previous);
            std::filesystem::last_write_time(path, previousTime);
        } else {
            std::filesystem::remove(path);
        }
        throw;
    }
#endif
}

void saveData(const std::filesystem::path& path, const RuntimeData& value) {
    ludork::runtime::writeDataFile(path, value);
    ludork::standard::persistStorage(path);
}

void saveData(const std::string& path, const RuntimeData& value) {
    saveData(ludork::standard::pathFromUtf8(path), value);
}

bool dataExists(const std::filesystem::path& path) {
    return ludork::standard::dataFileExists(path);
}

bool dataExists(const std::string& path) {
    return dataExists(ludork::standard::pathFromUtf8(path));
}

RuntimeData decodeData(const std::string& bytes) {
    if (ludork::standard::isLdcData(bytes)) {
        return parseBinaryData(
            ludork::standard::decodeDataPayload(bytes, "memory"));
    }
    return parseJSONText(bytes);
}
