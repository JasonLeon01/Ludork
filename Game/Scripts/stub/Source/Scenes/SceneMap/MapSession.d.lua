---@meta Source.Scenes.SceneMap.MapSession

---@class Source.Scenes.SceneMap.MapSession.PendingWorldTransfer
---@field targetMap      string
---@field targetPosition sf.Vector2i

---@class Source.Scenes.SceneMap.MapSession
---@field protected _scene                 Source.Scenes.MapSceneBase
---@field protected _environment           Source.Scenes.SceneMap.Environment
---@field protected _mapBuilder            Source.SceneComponents.SceneMapBuilder
---@field protected _preparedEntry         Source.SceneComponents.SceneMapBuilder.PreparedEntry | nil
---@field protected _gameMap               GameMap | nil
---@field protected _mapFile               string | nil
---@field protected _pendingWorldTransfer  Source.Scenes.SceneMap.MapSession.PendingWorldTransfer | nil
---@field protected _mapTransferInProgress boolean
local MapSession = {}

---@param scene          Source.Scenes.MapSceneBase
---@param environment    Source.Scenes.SceneMap.Environment
---@param preparedEntry? Source.SceneComponents.SceneMapBuilder.PreparedEntry
---@param builder?       Source.SceneComponents.SceneMapBuilder
---@return Source.Scenes.SceneMap.MapSession
function MapSession.new(scene, environment, preparedEntry, builder) end

---@param scene          Source.Scenes.MapSceneBase
---@param environment    Source.Scenes.SceneMap.Environment
---@param preparedEntry? Source.SceneComponents.SceneMapBuilder.PreparedEntry
---@param builder?       Source.SceneComponents.SceneMapBuilder
function MapSession:init(scene, environment, preparedEntry, builder) end

---@return GameMap
function MapSession:getGameMap() end

---@return GameMap | nil
function MapSession:peekGameMap() end

---@return string | nil
function MapSession:getMapFile() end

---@return string
function MapSession:getCurrentRegionMap() end

--- Replace the runtime map after the scene has cancelled outgoing interactions.
--- The scene applies environment settings and publishes the map-change event after this returns.
---@param mapPath         string
---@param initialPosition sf.Vector2i | nil
---@return string, Global.GameMap.MapData | Global.WorldGameMap.WorldMapData
function MapSession:replaceMap(mapPath, initialPosition) end

--- Force the next destination application to reload the map and announce its region.
function MapSession:invalidateLoadedMap() end

function MapSession:cancelActorOperations() end

---@return boolean
function MapSession:isTransferInProgress() end

--- Cancel a queued transfer and release the frozen transition.
function MapSession:cancelPendingTransfers() end

--- Apply queued destinations after the outgoing frame has been frozen.
function MapSession:processPendingTransfers() end

function MapSession:dispose() end

---@private
---@param targetMap       string
---@param targetPosition  sf.Vector2i | nil
---@param blockTransition boolean
function MapSession:_applyMapDestination(targetMap, targetPosition, blockTransition) end

---@private
---@param targetMap      string
---@param targetPosition sf.Vector2i
function MapSession:_queueWorldTransfer(targetMap, targetPosition) end

---@private
---@param transferData Source.Scenes.SceneMap.MapSession.PendingWorldTransfer
function MapSession:_processWorldTransfer(transferData) end

---@param mapPath          string
---@param pos              sf.Vector2i | nil
---@param blockTransition? boolean
function MapSession:gotoMapAndPos(mapPath, pos, blockTransition) end

---@param actor Engine.Actor
function MapSession:recordAddedActor(actor) end

---@param actor    Engine.Actor
---@param position sf.Vector2i | nil
function MapSession:recordActorPosition(actor, position) end

---@param actor Engine.Actor
function MapSession:recordDestroyedActor(actor) end

---@param actorTag string
function MapSession:recordDestroyedActorTag(actorTag) end

---@param layerName string
---@param positions sf.Vector2i[]
function MapSession:recordTerrainDestructions(layerName, positions) end

---@param gameMap GameMap
function MapSession:releaseMap(gameMap) end

---@param worldMap Global.WorldGameMap.WorldGameMap
---@param actorTag string
function MapSession:suppressWorldActor(worldMap, actorTag) end

---@return boolean
function MapSession:canQueueTransfer() end

function MapSession.RequestTransition() end

--- Start a crossfade from the already captured departure frame before rendering the destination.
function MapSession.StartPreparedTransition() end

return MapSession
