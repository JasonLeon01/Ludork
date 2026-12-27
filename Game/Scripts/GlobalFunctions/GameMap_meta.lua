local _METADATA = {
    GameMap = {
        attrs = {},
        GetCurrentGameMap = {
            type = "function",
            parameters = {},
            ["return"] = { "map", map = { "Global.GameMap", "GameMap" } },
            Pure = true,
        },
        IsLayerVisible = {
            type = "function",
            parameters = { "layerName", layerName = "string" },
            ["return"] = { "visible", visible = "bool" },
            Pure = true,
        },
        SetLayerVisible = {
            type = "function",
            parameters = { "layerName", "visible", layerName = "string", visible = "bool" },
            default = { [2] = true },
            ["return"] = {},
            ExecSplit = { "default", default = "nil" },
        },
        GetActorByTag = {
            type = "function",
            parameters = {
                "tag",
                tag = "string",
            },
            ["return"] = {
                "actor",
                actor = {
                    "Engine",
                    "Actor",
                },
            },
            Pure = true,
        },
        GetAllActors = {
            type = "function",
            parameters = {},
            ["return"] = {
                "actors",
                actors = {
                    "Engine",
                    "Actor[]",
                },
            },
            Pure = true,
        },
        GetPlayer = {
            type = "function",
            parameters = {},
            ["return"] = {
                "player",
                player = {
                    "Source.MapActors.Player",
                    "Player",
                },
            },
            Pure = true,
        },
    },
}

return _METADATA
