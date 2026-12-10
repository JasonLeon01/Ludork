local _METADATA = {
    MapSceneBase = {
        moduleReturn = true,
        attrs = {},
        bases = {
            { "GlobalCore", "SceneBase" },
        },
        getGameMap = {
            type = "function",
            parameters = {
                "self",
                self = { "Source.Scenes.MapSceneBase", "MapSceneBase" },
            },
            default = {
                [1] = "self",
            },
            ["return"] = {
                "gameMap",
                gameMap = { "Global.GameMap", "GameMap" },
            },
            Pure = true,
        },
        applyLoadedGame = {
            type = "function",
            parameters = {
                "self",
                "inst",
                self = { "Source.Scenes.MapSceneBase", "MapSceneBase" },
                inst = { "Source.GameInstance", "GameInstance" },
            },
            default = {
                [1] = "self",
            },
            ["return"] = {},
            ExecSplit = {
                "default",
                default = "nil",
            },
        },
        recordAddedActor = {
            type = "function",
            parameters = {
                "self",
                "actor",
                self = { "Source.Scenes.MapSceneBase", "MapSceneBase" },
                actor = { "Engine", "Actor" },
            },
            default = {
                [1] = "self",
            },
            ["return"] = {},
            ExecSplit = {
                "default",
                default = "nil",
            },
        },
        recordActorPosition = {
            type = "function",
            parameters = {
                "self",
                "actor",
                "position",
                self = { "Source.Scenes.MapSceneBase", "MapSceneBase" },
                actor = { "Engine", "Actor" },
                position = "sf.Vector2i",
            },
            default = {
                [1] = "self",
            },
            defaultUnset = { "position" },
            ["return"] = {},
            ExecSplit = {
                "default",
                default = "nil",
            },
        },
        recordDestroyedActor = {
            type = "function",
            parameters = {
                "self",
                "actor",
                self = { "Source.Scenes.MapSceneBase", "MapSceneBase" },
                actor = { "Engine", "Actor" },
            },
            default = {
                [1] = "self",
            },
            ["return"] = {},
            ExecSplit = {
                "default",
                default = "nil",
            },
        },
    },
}

return _METADATA
