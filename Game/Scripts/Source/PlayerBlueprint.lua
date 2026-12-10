local GlobalData = require("Global.Data")

local PlayerBlueprint = {}

function PlayerBlueprint.Create(playerPath)
    local actor = assert(GlobalData.GenActorFromClassPath(playerPath, "PLAYER"), "Player blueprint class is missing")
    ---@cast actor Source.MapActors.Player.Player
    actor:setClassPath(playerPath)
    return actor
end

function PlayerBlueprint.RestorePosition(player, position)
    local positionX = position[1]
    local positionY = position[2]
    ---@cast positionX integer
    ---@cast positionY integer
    local mapPosition = sf.Vector2f.new(positionX, positionY)
    ---@cast mapPosition sf.Vector2f
    player:setMapPosition(mapPosition)
end

return PlayerBlueprint
