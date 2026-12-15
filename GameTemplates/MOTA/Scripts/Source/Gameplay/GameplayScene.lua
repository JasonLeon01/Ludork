local MapSceneBase = require("Source.Scenes.MapSceneBase")

local GameplayScene = {}

---@diagnostic disable-next-line: unused
function GameplayScene:requestFloorStep(teleporter, step)
    error("GameplayScene.requestFloorStep must be implemented")
end

---@diagnostic disable-next-line: unused
function GameplayScene:requestMapTransfer(teleporter, mapPath, position, record)
    error("GameplayScene.requestMapTransfer must be implemented")
end

function GameplayScene:showDamageText(player, damage, delay)
    if damage <= 0 then
        return
    end
    local gameMap = self:getGameMap()
    local function show()
        if not player:isDestroyed() and player:getMap() == gameMap and gameMap:getPlayer() == player then
            gameMap:addDamageText(tostring(damage), player:getPosition(), player)
        end
    end
    if delay > 0 then
        self:addTimer(delay, show)
    else
        show()
    end
end

---@diagnostic disable-next-line: unused
function GameplayScene:requestGameOver(player, delay)
    error("GameplayScene.requestGameOver must be implemented")
end

return class(GameplayScene, MapSceneBase)
