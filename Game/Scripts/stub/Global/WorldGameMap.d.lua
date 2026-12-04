---@meta Global.WorldGameMap

---@class Global.WorldGameMap.WorldTerrainDocument
---@field data Global.GameMap.SerializedMapData
---@field terrain table<string, Engine.WorldTerrainLayer>

---@class Global.WorldGameMap.WorldRegionEnvironmentData: Global.GameMap.MapEnvironmentData
---@field ambientLight sf.Color

---@class Global.WorldGameMap.WorldRegionData: Global.WorldGeometry.CellRect
---@field index                 integer
---@field map                   string
---@field path                  string
---@field payload               Global.WorldGameMap.RegionPayload | nil
---@field sleepTime             number | nil
---@field wasActive             boolean
---@field wakeTags              table<string, number> | nil
---@field publishState          Global.WorldGameMap.RegionPublishState | nil
---@field viewportRead?         FileBatchJob
---@field backgroundBuilder     Global.WorldGameMap.RegionBuildState | nil
---@field geometryRevision      integer | nil
---@field lightingRevision      integer | nil
---@field activeChunkGeneration integer | nil

---@class Global.WorldGameMap.WorldMapData
---@field type         "worldMap"
---@field worldName    string
---@field manifestPath string
---@field dataRoot     string
---@field width        integer
---@field height       integer
---@field layerOrder   string[]
---@field regions      Global.WorldGameMap.WorldRegionData[]
---@field fog          Engine.MapFogSettings
---@field panorama     string

---@alias Global.WorldGameMap.StreamingStats GlobalCore.WorldStreamingStats

---@class Global.WorldGameMap.TerrainEditBatch
---@field region Global.WorldGameMap.WorldRegionData
---@field positions sf.Vector2i[]
---@field keys table<string, boolean>

---@class Global.WorldGameMap.ObservedRootPosition
---@field x integer
---@field y integer

---@class Global.WorldGameMap.RegionPayload
---@field tilemap           Engine.Tilemap
---@field terrain           Global.GameMap.RegionTerrain
---@field actors            table<string, Engine.Actor[]>
---@field mapData           Global.WorldGameMap.WorldRegionEnvironmentData
---@field actorSet          table<Engine.Actor, boolean>
---@field definitionRegions table<Engine.Actor, string>
---@field worldRegion       Global.WorldGameMap.WorldRegionData | nil
---@field actorRoots        table<Engine.Actor, Engine.Actor>
---@field activeRoots       table<Engine.Actor, boolean>
---@field estimatedRuntimeBytes integer | nil

---@class Global.WorldGameMap.RegionBuildState
---@field completed              boolean
---@field ready                  boolean
---@field waitingForGeometry? boolean
---@field waitingForResources    boolean
---@field setResourcePriority    fun(priority: integer)
---@field resolvePendingResources fun()
---@field cancel                 fun()
---@field geometryRevision       integer
---@field actorPhaseComplete     boolean
---@field readyActorRootIndex?   integer
---@field queuedRootLayers?      table<Engine.Actor[], { indices: table<Engine.Actor, integer>, length: integer }>
---@field readyActorRoots        { actorRoot: Engine.Actor, actorLayer: string }[]
---@field actorPublishQueue      Engine.Actor[] | nil
---@field actorPublishIndex      integer | nil
---@field actorPublishRoot       Engine.Actor | nil
---@field actorPublishLayer      string | nil
---@field maximumStepMilliseconds number
---@field stageMaximumMilliseconds table<string, number>
---@field currentStage string
---@field currentStepMilliseconds number
---@field lastStepMaximumStage string
---@field lastStepMaximumMilliseconds number
---@field lastStepResumeCount integer
---@field payload                Global.WorldGameMap.RegionPayload | nil
---@field tileLayers             Engine.TileLayer[] | nil
---@field isCellReady            fun(position: sf.Vector2i): boolean
---@field isRectReady            fun(rect: Global.WorldGeometry.CellRect): boolean
---@field areActorsReady         fun(): boolean
---@field prepareActors          fun(deadline: number): boolean
---@field prepareRect            fun(rect: Global.WorldGeometry.CellRect, deadline: number): boolean
---@field step                   fun(deadline: number): Global.WorldGameMap.RegionPayload | nil

---@class Global.WorldGameMap.RegionPublishState
---@field builder         Global.WorldGameMap.RegionBuildState | nil
---@field conversion      FileBatchDataConversion | nil
---@field contentBytes    integer | nil
---@field priorityRect    Global.WorldGeometry.CellRect | nil
---@field forceActivate   boolean
---@field phase           Enums.WorldPublishPhase
---@field payload         Global.WorldGameMap.RegionPayload | nil
---@field initialActors   table<string, Engine.Actor[]>
---@field layerNames      string[]
---@field layerIndex      integer
---@field rootIndex       integer
---@field actorQueue      Engine.Actor[] | nil
---@field actorIndex      integer
---@field actorLayer      string
---@field actorRoot       Engine.Actor | nil
---@field indexedActors   Engine.Actor[]
---@field definitionRoots Engine.Actor[]

