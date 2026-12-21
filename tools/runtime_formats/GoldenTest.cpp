#include <Compression.hpp>
#include <DataFile.hpp>
#include <EncryptedPayload.hpp>
#include <FileAccess.hpp>
#include <Runtime/AssetStore.hpp>
#include <Runtime/Data.hpp>
#include <Utf8Path.hpp>

#include <cstdint>
#include <filesystem>
#include <iostream>
#include <span>
#include <stdexcept>
#include <string>
#include <string_view>

namespace {
namespace fs = std::filesystem;
namespace runtime = ludork::runtime;
namespace standard = ludork::standard;
using standard::readFileBytes;

std::span<const std::uint8_t> bytes(std::string_view input) {
    return {reinterpret_cast<const std::uint8_t*>(input.data()), input.size()};
}

std::string_view text(std::span<const std::uint8_t> input) {
    return {reinterpret_cast<const char*>(input.data()), input.size()};
}

void require(bool valid, const std::string& name) {
    if (!valid) {
        throw std::runtime_error("Unexpected golden data: " + name);
    }
}

void checkRejected(const fs::path& directory, const auto& load) {
    for (const auto& item : fs::directory_iterator(directory)) {
        try {
            load(item.path());
        } catch (const std::runtime_error&) {
            continue;
        }
        throw std::runtime_error("Accepted invalid input: " +
                                 standard::pathToUtf8(item.path()));
    }
}

void checkData() {
    const RuntimeData expected = runtime::loadExactData("source.json");
    const auto payload = readFileBytes("payload.bin");
    require(parseBinaryData(payload).equals(expected), "binary tree");
    for (const char* name : {"golden.ldc", "fnv.ldc", "python.ldc"}) {
        require(runtime::loadExactData(name).equals(expected), name);
    }
    const auto logical = fs::path(u8"Maps/\u96ea.json");
    const auto target = fs::path(u8"Data/Maps/\u96ea.ldc");
    runtime::writeDataFile(target, expected);
    const auto encoded = readFileBytes(target);
    require(standard::decodeDataPayload(encoded, "native") == payload,
            "native binary tree");
    require(standard::encodeDataPayload(logical, payload) == encoded,
            "logical Data path");
    runtime::writeDataFile(fs::absolute(target), expected);
    require(readFileBytes(target) == encoded, "absolute Data path");
    const auto relocated = fs::absolute("Data/another-project" / target);
    fs::create_directories(relocated.parent_path());
    runtime::writeDataFile(relocated, expected);
    require(readFileBytes(relocated) == encoded,
            "project under a Data directory");
    runtime::writeDataFile("staged.ldc", expected, logical);
    require(readFileBytes("staged.ldc") == encoded, "explicit source path");
    standard::writeFileBytes("data.zlib",
                             text(standard::compressZlib(bytes(payload), 9)));

    const fs::path cache = "Assets/Shaders/ShaderCache.ldc";
    const auto cacheBytes = standard::encodeDataPayload(cache, payload);
    for (const char* staged : {"stage-1.ldc", "stage-2.ldc"}) {
        runtime::writeDataFile(staged, expected, cache);
        require(readFileBytes(staged) == cacheBytes, staged);
    }
    const fs::path save = "Saves/Save_01.ldc";
    runtime::writeSaveFile(save, expected);
    require(
        readFileBytes(save) == standard::encodeDataPayload(save, payload, 3),
        "save path and compression level");

    checkRejected("bad-tree", [](const auto& path) {
        parseBinaryData(readFileBytes(path));
    });
    checkRejected("bad-data", [](const auto& path) {
        standard::decodeDataPayload(readFileBytes(path), "invalid data");
    });
}

void checkShader() {
    const auto source = readFileBytes("source.frag");
    const auto& format = standard::shaderFormat();
    const auto decode = [&](const fs::path& path) {
        return standard::decodeEncryptedPayload(bytes(readFileBytes(path)),
                                                format, "shader");
    };
    for (const char* name : {"golden.ldsc", "big-endian.ldsc", "python.ldsc"}) {
        require(decode(name) == source, name);
    }
    require(decode("empty.ldsc").empty(), "empty shader");
    const auto encoded = standard::encodeEncryptedPayload(
        source, "Effects/Cloud.frag", format, "native", "shader");
    standard::writeFileBytes("native.ldsc", text(encoded));
    standard::writeFileBytes("shader.zlib",
                             text(standard::compressZlib(bytes(source), 9)));
    checkRejected("bad-shader", decode);
}

void checkPackage() {
    const auto read = [](const fs::path& root, const std::string& name) {
        runtime::AssetStore assets;
        assets.configure(root, runtime::AssetStoreMode::Packed);
        return assets.readAll("/Game/Assets/" + name);
    };
    for (const std::string name : {"x.bin", "blocks.bin", "empty.bin"}) {
        require(read("packed", name) == standard::readPhysicalFile(
                                            fs::path("Assets") / name, "Asset"),
                name);
    }
    require(read("single", "x.bin") ==
                standard::readPhysicalFile("Assets/x.bin", "Asset"),
            "single");
    checkRejected("bad-pack", [&](const auto& path) {
        read(path, "x.bin");
    });
}
}  // namespace

int main() {
    try {
        checkData();
        checkShader();
        checkPackage();
    } catch (const std::exception& error) {
        std::cerr << error.what() << '\n';
        return 1;
    }
}
