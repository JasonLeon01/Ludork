#include <General/Tileset.hpp>
#include <Runtime/RuntimeDataReader.hpp>
#include <Runtime/StructuredArchive.hpp>

#include <charconv>
#include <stdexcept>
#include <utility>

namespace {
namespace reader = ludork::runtime::value_reader;
using ludork::runtime::StructuredArchive;

template <typename Archive, typename TileSet>
void tilesetNames(const Archive& archive, TileSet& tileset) {
    archive.optional("name", tileset.name);
    archive.optional("fileName", tileset.fileName);
}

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
    const std::string source = StructuredArchive::fieldPath("Tileset", name);
    for (const auto& [key, value] : reader::requireMap(*entries, source)) {
        int index = -1;
        const auto parsed =
            std::from_chars(key.data(), key.data() + key.size(), index);
        if (parsed.ec != std::errc{} || parsed.ptr != key.data() + key.size() ||
            index < 0 || std::to_string(index) != key) {
            throw std::invalid_argument("Invalid tile number in " + source +
                                        ": " + key);
        }
        read(index, value, StructuredArchive::fieldPath(source, key));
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
    RuntimeData::Map result;
    const StructuredArchive::Writer writer(result, "Tileset");
    tilesetNames(writer, *this);
    writer.field("passable", passable);
    writer.field("materials", RuntimeData(std::move(references)));
    writer.field("dir4", dir4);
    RuntimeData::Map surfaces;
    for (const auto& [index, surface] : surfaceProperties) {
        if (surface != SurfaceProperties{}) {
            surfaces.emplace(
                tileKey(index),
                StructuredArchive::write(surface, "Tileset.surfaceProperties"));
        }
    }
    if (!surfaces.empty()) {
        writer.field("surfaceProperties", RuntimeData(std::move(surfaces)));
    }
    RuntimeData::Map overrides;
    for (const auto& [index, values] : materialParameters) {
        if (!values.empty()) {
            requireMaterial(*this, index);
            overrides.emplace(tileKey(index), RuntimeData(values));
        }
    }
    if (!overrides.empty()) {
        writer.field("materialParameters", RuntimeData(std::move(overrides)));
    }
    return result;
}

Tileset Tileset::fromData(const RuntimeData::Map& data) {
    Tileset result;
    tilesetNames(StructuredArchive::Reader(data, "Tileset"), result);
    if (const auto* found = reader::findValue(data, "passable")) {
        const std::string source = "Tileset.passable";
        const auto& values = array(*found, source);
        result.passable.reserve(values.size());
        for (const auto& value : values) {
            result.passable.push_back(
                StructuredArchive::read<bool>(value, source));
        }
    }
    if (const auto* found = reader::findValue(data, "dir4")) {
        const std::string entrySource = "Tileset.dir4 entry";
        const std::string directionSource = "Tileset.dir4 direction";
        const auto& entries = array(*found, "Tileset.dir4");
        result.dir4.reserve(entries.size());
        for (const auto& value : entries) {
            const auto& values = array(value, entrySource);
            if (values.size() != 4) {
                throw std::invalid_argument(
                    "Tileset.dir4 requires four directions per entry");
            }
            std::array<bool, 4> entry;
            for (std::size_t index = 0; index < 4; ++index) {
                entry[index] = StructuredArchive::read<bool>(values[index],
                                                             directionSource);
            }
            result.dir4.push_back(entry);
        }
    }
    readSparse(
        data, "materials",
        [&](int index, const RuntimeData& value, const std::string& source) {
            auto path = StructuredArchive::read<std::string>(value, source);
            if (path.empty()) {
                throw std::invalid_argument(source + " must not be empty");
            }
            result.materials.emplace(index, std::move(path));
        });
    readSparse(
        data, "surfaceProperties",
        [&](int index, const RuntimeData& value, const std::string& source) {
            const auto surface =
                StructuredArchive::read<SurfaceProperties>(value, source);
            if (surface != SurfaceProperties{}) {
                result.surfaceProperties.emplace(index, surface);
            }
        });
    readSparse(
        data, "materialParameters",
        [&](int index, const RuntimeData& value, const std::string& source) {
            auto values =
                StructuredArchive::read<RuntimeData::Map>(value, source);
            if (!values.empty()) {
                requireMaterial(result, index);
                result.materialParameters.emplace(index, std::move(values));
            }
        });
    return result;
}
