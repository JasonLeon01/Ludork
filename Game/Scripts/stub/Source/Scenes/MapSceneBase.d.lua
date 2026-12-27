---@meta Source.Scenes.MapSceneBase

---@class Source.Scenes.MapSceneBase: GlobalCore.SceneBase
---@field new                               fun(): Source.Scenes.MapSceneBase
---@field inst                              Source.GameInstance.GameInstance
---@field player                            Source.MapActors.Player.Player
---@field protected _gameplayRequestsActive boolean
---@field protected _maps                   Source.Scenes.SceneMap.MapSession
---@field protected _preparedEntry          Source.SceneComponents.SceneMapBuilder.PreparedEntry | nil
---@field protected _windows                Source.Scenes.SceneMap.SaveWindows
---@field protected _environment            Source.Scenes.SceneMap.Environment
---@field protected _localeChangedToken     integer | nil
---@field protected _mapInputBlockFrames    integer
local Scene = {}

---@brief Set the game instance for this scene.
---
--- - @param inst The GameInstance to use.
---@param inst Source.GameInstance.GameInstance
function Scene:setInst(inst) end

--- Prepare the initial standalone map's detached Actors before activating the scene.
---@async
function Scene:prepareInitialMap() end

---@brief Restore map-configured BGM/BGS and panorama after a scene-stack return, then start a transition.
---
--- Returning clears temporary weather and restarts music from the configured offset.
--- Initial entry preserves the environment prepared while creating the map.
function Scene:onEnter() end

---@brief Forward fixed timestep updates to the game map.
---
--- - @param fixedDelta Fixed timestep in seconds.
---@param fixedDelta number
function Scene:onFixedTick(fixedDelta) end

---@brief Handle map hotkeys on the window thread.
function Scene:onInput() end

---@param frames? integer
function Scene:blockMapInput(frames) end

---@return boolean
function Scene:isGameplayRequestActive() end

---@return Source.GameInstance.GameInstance
function Scene:getGameInstance() end

---@return Source.MapActors.Player.Player
function Scene:getPlayer() end

--- Inspect the loaded map without requiring the session to be ready.
---@return GameMap | nil
function Scene:peekGameMap() end

---@return GameMap
function Scene:getGameMap() end

---@brief Transition to a map and set the player position.
---
--- - @param mapPath Path to the map data file.
--- - @param pos The position to place the player.
--- - @param blockTransition Whether to skip the map transition effect.
---@param mapPath          string
---@param pos              sf.Vector2i | nil
---@param blockTransition? boolean
function Scene:gotoMapAndPos(mapPath, pos, blockTransition) end

---@brief Record an added root Actor for persistence. Attached children are skipped.
---
--- - @param actor The added actor.
---@param actor Engine.Actor
function Scene:recordAddedActor(actor) end

---@brief Record an actor position change for persistence, including an authored root's world-region ownership.
---
--- - @param actor The moved actor.
---@param actor    Engine.Actor
---@param position sf.Vector2i | nil
function Scene:recordActorPosition(actor, position) end

---@brief Record a destroyed actor for persistence.
---
--- - @param actor The destroyed actor.
---@param actor Engine.Actor
function Scene:recordDestroyedActor(actor) end

---@brief Record destruction by tag. A player child remains live until explicitly destroyed or the player returns.
---
--- Other world tags suppress their resident actor trees without loading an absent region.
---@param actorTag string
function Scene:recordDestroyedActorTag(actorTag) end

---@brief Persist terrain changes already applied to the current map.
---
--- - @param layerName The changed tile layer.
--- - @param positions The positions successfully changed by GameMap.
---@param layerName string
---@param positions sf.Vector2i[]
function Scene:recordTerrainDestructions(layerName, positions) end

---@brief Open the save/load UI on the Save tab without the menu.
---@return boolean
function Scene:openSaveUI() end

---@brief Open the save/load UI on the Load tab without the menu.
---@return boolean
function Scene:openLoadUI() end

---@brief Replace the current map BGM.
---
--- - @param bgm Canonical music asset path under /Game/Assets/Musics.
--- - @param bgmFilter Optional music filter to apply.
---@param bgm       string
---@param bgmFilter Engine.MusicFilter | nil
function Scene:playBgm(bgm, bgmFilter) end

---@brief Set a filter attribute on the current BGM music.
---
--- - @param attr The filter attribute name.
--- - @param value The filter attribute value.
---@param attr  string
---@param value Global.Audio.MusicFilterValue
function Scene:setBgmFilter(attr, value) end

---@brief Set a filter attribute on the current BGS music.
---
--- - @param attr The filter attribute name.
--- - @param value The filter attribute value.
---@param attr  string
---@param value Global.Audio.MusicFilterValue
function Scene:setBgsFilter(attr, value) end

---@brief Prepare map services and load the starting map.
function Scene:onCreate() end

---@brief Stop map BGM/BGS, clear weather and panorama, and mark the environment for restoration on return.
function Scene:onQuit() end

---@brief Ensure map BGM/BGS are stopped when scene is destroyed.
function Scene:onDestroy() end

---@private
function Scene:_cancelInteractions() end

---@private
function Scene:_cancelPendingRequests() end

function Scene:refreshLocale() end

---@brief Forward per-frame updates to the game map.
---
--- - @param deltaTime Elapsed time in seconds.
---@param deltaTime number
function Scene:onTick(deltaTime) end

---@brief Forward late-update to the game map.
---
--- - @param deltaTime Elapsed time in seconds.
---@param deltaTime number
function Scene:onLateTick(deltaTime) end

---@brief Load and generate a game map from data.
---
--- - @param mapPath Path to the map data file.
--- - @return Resolved map data file path.
---@param mapPath         string
---@param initialPosition sf.Vector2i | nil
---@return string
function Scene:loadMap(mapPath, initialPosition) end

---@brief Apply a loaded game instance and force-reload the cached map.
---
--- - @param inst The restored game instance from a save file.
---@param inst Source.GameInstance.GameInstance
function Scene:applyLoadedGame(inst) end

function Scene:_createMapServices() end

function Scene:_disposeMapServices() end

function Scene:_bindPlayer() end

---@param deltaTime number
function Scene:_tickMap(deltaTime) end

---@param deltaTime number
function Scene:_renderMap(deltaTime) end

return Scene