---@class Global.WorldGameMap.WorldGameMap: GameMap
---@field _worldConfig                 Global.WorldGameMap.WorldMapData
---@field _worldManifestPath           string
---@field _worldDataRoot               string
---@field _worldBounds                 Global.WorldGeometry.CellRect
---@field _worldRegions                Global.WorldGameMap.WorldRegionData[]
---@field _worldTerrainFactory? fun(region: Global.WorldGameMap.WorldRegionData, data: Global.GameMap.SerializedMapData, priorityRect: Global.WorldGeometry.CellRect | nil, terrain: table<string, Engine.WorldTerrainLayer>): Global.WorldGameMap.RegionBuildState
---@field _worldRegionFactory          fun(region: Global.WorldGameMap.WorldRegionData, data: Global.GameMap.SerializedMapData, priorityRect: Global.WorldGeometry.CellRect | nil): Global.WorldGameMap.RegionBuildState
---@field _worldStreamingState         GlobalCore.WorldStreamingState
---@field _worldActorsByTag            table<string, Engine.Actor>
---@field _worldActorLayers            table<Engine.Actor, string>
---@field _worldActorDefinitionRegions table<Engine.Actor, string>
---@field _worldActorRoots             table<Engine.Actor, Engine.Actor>
---@field _worldActorRegions           table<Engine.Actor, Global.WorldGameMap.WorldRegionData>
---@field _worldRootStates             table<Engine.Actor, Enums.WorldActorState>
---@field _worldRootSleepTimes         table<Engine.Actor, number>
---@field _worldLooseRoots             Engine.Actor[]
---@field _worldPendingRehomes         table<Engine.Actor, Global.WorldGameMap.WorldRegionData>
---@field _worldObservedRootPositions  table<Engine.Actor, Global.WorldGameMap.ObservedRootPosition>
---@field _worldDestroyedRootsDirty    boolean
---@field _worldActiveChunkBounds      Global.WorldGeometry.CellRect | nil
---@field _worldActiveChunkGeneration  integer
---@field _worldActiveChunkReconcilePending boolean
---@field _worldLooseActiveChunkGeneration integer
---@field _worldActivationDeferred        boolean
---@field _worldSuppressedActorTags    table<string, boolean>
---@field _worldSuppressedActorObjects table<Engine.Actor, boolean>
---@field _worldDestroyedActorTagProvider (fun(): string[]) | nil
---@field _worldAddedActorPositionRecorder (fun(actor: Engine.Actor, position: sf.Vector2i)) | nil
---@field _worldReservedTagSources     table<string, string>
---@field _worldRuntimeTagIndices      table<string, integer>
---@field _worldLayerOrder             string[]
---@field _worldLayerNames             table<string, boolean>
---@field _worldMovedActorRecorder     fun(actor: Engine.Actor, definitionRegion: string, currentRegion: string, layerName: string, position: sf.Vector2i) | nil
---@field _worldStreamJob              FileBatchJob | nil
---@field _worldStreamJobRegions       table<string, Global.WorldGameMap.WorldRegionData>
---@field _worldStreamBatchRegions     Global.WorldGameMap.WorldRegionData[]
---@field _worldActiveRect             Global.WorldGeometry.CellRect | nil
---@field _worldPreparedRect           Global.WorldGeometry.CellRect | nil
---@field _worldStreamingCameraPosition sf.Vector2f | nil
---@field _worldDisposed               boolean
---@field _worldPublishMilliseconds    number
---@field _worldPublishSlowStage       string
---@field _worldPublishSlowStageMilliseconds number
---@field _worldTransitionPublishThisTick boolean
---@field _worldPublishBudgetWarningEmitted boolean
---@field _worldLastReadyCameraPosition sf.Vector2f | nil
---@field new                          fun(config: Global.WorldGameMap.WorldMapData, regionFactory: fun(region: Global.WorldGameMap.WorldRegionData, data: Global.GameMap.SerializedMapData, priorityRect: Global.WorldGeometry.CellRect | nil): Global.WorldGameMap.RegionBuildState, reservedTags?: string[], terrainFactory?: fun(region: Global.WorldGameMap.WorldRegionData, data: Global.GameMap.SerializedMapData, priorityRect: Global.WorldGeometry.CellRect | nil, terrain: table<string, Engine.WorldTerrainLayer>): Global.WorldGameMap.RegionBuildState): Global.WorldGameMap.WorldGameMap
---@field private _REGION_SOURCE_CACHE_MULTIPLIER integer
---@field private _PREPARED_VIEWPORT_MARGIN_MULTIPLIER integer
local WorldGameMap = {}

---@param config        Global.WorldGameMap.WorldMapData
---@param regionFactory fun(region: Global.WorldGameMap.WorldRegionData, data: Global.GameMap.SerializedMapData, priorityRect: Global.WorldGeometry.CellRect | nil): Global.WorldGameMap.RegionBuildState
---@param reservedTags? string[]
---@param terrainFactory? fun(region: Global.WorldGameMap.WorldRegionData, data: Global.GameMap.SerializedMapData, priorityRect: Global.WorldGeometry.CellRect | nil, terrain: table<string, Engine.WorldTerrainLayer>): Global.WorldGameMap.RegionBuildState
function WorldGameMap:init(config, regionFactory, reservedTags, terrainFactory) end

