#include <LudorkGenerated/ResourceFileConstants.hpp>
#include <UI/UiVector4CurveResource.hpp>

#include <Runtime/ConcurrentResourceCache.hpp>
#include <Curve.hpp>
#include <Vector4Curve.hpp>
#include <Vector4CurveData.hpp>
#include <Runtime/RuntimeDataReader.hpp>
#include <Runtime/StructuredArchive.hpp>
#include <Runtime/Data.hpp>

#include <Utf8Path.hpp>

#include <stdexcept>

namespace {

ludork::runtime::ConcurrentResourceCache<Curve, true>& scalarCurveCache() {
    static ludork::runtime::ConcurrentResourceCache<Curve, true> cache;
    return cache;
}

ludork::runtime::ConcurrentResourceCache<Vector4Curve, true>&
vector4CurveCache() {
    static ludork::runtime::ConcurrentResourceCache<Vector4Curve, true> cache;
    return cache;
}

template <typename Data, typename... Options>
Data readCurve(const RuntimeData& value, const std::string& source,
               const char* invalidType, const Options&... componentOptions) {
    using ludork::runtime::StructuredArchive;
    namespace reader = ludork::runtime::value_reader;
    const auto& fields = reader::requireMap(value, source);
    const StructuredArchive::Reader archive(fields, source);
    Data result;
    std::string type;
    if (!archive.optional("type", type) || type != result.type) {
        throw std::invalid_argument(invalidType + source);
    }
    archive.optional("name", result.name);
    archive.optional("defaultValue", result.defaultValue, componentOptions...);
    archive.optional("preInfinity", result.preInfinity);
    archive.optional("postInfinity", result.postInfinity);
    if (const RuntimeData* keys = reader::findValue(fields, "keys")) {
        const auto keyPath = StructuredArchive::fieldPath(source, "keys");
        const auto& array = reader::requireArray(*keys, keyPath);
        result.keys.reserve(array.size());
        for (const auto& item : array) {
            const auto path =
                StructuredArchive::elementPath(keyPath, result.keys.size());
            const StructuredArchive::Reader entry(
                reader::requireMap(item, path), path);
            auto& key = result.keys.emplace_back();
            entry.optional("time", key.time);
            entry.optional("value", key.value, componentOptions...);
            entry.optional("interpolation", key.interpolation);
            entry.optional("arriveTangent", key.arriveTangent,
                           componentOptions...);
            entry.optional("leaveTangent", key.leaveTangent,
                           componentOptions...);
        }
    }
    return result;
}

bool withinRoot(const std::filesystem::path& root,
                const std::filesystem::path& candidate) {
    auto rootIterator = root.begin();
    auto candidateIterator = candidate.begin();
    while (rootIterator != root.end()) {
        if (candidateIterator == candidate.end() ||
            *rootIterator != *candidateIterator) {
            return false;
        }
        ++rootIterator;
        ++candidateIterator;
    }
    return true;
}

std::filesystem::path curvePath(const std::filesystem::path& projectRoot,
                                const std::string& assetKey) {
    if (assetKey.empty() || assetKey.find('\0') != std::string::npos) {
        throw std::invalid_argument("UI curve asset key must be non-empty");
    }
    std::filesystem::path relative =
        ludork::standard::pathFromUtf8(assetKey).lexically_normal();
    if (relative.empty() || relative == "." || relative.is_absolute() ||
        relative.has_root_name() || relative.has_root_directory()) {
        throw std::invalid_argument("UI curve asset key must be relative: " +
                                    assetKey);
    }
    for (const std::filesystem::path& part : relative) {
        if (part == "..") {
            throw std::invalid_argument(
                "UI curve asset key cannot traverse directories: " + assetKey);
        }
    }
    if (relative.extension().empty()) {
        relative += ludork::generated::resources::DataExtension;
    } else if (relative.extension() !=
               ludork::generated::resources::DataExtension) {
        throw std::invalid_argument("UI curve asset key must reference JSON: " +
                                    assetKey);
    }
    const std::filesystem::path root =
        std::filesystem::weakly_canonical(projectRoot / "Data" / "Curves");
    const std::filesystem::path candidate =
        std::filesystem::weakly_canonical(root / relative);
    if (!withinRoot(root, candidate)) {
        throw std::invalid_argument("UI curve asset key escapes Data/Curves: " +
                                    assetKey);
    }
    if (!std::filesystem::is_regular_file(candidate)) {
        std::filesystem::path encrypted = candidate;
        encrypted.replace_extension(
            ludork::generated::resources::EncryptedDataExtension);
        encrypted = std::filesystem::weakly_canonical(encrypted);
        if (!withinRoot(root, encrypted)) {
            throw std::invalid_argument(
                "UI curve asset key escapes Data/Curves: " + assetKey);
        }
    }
    if (!dataExists(candidate)) {
        throw std::runtime_error("UI curve was not found: " +
                                 ludork::standard::pathToUtf8(candidate));
    }
    return candidate;
}

}  // namespace

std::shared_ptr<Curve> loadUiCurveResource(const std::string& assetKey) {
    return loadUiCurveResource(std::filesystem::current_path(), assetKey);
}

std::shared_ptr<Curve> loadUiCurveResource(
    const std::filesystem::path& projectRoot, const std::string& assetKey) {
    if (!std::filesystem::is_directory(projectRoot)) {
        throw std::invalid_argument("UI curve project root is not a directory");
    }
    const std::filesystem::path path =
        curvePath(std::filesystem::weakly_canonical(projectRoot), assetKey);
    const std::string cacheKey = ludork::standard::pathToUtf8(path);
    return scalarCurveCache().getOrLoad(cacheKey, [&]() {
        return Curve::fromData(readCurve<Curve::CurveData>(
            loadData(path), cacheKey, "UI curve must have type curve: "));
    });
}

std::shared_ptr<Vector4Curve> loadUiVector4CurveResource(
    const std::string& assetKey) {
    return loadUiVector4CurveResource(std::filesystem::current_path(),
                                      assetKey);
}

std::shared_ptr<Vector4Curve> loadUiVector4CurveResource(
    const std::filesystem::path& projectRoot, const std::string& assetKey) {
    if (!std::filesystem::is_directory(projectRoot)) {
        throw std::invalid_argument("UI curve project root is not a directory");
    }
    const std::filesystem::path path =
        curvePath(std::filesystem::weakly_canonical(projectRoot), assetKey);
    const std::string cacheKey = ludork::standard::pathToUtf8(path);
    return vector4CurveCache().getOrLoad(cacheKey, [&]() {
        return Vector4Curve::fromData(readCurve<Vector4CurveData>(
            loadData(path), cacheKey,
            "UI gradient curve must have type vector4Curve: ",
            " must have four components"));
    });
}

void clearUiVector4CurveResourceCache() noexcept {
    scalarCurveCache().clear();
    vector4CurveCache().clear();
}
