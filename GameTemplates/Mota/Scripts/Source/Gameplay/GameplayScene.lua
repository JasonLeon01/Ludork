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

---@diagnostic disable-next-line: unused
function GameplayScene:requestGameOver(player, delay)
    error("GameplayScene.requestGameOver must be implemented")
end

return class(GameplayScene, MapSceneBase)
