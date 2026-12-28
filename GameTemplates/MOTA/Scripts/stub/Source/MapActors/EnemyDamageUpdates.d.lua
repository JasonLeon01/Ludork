---@meta Source.MapActors.EnemyDamageUpdates

---@alias Source.MapActors.EnemyDamageUpdates.Hints table<Source.MapActors.EnemyDamageText, boolean>

---@class Source.MapActors.EnemyDamageUpdates.Queue
---@field members Source.MapActors.EnemyDamageUpdates.Hints
---@field hidden  Source.MapActors.EnemyDamageUpdates.Hints
---@field pending Source.MapActors.EnemyDamageUpdates.Hints?
---@field all     boolean

---@class Source.MapActors.EnemyDamageUpdates.PlayerEvent
---@field owner Engine.Actor
---@field kind  Enums.PlayerChangeKind

local EnemyDamageUpdates = {}

--- Register a readout. Prepare it immediately on a visible layer, or before the layer is next drawn.
---@param hint Source.MapActors.EnemyDamageText
function EnemyDamageUpdates.Attach(hint) end

--- Stop tracking a sleeping or removed readout.
---@param hint Source.MapActors.EnemyDamageText
function EnemyDamageUpdates.Detach(hint) end

--- Refresh this readout before its map is drawn.
---@param hint Source.MapActors.EnemyDamageText
function EnemyDamageUpdates.Request(hint) end

--- Refresh active readouts after a shared display setting changes.
function EnemyDamageUpdates.RequestAll() end

--- Release all remaining registrations when this map is closed.
---@param gameMap GameMap
function EnemyDamageUpdates.ReleaseMap(gameMap) end

return EnemyDamageUpdates
