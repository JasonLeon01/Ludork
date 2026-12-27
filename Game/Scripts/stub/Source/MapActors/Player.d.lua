---@meta Source.MapActors.Player

---@class Source.MapActors.Player.SaveData
---@field playerClass  string
---@field tag          string
---@field position     integer[]
---@field childActors? Source.GameInstance.PlayerChildren

---@class Source.MapActors.Player.Player: Engine.Actor
---@field ID         string
---@field _classPath string
local Player = {}

---@param path string
---@return Source.MapActors.Player.Player
function Player.InitPlayer(path) end

---@return string
function Player:getClassPath() end

---@param path string
function Player:setClassPath(path) end

---@return Source.MapActors.Player.SaveData
function Player:asDict() end

---@param data Source.MapActors.Player.SaveData
---@return Source.MapActors.Player.Player
function Player.FromDict(data) end

return Player
