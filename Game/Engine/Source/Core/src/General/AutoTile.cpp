#include <General/AutoTile.hpp>
#include <Runtime/RuntimeDataReader.hpp>

#include <stdexcept>
#include <utility>

namespace {

void checkMaterial(const AutoTile& tile) {
    if (tile.material.empty() && !tile.materialParameters.empty()) {
        throw std::invalid_argument(
            "AutoTile material parameters require a material");
    }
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
    RuntimeData::Map result{
        {"name", RuntimeData(name)},
        {"fileName", RuntimeData(fileName)},
        {"passable", RuntimeData(passable)},
        {"material", RuntimeData(material)},
    };
    if (surfaceProperties != SurfaceProperties{}) {
        result.emplace("surfaceProperties",
                       RuntimeData(surfaceProperties.asDict()));
    }
    if (!materialParameters.empty()) {
        result.emplace("materialParameters", RuntimeData(materialParameters));
    }
    return result;
}

AutoTile AutoTile::fromData(const RuntimeData::Map& data) {
    namespace reader = ludork::runtime::value_reader;
    AutoTile autoTile;
    if (const auto* value = reader::findValue(data, "name")) {
        autoTile.name = reader::requireString(*value, "AutoTile.name");
    }
    if (const auto* value = reader::findValue(data, "fileName")) {
        autoTile.fileName = reader::requireString(*value, "AutoTile.fileName");
    }
    if (const auto* value = reader::findValue(data, "passable")) {
        autoTile.passable = reader::requireBool(*value, "AutoTile.passable");
    }
    if (const auto* value = reader::findValue(data, "material")) {
        autoTile.material = reader::requireString(*value, "AutoTile.material");
    }
    if (const auto* value = reader::findValue(data, "surfaceProperties")) {
        autoTile.surfaceProperties = SurfaceProperties::fromData(
            reader::requireMap(*value, "AutoTile.surfaceProperties"));
    }
    if (const auto* value = reader::findValue(data, "materialParameters")) {
        autoTile.materialParameters =
            reader::requireMap(*value, "AutoTile.materialParameters");
    }
    checkMaterial(autoTile);
    return autoTile;
}
