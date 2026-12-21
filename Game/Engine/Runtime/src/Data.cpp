#include <PersistentStorage.hpp>
#include <Runtime/Data.hpp>
#include <Runtime/Json.hpp>

#include "BinaryData.hpp"

#include <Compression.hpp>
#include <DataFile.hpp>
#include <FileAccess.hpp>
#include <LudorkGenerated/ResourceFileConstants.hpp>
#include <StringUtils.hpp>
#include <Utf8Path.hpp>

#include <stdexcept>
#include <string_view>

namespace {

std::filesystem::path dataSourcePath(const std::filesystem::path& path) {
    const auto normalized = path.lexically_normal();
    const std::filesystem::path data = ludork::generated::resources::DataGroup;
    auto part =
        normalized.has_root_directory() ? normalized.end() : normalized.begin();
    while (part != normalized.begin()) {
        --part;
        if (*part == data) {
            break;
        }
    }
    if (part == normalized.end() || *part != data) {
        return normalized;
    }
    std::filesystem::path relative;
    for (++part; part != normalized.end(); ++part) {
        relative /= *part;
    }
    return ludork::standard::logicalDataPath(relative);
}

std::string encodeFile(const std::filesystem::path& path,
                       const RuntimeData& value, int compressionLevel,
                       const std::filesystem::path& logicalPath) {
    const std::string extension = ludork::standard::lowercase(
        ludork::standard::pathToUtf8(path.extension()));
    if (extension == ludork::generated::resources::DataExtension) {
        return stringifyJSON(value);
    }
    if (extension == ludork::generated::resources::EncryptedDataExtension) {
        return ludork::standard::encodeDataPayload(
            logicalPath.empty() ? dataSourcePath(path) : logicalPath,
            ludork::runtime::encodeBinaryData(value), compressionLevel);
    }
    throw std::invalid_argument("Data file must use .json or .ldc: " +
                                ludork::standard::pathToUtf8(path));
}

RuntimeData decodeBytes(const std::string& bytes, bool encrypted,
                        std::string_view context) {
    const auto binary =
        ludork::standard::decodeBinaryPayload(bytes, encrypted, context);
    return ludork::runtime::parseDataPayload(binary ? *binary : bytes,
                                             binary.has_value());
}

}  // namespace

RuntimeData ludork::runtime::parseDataPayload(const std::string& bytes,
                                              bool binary) {
    return binary ? parseBinaryData(bytes) : parseJSONText(bytes);
}

RuntimeData ludork::runtime::loadExactData(
    const std::filesystem::path& resolved) {
    const bool encrypted = standard::isEncryptedDataPath(resolved);
    return decodeBytes(standard::readFileBytes(resolved), encrypted,
                       encrypted ? standard::pathToUtf8(resolved) : "memory");
}

RuntimeData loadData(const std::filesystem::path& path) {
    return ludork::runtime::loadExactData(
        ludork::standard::resolveDataPath(path));
}

RuntimeData loadData(const std::string& path) {
    return loadData(ludork::standard::pathFromUtf8(path));
}

void ludork::runtime::writeDataFile(const std::filesystem::path& path,
                                    const RuntimeData& value,
                                    const std::filesystem::path& logicalPath) {
    standard::writeFileBytes(
        path,
        encodeFile(path, value, standard::BestZlibCompression, logicalPath));
}

void ludork::runtime::writeSaveFile(const std::filesystem::path& path,
                                    const RuntimeData& value) {
    const auto bytes = encodeFile(path, value, 3, path.lexically_normal());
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
    return decodeBytes(bytes, false, "memory");
}
