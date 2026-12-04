#include <PersistentStorage.hpp>
#include <Runtime/Data.hpp>
#include <Runtime/Json.hpp>

#include "BinaryData.hpp"

#include <DataFile.hpp>
#include <LudorkGenerated/ResourceFileConstants.hpp>
#include <StringUtils.hpp>
#include <Utf8Path.hpp>

#include <stdexcept>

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

RuntimeData ludork::runtime::loadExactData(
    const std::filesystem::path& resolved) {
    const std::string bytes = ludork::standard::readFileBytes(resolved);
    if (ludork::standard::lowercase(
            ludork::standard::pathToUtf8(resolved.extension())) ==
        ludork::generated::resources::EncryptedDataExtension) {
        return parseBinaryData(ludork::standard::decodeDataPayload(
            bytes, ludork::standard::pathToUtf8(resolved)));
    }
    return decodeData(bytes);
}

RuntimeData loadData(const std::filesystem::path& path) {
    return ludork::runtime::loadExactData(
        ludork::standard::resolveDataPath(path));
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
    ludork::standard::replacePersistentFileBytes(path, bytes);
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
