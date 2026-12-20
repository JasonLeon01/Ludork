--- Each key is sent verbatim as ending. Add its optional display translations
--- to the H5MotaEndings worksheet in Data/Locale/Locale.xlsx.
---@type table<string, fun(scene: Source.Scenes.SceneMap.SceneMap): integer>
local boards = {
    H5MOTA_HP = function (scene)
        return scene:getPlayer().attributes.HP
    end,
}

return boards
