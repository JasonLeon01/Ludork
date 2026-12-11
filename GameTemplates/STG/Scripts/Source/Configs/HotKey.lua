local SceneMap = require("Source.Scenes.SceneMap")

---@cast SceneMap Source.Scenes.SceneMap.SceneMap & Class.ClassType<Source.Scenes.SceneMap.SceneMap>

---@class Source.Configs.HotKey.Binding
---@field Scene                Class.ClassType<Source.Scenes.SceneMap.SceneMap>
---@field Filter               string[] | nil
---@field FunctionWhenPressed  (fun(scene: Source.Scenes.SceneMap.SceneMap): boolean | nil) | nil
---@field FunctionWhenReleased (fun(scene: Source.Scenes.SceneMap.SceneMap): boolean | nil) | nil

---@type table<sf.Keyboard.Key, Source.Configs.HotKey.Binding>
local HotKey = {
    [sf.Keyboard.Key.F5] = {
        Scene = SceneMap,
        Filter = { "casual" },
        FunctionWhenPressed = SceneMap.openSaveUI,
        FunctionWhenReleased = nil,
    },
    [sf.Keyboard.Key.L] = {
        Scene = SceneMap,
        Filter = { "casual" },
        FunctionWhenPressed = SceneMap.openLoadUI,
        FunctionWhenReleased = nil,
    },
}

return HotKey
