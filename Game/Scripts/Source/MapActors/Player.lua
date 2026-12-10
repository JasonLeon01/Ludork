local Engine = require("Engine")
local PlayerBlueprint = require("Source.PlayerBlueprint")

---@class (partial) Source.MapActors.Player.Player
local Player = { ID = "Player" }

function Player.InitPlayer(path)
    return PlayerBlueprint.Create(path)
end

function Player:getClassPath()
    return self._classPath
end

function Player:setClassPath(path)
    self._classPath = path
end

function Player:asDict()
    local pos = self:getMapCell()
    return { playerClass = self._classPath, tag = self.tag, position = { pos.x, pos.y } }
end

function Player.FromDict(data)
    local player = Player.InitPlayer(data.playerClass)
    player.tag = data.tag
    PlayerBlueprint.RestorePosition(player, data.position)
    return player
end

return class(Player, Engine.Actor)
