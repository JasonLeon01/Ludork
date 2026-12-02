---@meta Source.SceneComponents.MapBuilder.WorldRegionBuildState

---@class Source.SceneComponents.MapBuilder.WorldRegionBuildState.Resources
---@field requests        table<string, GlobalCore.TextureLoadRequest>
---@field priority        integer
---@field layers          Engine.TileLayer[]
---@field waitForGeometry boolean

---@class Source.SceneComponents.MapBuilder.WorldRegionBuildState.LayerResources
---@field nativeTerrain?        Engine.WorldTerrainLayer
---@field layerData             Global.GameMap.MapLayerData
---@field layerTileset          Engine.Tileset
---@field tileLayerData         Engine.TileLayerData
---@field layerTerrainOverrides table<integer, table<integer, Source.SceneComponents.WorldTerrainOverride>>
---@field autoTilePool          Engine.AutoTile[]
---@field autoTileIndexByKey    table<string, integer>

---@class Source.SceneComponents.MapBuilder.WorldRegionBuildState.State: Global.WorldGameMap.RegionBuildState
---@field layerBuildStates Source.SceneComponents.WorldLayerBuildState[] | nil

local WorldRegionBuildState = {}

---@param builder      Source.SceneComponents.SceneMapBuilder
---@param worldData    Global.WorldGameMap.WorldMapData
---@param region       Global.WorldGameMap.WorldRegionData
---@param data         Global.GameMap.SerializedMapData
---@param inst         Source.GameInstance.GameInstance
---@param worldPath    string
---@param addedActors  Source.GameInstance.AddedActorRecord[]
---@param movedActors  Source.GameInstance.WorldMovedActorRecord[]
---@param priorityRect Global.WorldGeometry.CellRect | nil
---@param terrain?     table<string, Engine.WorldTerrainLayer>
---@return Source.SceneComponents.MapBuilder.WorldRegionBuildState.State
function WorldRegionBuildState.Create(
    builder, worldData, region, data, inst, worldPath, addedActors, movedActors, priorityRect, terrain
) end

return WorldRegionBuildState
