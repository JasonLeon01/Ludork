#include <General/AutoTile.hpp>
#include <Runtime/StructuredArchive.hpp>

#include <stdexcept>
#include <utility>

namespace {

void checkMaterial(const AutoTile& tile) {
    if (tile.material.empty() && !tile.materialParameters.empty()) {
        throw std::invalid_argument(
            "AutoTile material parameters require a material");
    }
}

template <typename Archive, typename Tile>
void tileFields(const Archive& archive, Tile& tile) {
    archive.optional("name", tile.name);
    archive.optional("fileName", tile.fileName);
    archive.optional("passable", tile.passable);
    archive.optional("material", tile.material);
    archive.defaulted("surfaceProperties", tile.surfaceProperties,
                      SurfaceProperties{});
    archive.omitEmpty("materialParameters", tile.materialParameters);
}

}  // namespace

AutoTile::AutoTile(std::string name, std::string fileName, bool passable,
                   std::string material, SurfaceProperties surfaceProperties,
                   RuntimeData::Map materialParameters)
    : name(std::move(name)),
      fileName(std::move(fileName)),
      passable(passable),
      material(std::move(material)),
      surfaceProperties(surfaceProperties),
      materialParameters(std::move(materialParameters)) {}

RuntimeData::Map AutoTile::asDict() const {
    checkMaterial(*this);
    RuntimeData::Map result;
    tileFields(ludork::runtime::StructuredArchive::Writer(result, "AutoTile"),
               *this);
    return result;
}

AutoTile AutoTile::fromData(const RuntimeData::Map& data) {
    AutoTile autoTile;
    tileFields(ludork::runtime::StructuredArchive::Reader(data, "AutoTile"),
               autoTile);
    checkMaterial(autoTile);
    return autoTile;
}
