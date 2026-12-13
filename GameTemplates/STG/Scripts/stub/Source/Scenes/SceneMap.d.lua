---@meta Source.Scenes.SceneMap

---@class Source.Scenes.SceneMap.SceneMap: Source.Scenes.MapSceneBase
---@field new                  fun(): Source.Scenes.SceneMap.SceneMap
---@field private _flight      Source.Stg.Flight
---@field private _hud         Source.Scenes.SceneMap.HUD.Controller
---@field private _nextPilot   Source.Stg.Pilot | nil
---@field private _leaderboard Source.Windows.WindowLeaderboard | nil
local Scene = {}

---@private
function Scene:_releaseFlight() end

function Scene:_disposeMapServices() end

function Scene:onInput() end

--- Saved maps are stage checkpoints. Reload at the configured start cell.
function Scene:_bindPlayer() end

--- Start the selected stage, carrying the pilot only on a normal stage clear.
---@param mapPath         string
---@param initialPosition sf.Vector2i | nil
---@return string
function Scene:loadMap(mapPath, initialPosition) end

---@param deltaTime number
function Scene:_tickMap(deltaTime) end

---@param deltaTime number
function Scene:_renderMap(deltaTime) end

return Scene
