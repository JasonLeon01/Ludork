#include <General/Tileset.hpp>
#include <Runtime/RuntimeDataReader.hpp>

#include <charconv>
#include <stdexcept>
#include <utility>

namespace {
namespace reader = ludork::runtime::value_reader;

const RuntimeData::Array& array(const RuntimeData& value,
                                const std::string& name) {
    if (const auto* object = value.getIf<RuntimeData::Map>();
        object && object->empty()) {
        static const RuntimeData::Array empty;
        return empty;
    }
    return reader::requireArray(value, name);
}

template <typename Read>
void readSparse(const RuntimeData::Map& data, const std::string& name,
                Read read) {
    const auto* entries = reader::findValue(data, name);
    if (!entries) {
        return;
    }
    const std::string source = "Tileset." + name;
    for (const auto& [key, value] : reader::requireMap(*entries, source)) {
        int index = -1;
        const auto parsed =
            std::from_chars(key.data(), key.data() + key.size(), index);
        if (parsed.ec != std::errc{} || parsed.ptr != key.data() + key.size() ||
            index < 0 || std::to_string(index) != key) {
            throw std::invalid_argument("Invalid tile number in " + source +
                                        ": " + key);
        }
        read(index, value, source + "." + key);
    }
}

void requireMaterial(const Tileset& tileset, int index) {
    if (!tileset.materials.contains(index)) {
        throw std::invalid_argument(
            "Tileset material parameters require a material at " +
            std::to_string(index));
    }
}

std::string tileKey(int index) {
    if (index < 0) {
        throw std::invalid_argument("Tileset tile numbers must be nonnegative");
    }
    return std::to_string(index);
}
}  // namespace

Tileset::Tileset(std::string name, std::string fileName,
                 std::vector<bool> passable,
                 std::unordered_map<int, std::string> materials,
                 std::vector<std::array<bool, 4>> dir4,
                 std::unordered_map<int, SurfaceProperties> surfaceProperties,
                 std::unordered_map<int, RuntimeData::Map> materialParameters)
    : name(std::move(name)),
      fileName(std::move(fileName)),
      passable(std::move(passable)),
      materials(std::move(materials)),
      dir4(std::move(dir4)),
      surfaceProperties(std::move(surfaceProperties)),
      materialParameters(std::move(materialParameters)) {}

RuntimeData::Map Tileset::asDict() const {
    RuntimeData::Map references;
    for (const auto& [index, path] : materials) {
        if (path.empty()) {
            throw std::invalid_argument(
                "Tileset material paths must not be empty");
        }
        references.emplace(tileKey(index), RuntimeData(path));
    }
    RuntimeData::Array passability;
    for (const bool value : passable) {
        passability.emplace_back(value);
    }
    RuntimeData::Array directions;
    for (const auto& value : dir4) {
        RuntimeData::Array entry;
        for (const bool direction : value) {
            entry.emplace_back(direction);
        }
        directions.emplace_back(std::move(entry));
    }
    RuntimeData::Map result{{"name", RuntimeData(name)},
                            {"fileName", RuntimeData(fileName)},
                            {"passable", RuntimeData(std::move(passability))},
                            {"materials", RuntimeData(std::move(references))},
                            {"dir4", RuntimeData(std::move(directions))}};
    RuntimeData::Map surfaces;
    for (const auto& [index, surface] : surfaceProperties) {
        if (surface != SurfaceProperties{}) {
            surfaces.emplace(tileKey(index), RuntimeData(surface.asDict()));
        }
    }
    if (!surfaces.empty()) {
        result.emplace("surfaceProperties", RuntimeData(std::move(surfaces)));
    }
    RuntimeData::Map overrides;
    for (const auto& [index, values] : materialParameters) {
        if (!values.empty()) {
            requireMaterial(*this, index);
            overrides.emplace(tileKey(index), RuntimeData(values));
        }
    }
    if (!overrides.empty()) {
        result.emplace("materialParameters", RuntimeData(std::move(overrides)));
    }
    return result;
}

Tileset Tileset::fromData(const RuntimeData::Map& data) {
    Tileset result;
    if (const auto found = data.find("name"); found != data.end()) {
        result.name = reader::requireString(found->second, "Tileset.name");
    }
    if (const auto found = data.find("fileName"); found != data.end()) {
        result.fileName =
            reader::requireString(found->second, "Tileset.fileName");
    }
    if (const auto found = data.find("passable"); found != data.end()) {
        for (const auto& value : array(found->second, "Tileset.passable")) {
            result.passable.push_back(
                reader::requireBool(value, "Tileset.passable"));
        }
    }
    if (const auto found = data.find("dir4"); found != data.end()) {
        for (const auto& value : array(found->second, "Tileset.dir4")) {
            const auto& values = array(value, "Tileset.dir4 entry");
            if (values.size() != 4) {
                throw std::invalid_argument(
                    "Tileset.dir4 requires four directions per entry");
            }
            std::array<bool, 4> entry;
            for (std::size_t index = 0; index < 4; ++index) {
                entry[index] = reader::requireBool(values[index],
                                                   "Tileset.dir4 direction");
            }
            result.dir4.push_back(entry);
        }
    }
    readSparse(
        data, "materials",
        [&](int index, const RuntimeData& value, const std::string& source) {
            const std::string& path = reader::requireString(value, source);
            if (path.empty()) {
                throw std::invalid_argument(source + " must not be empty");
            }
            result.materials.emplace(index, path);
        });
    readSparse(
        data, "surfaceProperties",
        [&](int index, const RuntimeData& value, const std::string& source) {
            const auto surface =
                SurfaceProperties::fromData(reader::requireMap(value, source));
            if (surface != SurfaceProperties{}) {
                result.surfaceProperties.emplace(index, surface);
            }
        });
    readSparse(
        data, "materialParameters",
        [&](int index, const RuntimeData& value, const std::string& source) {
            const auto& values = reader::requireMap(value, source);
            if (!values.empty()) {
                requireMaterial(result, index);
                result.materialParameters.emplace(index, values);
            }
        });
    return result;
}
