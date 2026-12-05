#include <Utils/Inner.hpp>

#include <DataFile.hpp>
#include <Runtime/AssetStore.hpp>
#include <Sha256.hpp>
#include <Utf8Path.hpp>
#ifdef __EMSCRIPTEN__
#include <Runtime/Json.hpp>
#endif

#include <filesystem>
#include <set>
#include <stdexcept>

namespace {

#ifdef __EMSCRIPTEN__
const std::string* packagedDigest(const std::string& path) {
    static const RuntimeData manifest =
        getJSONData(std::filesystem::path("/Game/WebAnimationInputs.json"));
    const auto* inputs = manifest.getIf<RuntimeData::Map>();
    if (!inputs) {
        throw std::runtime_error("Invalid Web animation input manifest");
    }
    const auto found = inputs->find(path);
    if (found == inputs->end()) {
        return nullptr;
    }
    const auto* digest = found->second.getIf<std::string>();
    if (!digest || digest->size() != 64) {
        throw std::runtime_error("Invalid Web animation input digest: " + path);
    }
    return digest;
}
#endif

std::string definitionDigest(const std::string& sourcePath) {
    const auto resolved = ludork::standard::resolveDataPath(
        ludork::standard::pathFromUtf8(sourcePath));
#ifdef __EMSCRIPTEN__
    const auto absolute =
        std::filesystem::absolute(resolved).lexically_normal();
    if (const auto* digest =
            packagedDigest(ludork::standard::pathToGenericUtf8(absolute))) {
        return *digest;
    }
#endif
    return ludork::standard::sha256(ludork::standard::readFileBytes(resolved));
}

std::string frameDigest(const std::string& path) {
    auto& store = ludork::runtime::assetStore();
#ifdef __EMSCRIPTEN__
    const auto stat = store.stat(path);
    if (!stat || stat->directory) {
        throw std::runtime_error("Animation frame asset not found: " + path);
    }
    if (!stat->fromUserData) {
        if (const auto* digest = packagedDigest(path)) {
            return *digest;
        }
    }
#endif
    const auto bytes = store.readAll(path);
    return ludork::standard::sha256(
        {reinterpret_cast<const char*>(bytes.data()), bytes.size()});
}

}  // namespace

std::string getAnimationCacheFingerprint(
    const std::string& sourcePath,
    const std::vector<std::string>& frameAssets) {
    std::string identity = "png+zlib:1";
    identity += definitionDigest(sourcePath);
    for (const auto& path : std::set(frameAssets.begin(), frameAssets.end())) {
        identity += path;
        identity.push_back('\0');
        identity += frameDigest(path);
    }
    return ludork::standard::sha256(identity);
}
