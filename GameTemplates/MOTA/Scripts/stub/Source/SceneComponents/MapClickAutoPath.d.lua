---@meta Source.SceneComponents.MapClickAutoPath
---@class MapClickAutoPath.Plan
---@field routeSteps   sf.Vector2i[]
---@field route        sf.Vector2i[]
---@field goalPassable boolean

---@class MapClickAutoPath.Path
---@field routeSteps sf.Vector2i[]
---@field route      sf.Vector2i[]

---@class Source.SceneComponents.MapClickAutoPath: ComponentBase
---@field InstantClickMove     boolean                                    Complete the route on the first click or tap. Defaults to false.
---@field _parent              GameMap
---@field _routeState          PathRouteState
---@field _dangerState         Source.SceneComponents.MovementDangerState
---@field _autoPathing         boolean
---@field _activeGoal          sf.Vector2i | nil
---@field _routeDangerRevision integer | nil
---@field _pendingGoals        sf.Vector2i[]
---@field _previewMapX         integer | nil
---@field _previewMapY         integer | nil
local MapClickAutoPath = {}

---@param gameMap     GameMap
---@param routeState  PathRouteState
---@param dangerState Source.SceneComponents.MovementDangerState
---@return Source.SceneComponents.MapClickAutoPath
function MapClickAutoPath.new(...) end

---@brief Component that pathfinds and moves an actor to the clicked tile.
---
--- A mouse click or touch tap starts a route. With InstantClickMove disabled,
--- clicking or tapping the route endpoint again completes it immediately.

---@brief Initialise the MapClickAutoPath component.
--- - gameMap: The game map this component operates on.
--- - routeState: The path route state to use for path preview.
--- - dangerState: The current movement-special danger grid.
---@param gameMap     GameMap
---@param routeState  PathRouteState
---@param dangerState Source.SceneComponents.MovementDangerState
function MapClickAutoPath:init(gameMap, routeState, dangerState) end

--- Cancel pending goals, active movement and the route preview for this controller.
function MapClickAutoPath:cancel() end

---@param gameMap GameMap
function MapClickAutoPath.CancelForMap(gameMap) end

---@brief Queue pathfinding goals from left mouse clicks and touch taps.
---@param deltaTime number
function MapClickAutoPath:onLateTick(deltaTime) end

---@brief Update pathfinding and movement logic.
---
--- This method processes pending goals, builds pathfinding plans,
--- and moves the player actor along the calculated paths.
---@param deltaTime number
function MapClickAutoPath:onTick(deltaTime) end

return MapClickAutoPath
