#pragma once

#include <CoreMinimal.hpp>
#include <EngineRuntimeApi.hpp>

#include <General/SurfaceProperties.hpp>
#include <Runtime/RuntimeData.hpp>

////////////////////////////////////////////////////////////
/// \brief AutoTile dataclass.

/// Defines an auto-tiling tile entry. Unlike `Tileset`, an `AutoTile`
/// represents a single logical tile whose appearance is derived from a
/// source image laid out in the standard 3-columns x 4-rows mini-tile
/// pattern. The image width may be a multiple of 3 cells when the
/// auto-tile is animated (one mini-pattern per animation frame).
///
/// Each `AutoTile` carries a single passability flag and a single
/// material because the whole entry behaves as one tile in gameplay.
////////////////////////////////////////////////////////////
BIND_CLASS(copyable = true)
struct LUDORK_ENGINE_API AutoTile {
    BIND_PROPERTY()
    std::string name = "";  ///< AutoTile name

    BIND_PROPERTY(meta(PathVars = "/Game/Assets/Autotiles"))
    std::string fileName =
        "";  ///< Canonical texture path under /Game/Assets/Autotiles

    BIND_PROPERTY()
    bool passable = true;  ///< Whether the auto-tile can be walked on

    BIND_PROPERTY(meta(PathRoot = "Data", PathVars = "Data/Materials",
                       PathFilter = "*.json"))
    std::string material;  ///< Material resource applied to the whole auto-tile

    BIND_PROPERTY()
    SurfaceProperties surfaceProperties;

    BIND_PROPERTY()
    RuntimeData::Map materialParameters;

    ////////////////////////////////////////////////////////////
    /// \brief Construct an auto-tile object
    ///
    /// - \param name AutoTile name
    /// - \param fileName Canonical texture path under
    /// /Game/Assets/Autotiles
    /// - \param passable Whether the auto-tile can be walked on
    /// - \param material Material applied to the whole auto-tile
    /// - \param surfaceProperties Surface values for the whole auto-tile
    /// - \param materialParameters Material parameter overrides
    ////////////////////////////////////////////////////////////
    BIND_INIT()
    AutoTile(std::string name = "", std::string fileName = "",
             bool passable = true, std::string material = "",
             SurfaceProperties surfaceProperties = {},
             RuntimeData::Map materialParameters = {});

    ////////////////////////////////////////////////////////////
    /// \brief Serialise the auto-tile to a dictionary.
    ///
    /// - \return Dictionary containing the auto-tile fields
    ///
    ////////////////////////////////////////////////////////////
    BIND_METHOD()
    RuntimeData::Map asDict() const;

    ////////////////////////////////////////////////////////////
    /// \brief Create an auto-tile object from a raw data dictionary.
    ///
    /// - \param data Raw dictionary, e.g. loaded from JSON or .dat
    /// - \return The created auto-tile object
    ////////////////////////////////////////////////////////////
    BIND_METHOD()
    static AutoTile fromData(const RuntimeData::Map& data);
};
