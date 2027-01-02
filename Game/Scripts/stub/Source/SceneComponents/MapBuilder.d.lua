---@meta Source.SceneComponents.MapBuilder

---@class Source.SceneComponents.WorldLayerValidationState
---@field layerOrders       table<integer, string[] | nil>
---@field loadedRegionCount integer

---@class Source.SceneComponents.WorldActorDescriptorBase
---@field layer    string
---@field position sf.Vector2i

---@class Source.SceneComponents.WorldAuthoredActorDescriptor: Source.SceneComponents.WorldActorDescriptorBase
---@field kind       "authored"
---@field normalised Global.Data.ActorData

---@class Source.SceneComponents.WorldAddedActorDescriptor: Source.SceneComponents.WorldActorDescriptorBase
---@field kind   "added"
---@field record Source.GameInstance.AddedActorRecord

---@class Source.SceneComponents.WorldMovedActorDescriptor: Source.SceneComponents.WorldActorDescriptorBase
---@field kind   "moved"
---@field record Source.GameInstance.WorldMovedActorRecord

---@alias Source.SceneComponents.WorldActorDescriptor Source.SceneComponents.WorldAuthoredActorDescriptor | Source.SceneComponents.WorldAddedActorDescriptor | Source.SceneComponents.WorldMovedActorDescriptor

---@class Source.SceneComponents.WorldTileBlockRow
---@field n         integer
---@field [integer] integer

---@class Source.SceneComponents.WorldTileBlock
---@field n         integer
---@field [integer] Source.SceneComponents.WorldTileBlockRow

---@class Source.SceneComponents.WorldTerrainOverride
---@field tileID Global.GameMap.TerrainTileID

---@class Source.SceneComponents.WorldLayerBuildState
---@field tileLayer             Engine.TileLayer
---@field nativeTerrain?        Engine.WorldTerrainLayer
---@field layerData             Global.GameMap.MapLayerData
---@field layerTileset          Engine.Tileset
---@field rawAutoTiles          Global.GameMap.SerializedAutoTileRow[] | nil
---@field layerTerrainOverrides table<integer, table<integer, Source.SceneComponents.WorldTerrainOverride>>
---@field autoTileIndexByKey    table<string, integer>
---@field autoTilePoolSize      integer
---@field tileBlock?            Source.SceneComponents.WorldTileBlock
---@field autoTileBlock?        Source.SceneComponents.WorldTileBlock
---@field dataChunksByKey       table<string, Global.WorldGeometry.CellRect>
---@field writtenDataChunks     table<string, boolean>
---@field width                 integer
---@field height                integer

---@brief Build map runtime objects for SceneMap.
---@class Source.SceneComponents.SceneMapBuilder
local SceneMapBuilder = {}

---@return Source.SceneComponents.SceneMapBuilder
function SceneMapBuilder.new(...) end

---@param data integer[] | nil
---@return sf.Color
function SceneMapBuilder.BuildAmbientLight(data) end

---@brief Resolve a map key or file path to an existing map data file.
---
--- - @param mapPath Map key or map file path.
--- - @param currentMap Current map path used to inherit extension.
--- - @return Resolved map file path relative to ``Data/Maps``.
---@param mapPath    string
---@param currentMap string | nil
---@return string
function SceneMapBuilder:resolveMapPath(mapPath, currentMap) end

---@brief Load map data from JSON format.
---
--- - @param mapPath Map key or map file path.
--- - @param currentMap Current map path used to inherit extension.
--- - @param conversion Pending conversion of this file's parsed JSON, consumed once instead of reading again.
--- - @return Resolved map path and loaded map data.
---@param mapPath     string
---@param currentMap  string | nil
---@param conversion? FileBatchDataConversion
---@return string, Global.GameMap.MapData | Global.WorldGameMap.WorldMapData
function SceneMapBuilder:loadMapData(mapPath, currentMap, conversion) end

---@param mapPath    string
---@param currentMap string | nil
---@param position   sf.Vector2i | nil
---@return string, sf.Vector2i | nil, boolean, Global.WorldGameMap.WorldRegionData | nil
function SceneMapBuilder:resolveMapDestination(mapPath, currentMap, position) end

---@brief Convert a map path to an on-disk path under ``Data/Maps``.
---
--- - @param mapPath Map file path relative to ``Data/Maps``.
--- - @return On-disk map data path.
---@param mapPath string
---@return string
function SceneMapBuilder.GetMapDataPath(mapPath) end

---@brief Generate a tilemap from map layer data.
---
--- - @param data Map layer data.
--- - @param layerOrder Ordered layer names.
--- - @param width Map width in tiles.
--- - @param height Map height in tiles.
--- - @return Generated tilemap.
---@param data           table<string, Global.GameMap.MapLayerData>
---@param layerOrder     string[]
---@param width          integer
---@param height         integer
---@param beforeResolve? fun(requests: table<string, GlobalCore.TextureLoadRequest>)
---@return Engine.Tilemap
function SceneMapBuilder.GenerateTilemap(data, layerOrder, width, height, beforeResolve) end

---@alias Source.SceneComponents.SceneMapBuilder.ActorBatch fun(deadline?: number): table<string, Engine.Actor[]> | nil

--- Build detached Actors in placement order. Resume with a new perfCounter deadline after a nil result.
---@param data Global.GameMap.MapData
---@return Source.SceneComponents.SceneMapBuilder.ActorBatch
function SceneMapBuilder.CreateActorBatch(data) end

