---@meta Source.Utils.GameInstance.ChildActors

---@class Source.GameInstance.PlayerChild
---@field relativePosition? [number, number]
---@field destroyed?        boolean

---@alias Source.GameInstance.PlayerChildren table<string, Source.GameInstance.PlayerChild>

local ChildActors = {}

---@param tag string
---@return boolean
function ChildActors.IsLegacyPlayerTag(tag) end

---@param map  GameMap
---@param game Source.GameInstance.GameInstance
---@param path string
function ChildActors.BindMap(map, game, path) end

---@param player Source.MapActors.Player.Player
---@param saved? Source.GameInstance.PlayerChildren
function ChildActors.RestorePlayer(player, saved) end

---@param player Source.MapActors.Player.Player
function ChildActors.PreparePlayer(player) end

---@param player Source.MapActors.Player.Player
---@return Source.GameInstance.PlayerChildren | nil
function ChildActors.SavePlayer(player) end

---@param actor Engine.Actor
---@return boolean
function ChildActors.IsPlayerChild(actor) end

---@param actor Engine.Actor | nil
---@param tag   string
---@return boolean
function ChildActors.RecordDestroyed(actor, tag) end

---@param map    GameMap
---@param owner  Engine.Actor
---@param tag    string
---@param offset sf.Vector2f
---@return sf.Vector2f | nil
function ChildActors.RestoreOffset(map, owner, tag, offset) end

return ChildActors
