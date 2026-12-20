---@meta GlobalFunctions.Scene

---@brief Transition to a map and optionally place the player at a tile coordinate.
---
--- - @param mapPath Path to the map data file (relative to Data/Maps/).
--- - @param blockTransition Whether to skip the map transition effect.
--- - @param position Target tile coordinate as an `sf.Vector2i`, or `nil` to keep the current position.
---@param mapPath         string
---@param blockTransition boolean
---@param position        sf.Vector2i | nil
function Scene.GotoMap(mapPath, blockTransition, position) end

---@brief Add a timer on the current scene.
---
--- - @param interval Time in seconds before the timer fires.
--- - @param blocking Whether scene input should be blocked until the timer fires.
--- - @return An operation completing with true after the timer callback.
---@param interval  number
---@param blocking? boolean
---@return Engine.AsyncOperation
function Scene.AddTimer(interval, blocking) end

---@brief Run the project's successful ending and resume at Finished, without changing scenes.
---@return Engine.AsyncOperation
function Scene.GameClear() end

---@brief Lock the current map camera to the player.
function Scene.LockCamera() end

---@brief Unlock the current map camera from the player.
function Scene.UnlockCamera() end

---@brief Attach the current map camera to an actor, or detach it when nil is passed.
---
--- - @param actor The actor for the camera to follow, or nil to stop following.
---@param actor Engine.Actor | nil
function Scene.AttachCamera(actor) end

---@brief Move the current map camera by a delta offset and clamp it to the map bounds.
---
--- - @param delta The `sf.Vector2f` viewport offset to apply.
---@param delta sf.Vector2f
function Scene.MoveCamera(delta) end

---@brief Create an actor from a blueprint path and spawn it on the current map.
---
--- - @param bpPath The blueprint class path, such as Data.Blueprints.Enemies.BP_Enemy_redKing.
--- - @param layerName The layer name to place the created actor on.
--- - @param position Optional `sf.Vector2i` tile coordinate for the created actor.
--- - @param tag Optional tag string for the created actor.
--- - @param emitCreateEvent Whether to run the actor's onCreate blueprint event.
--- - @return The created actor instance, or nil when the actor cannot be created.
---@param bpPath          string
---@param layerName       string
---@param position        sf.Vector2i | nil
---@param tag             string
---@param emitCreateEvent boolean
---@return Engine.Actor | nil
function Scene.CreateActorFromBPPath(bpPath, layerName, position, tag, emitCreateEvent) end

---@brief Create an actor from a blueprint path with per-instance class default overrides.
---
--- - @param bpPath The blueprint class path, such as Data.Blueprints.Enemies.BP_Enemy_redKing.
--- - @param defaults Class attribute defaults to override on the created actor instance.
--- - @param layerName The layer name to place the created actor on.
--- - @param position Optional `sf.Vector2i` tile coordinate for the created actor.
--- - @param tag Optional tag string for the created actor.
--- - @param emitCreateEvent Whether to run the actor's onCreate blueprint event.
--- - @return The created actor instance, or nil when the actor cannot be created.
---@param bpPath          string
---@param defaults        table<string, Global.Data.ClassVarValue> | nil
---@param layerName       string
---@param position        sf.Vector2i | nil
---@param tag             string
---@param emitCreateEvent boolean
---@return Engine.Actor | nil
function Scene.CreateActorFromBPPathWithDefaults(bpPath, defaults, layerName, position, tag, emitCreateEvent) end

---@brief Replace and persist one terrain tile on the current map.
---
--- - @param layerName The tile layer to edit.
--- - @param position The `sf.Vector2i` tile coordinate.
--- - @param tileID The replacement tile ID, autotile key, or nil.
---@param layerName string
---@param position  sf.Vector2i
---@param tileID    Global.GameMap.TerrainTileID
function Scene.DestroyTerrain(layerName, position, tileID) end

---@brief Replace and persist multiple terrain tiles on the current map.
---
--- - @param layerName The tile layer to edit.
--- - @param positions The `sf.Vector2i` tile coordinates.
--- - @param tileID The replacement tile ID, autotile key, or nil.
---@param layerName string
---@param positions sf.Vector2i[]
---@param tileID    Global.GameMap.TerrainTileID
function Scene.DestroyTerrainList(layerName, positions, tileID) end

---@brief Get the terrain tile ID on the current map.
---
--- - @param layerName The tile layer to query.
--- - @param position The `sf.Vector2i` tile coordinate.
--- - @return The static tile ID, autotile key, or nil.
---@param layerName string
---@param position  sf.Vector2i
---@return Global.GameMap.TerrainTileID
function Scene.GetTerrainTile(layerName, position) end

---@brief Get all current-map coordinates that match a tile ID on one layer.
---
--- - @param layerName The tile layer to query.
--- - @param tileID The static tile ID, autotile key, or nil.
--- - @return A list of matching tile coordinates.
---@param layerName string
---@param tileID    Global.GameMap.TerrainTileID
---@return sf.Vector2i[]
function Scene.GetTerrainTilePositions(layerName, tileID) end

---@brief Record an added actor for persistence on the current map scene.
---
--- - @param actor The added actor.
---@param actor Engine.Actor
function Scene.RecordAddedActor(actor) end

---@brief Record the blueprint owner as an added actor for persistence on the current map scene.
function Scene.SelfRecordAdded() end

---@brief Record an actor position change for persistence on the current map scene.
---
--- - @param actor The moved actor.
---@param actor Engine.Actor
function Scene.RecordActorPosition(actor) end

---@brief Record the blueprint owner's position change for persistence on the current map scene.
function Scene.SelfRecordActorPosition() end

---@brief Record a destroyed actor for persistence on the current map scene.
---
--- - @param actor The destroyed actor.
---@param actor Engine.Actor
function Scene.RecordDestroyedActor(actor) end

---@brief Record the blueprint owner as a destroyed actor for persistence on the current map scene.
function Scene.SelfRecordDestroyed() end

---@brief Record a destroyed actor for persistence and destroy it on the current map scene.
---
--- - @param actor The actor to record and destroy.
---@param actor Engine.Actor
function Scene.RecordAndDestroyActor(actor) end

---@brief Record the blueprint owner as destroyed for persistence and destroy it on the current map scene.
function Scene.SelfRecordAndDestroy() end

return Scene
