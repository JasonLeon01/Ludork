local _METADATA = {
    GameMap = {
        attrs = {},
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
        GetPlayerFrontPosition = {
            type = "function",
            parameters = {},
            ["return"] = {
                "position",
                position = "sf.Vector2i",
            },
            Pure = true,
        },
    },
}

return _METADATA