---@class Source.SceneComponents.SceneMapBuilder.PreparedEntry
---@field file    string
---@field data    Global.GameMap.MapData
---@field actors  table<string, Engine.Actor[]>
---@field tilemap Engine.Tilemap

--- Prepare terrain and detached Actors in cooperative slices for entry or transfer to an ordinary map.
---@async
---@param mapPath      string
---@param workSeconds? number
---@return Source.SceneComponents.SceneMapBuilder.PreparedEntry | nil
function SceneMapBuilder:prepareInitialMap(mapPath, workSeconds) end

---@brief Generate a game map from serialised map data.
---
--- - @param data Map data.
--- - @param camera Optional camera.
--- - @param emitCreateEvents Whether actor/component create events should run.
--- - @param previewOnly Whether to skip resources only needed by the live map.
--- - @return Generated game map.
---@param data              Global.GameMap.MapData
---@param camera            GlobalCore.Camera | nil
---@param emitCreateEvents? boolean
---@param previewOnly       boolean | nil
---@param tilemap           Engine.Tilemap | nil          Prebuilt terrain snapshot; omitted to generate from serialised map data.
---@param preparedActors?   table<string, Engine.Actor[]> Detached Actors prepared for this map data.
---@return GameMap
function SceneMapBuilder:generateGameMap(data, camera, emitCreateEvents, previewOnly, tilemap, preparedActors) end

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
function SceneMapBuilder:createWorldRegionBuildState(
    worldData, region, data, inst, worldPath, addedActors, movedActors, priorityRect, terrain
) end

---@param worldPath       string
---@param worldData       Global.WorldGameMap.WorldMapData
---@param inst            Source.GameInstance.GameInstance
---@param initialPosition sf.Vector2i | nil
---@return Global.WorldGameMap.WorldGameMap
function SceneMapBuilder:generateWorldGameMap(worldPath, worldData, inst, initialPosition) end

---@param gameMap          GameMap
---@param addedActors      Source.GameInstance.AddedActorRecord[]
---@param emitCreateEvents boolean | nil
function SceneMapBuilder:applyAddedActors(gameMap, addedActors, emitCreateEvents) end

--- Restore terrain, added Actors, positions and destroyed Actors on an ordinary map without create events.
---@param gameMap GameMap
---@param inst    Source.GameInstance.GameInstance
---@param mapFile string
function SceneMapBuilder:applyPersistentState(gameMap, inst, mapFile) end

---@brief Resolve a region map key to a map data path.
---
--- - @param mapKey Region map key or map file path.
--- - @param currentMap Current map path used to inherit extension.
--- - @return Resolved map file path.
---@param mapKey     string
---@param currentMap string | nil
---@return string
function SceneMapBuilder:resolveRegionMapPath(mapKey, currentMap) end

---@param records      Source.GameInstance.WorldMovedActorRecord[]
---@param targetRegion Global.WorldGameMap.WorldRegionData | nil
---@return Source.GameInstance.WorldMovedActorRecord[]
function SceneMapBuilder:selectWorldMovedActors(records, targetRegion) end

---@param actor           Engine.Actor
---@param destroyedActors table<string, boolean>
---@return boolean
function SceneMapBuilder:pruneDestroyedActorTree(actor, destroyedActors) end

---@param actorRecord          Source.GameInstance.AddedActorRecord | Source.GameInstance.WorldMovedActorRecord
---@param actorPositions       table<string, sf.Vector2i>
---@param destroyedActors      table<string, boolean>
---@param preserveRootPosition boolean
---@return Engine.Actor | nil
---@param loadTexture?         fun(path: string): sf.Texture
function SceneMapBuilder:generatePersistedActor(
    actorRecord, actorPositions, destroyedActors, preserveRootPosition, loadTexture
) end

---@param actorsByTag table<string, Engine.Actor>
---@param root        Engine.Actor
function SceneMapBuilder:indexActorTreeByTag(actorsByTag, root) end

---@param region       Global.WorldGameMap.WorldRegionData
---@param width        integer
---@param height       integer
---@param priorityRect Global.WorldGeometry.CellRect | nil
---@return Global.WorldGeometry.CellRect[], Global.WorldGeometry.CellRect[], integer
function SceneMapBuilder:createWorldRegionChunks(region, width, height, priorityRect) end

---@param region       Global.WorldGameMap.WorldRegionData
---@param width        integer
---@param height       integer
---@param priorityRect Global.WorldGeometry.CellRect | nil
---@return Global.WorldGeometry.CellRect[], integer
function SceneMapBuilder:createWorldTileGraphicsChunks(region, width, height, priorityRect) end

---@param data                Global.GameMap.SerializedMapData
---@param terrainDestructions table<string, table<string, Source.GameInstance.TerrainChangeRecord>>
---@param yieldStep           fun()
---@return table<string, table<integer, table<integer, Source.SceneComponents.WorldTerrainOverride>>>
---@async
function SceneMapBuilder:createWorldTerrainOverrides(data, terrainDestructions, yieldStep) end

---@param layerState Source.SceneComponents.WorldLayerBuildState
---@param chunk      Global.WorldGeometry.CellRect
function SceneMapBuilder:writeWorldLayerDataChunk(layerState, chunk) end

---@param layerState Source.SceneComponents.WorldLayerBuildState
---@param chunk      Global.WorldGeometry.CellRect
---@param deadline   number
---@return boolean
function SceneMapBuilder:prepareWorldLayerNativeChunk(layerState, chunk, deadline) end

---@param gameMap GameMap
function SceneMapBuilder:_configureInteractiveMap(gameMap) end

return SceneMapBuilder