---@return boolean
function WorldGameMap:isWorldMap() end

---@return string
function WorldGameMap:getManifestPath() end

---@param movedActorRecorder fun(actor: Engine.Actor, definitionRegion: string, currentRegion: string, layerName: string, position: sf.Vector2i)
function WorldGameMap:setMovedActorPersistenceCallback(movedActorRecorder) end

---@param destroyedActorTagProvider fun(): string[]
function WorldGameMap:setDestroyedActorTagProvider(destroyedActorTagProvider) end

---@param addedActorPositionRecorder fun(actor: Engine.Actor, position: sf.Vector2i)
function WorldGameMap:setAddedActorPositionPersistenceCallback(addedActorPositionRecorder) end

---@param tag string
function WorldGameMap:suppressActorTag(tag) end

---@return Global.WorldGameMap.StreamingStats
function WorldGameMap:getStreamingStats() end

function WorldGameMap:disposeStreaming() end

---@param path string
---@return Global.WorldGameMap.WorldRegionData | nil
function WorldGameMap:getRegionByPath(path) end

---@param position sf.Vector2i
---@return Global.WorldGameMap.WorldRegionData | nil, sf.Vector2i | nil
function WorldGameMap:getRegionPosition(position) end

---@param position sf.Vector2i
---@return Global.WorldGameMap.WorldRegionEnvironmentData | nil
function WorldGameMap:getEnvironmentDataAt(position) end

---@param position sf.Vector2i
---@return Global.WorldGameMap.WorldRegionData | nil
function WorldGameMap:ensureRegionLoadedAt(position) end

---@brief Synchronously prepare the initial Active neighbourhood and render the camera viewport at the player destination.
---
---The player must already be at `position`. Prepared-only placements remain asynchronous. Missing or malformed required child data raises an error; legal holes need no region payload.
---@param position sf.Vector2i
function WorldGameMap:prepareViewportAt(position) end

---@return Engine.Actor[]
function WorldGameMap:getAllActors() end

---@brief Get a detached Active-area rectangle, or the visible area before Active bounds exist, without loading regions.
---@return Global.WorldGeometry.CellRect
function WorldGameMap:getGameplayCellRect() end

---@param actor Engine.Actor
---@return string | nil
function WorldGameMap:getActorLayer(actor) end

---@param actor            Engine.Actor
---@param layer            string
---@param definitionRegion string
---@param emitCreateEvent  boolean | nil
function WorldGameMap:spawnPersistedWorldActor(actor, layer, definitionRegion, emitCreateEvent) end

---@param actor    Engine.Actor
---@param position sf.Vector2i | nil
function WorldGameMap:recordWorldActorPosition(actor, position) end

---@private
---@param root              Engine.Actor
---@param destinationRegion Global.WorldGameMap.WorldRegionData
---@param sourceRegion      Global.WorldGameMap.WorldRegionData | nil
---@param position          sf.Vector2i
---@param touchedRegions    table<Global.WorldGameMap.WorldRegionData, boolean> | nil
---@return table<Global.WorldGameMap.WorldRegionData, boolean> | nil, boolean
function WorldGameMap:_queuePendingWorldActorRehome(root, destinationRegion, sourceRegion, position, touchedRegions) end

---@private
---@param root              Engine.Actor
---@param sourceRegion      Global.WorldGameMap.WorldRegionData | nil
---@param destinationRegion Global.WorldGameMap.WorldRegionData | nil
---@param layerName         string
---@param position          sf.Vector2i
---@param touchedRegions    table<Global.WorldGameMap.WorldRegionData, boolean> | nil
---@return table<Global.WorldGameMap.WorldRegionData, boolean> | nil, boolean
function WorldGameMap:_transferWorldActorRoot(root, sourceRegion, destinationRegion, layerName, position, touchedRegions) end

---@private
---@param touchedRegions table<Global.WorldGameMap.WorldRegionData, boolean> | nil
---@param looseTouched   boolean
---@return table<Global.WorldGameMap.WorldRegionData, boolean> | nil, boolean
function WorldGameMap:_advancePendingWorldActorRehomes(touchedRegions, looseTouched) end

---@private
---@param root           Engine.Actor
---@param position       sf.Vector2i
---@param touchedRegions table<Global.WorldGameMap.WorldRegionData, boolean> | nil
---@param looseTouched   boolean
---@return table<Global.WorldGameMap.WorldRegionData, boolean> | nil, boolean
function WorldGameMap:_rehomeChangedWorldActorRoot(root, position, touchedRegions, looseTouched) end

---@private
---@param position sf.Vector2f | nil
---@return boolean
function WorldGameMap:_prepareWorldCameraPosition(position) end

---@private
---@param region       Global.WorldGameMap.WorldRegionData
---@param builder      Global.WorldGameMap.RegionBuildState
---@param requiredRect Global.WorldGeometry.CellRect
function WorldGameMap:_prepareWorldRegionRect(region, builder, requiredRect) end

return WorldGameMap
