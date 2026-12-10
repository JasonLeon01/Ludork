local _METADATA = {
    Mota = {
        attrs = {},
        OpenMonsterBook = {
            type = "function",
            parameters = {},
            ["return"] = {},
            ExecSplit = {
                "default",
                default = "nil",
            },
        },
        OpenFloorTeleporter = {
            type = "function",
            parameters = {},
            ["return"] = {},
            ExecSplit = {
                "default",
                default = "nil",
            },
        },
        GetCurrentRegion = {
            type = "function",
            parameters = {},
            ["return"] = {
                "region",
                region = "string",
            },
            Pure = true,
        },
        SetCurrentRegion = {
            type = "function",
            parameters = {
                "region",
                region = "string",
            },
            ["return"] = {},
            ExecSplit = {
                "default",
                default = "nil",
            },
        },
        CenterSymmetricTeleport = {
            type = "function",
            parameters = {},
            ["return"] = {
                "return",
                ["return"] = "int",
            },
            ExecSplit = {
                "Success",
                "Failed",
                Success = {
                    0,
                },
                Failed = {
                    1,
                },
            },
        },
        GoUpstairsSamePos = {
            type = "function",
            parameters = {},
            ["return"] = {
                "return",
                ["return"] = "int",
            },
            ExecSplit = {
                "Success",
                "Failed",
                Success = {
                    0,
                },
                Failed = {
                    1,
                },
            },
        },
        GoDownstairsSamePos = {
            type = "function",
            parameters = {},
            ["return"] = {
                "return",
                ["return"] = "int",
            },
            ExecSplit = {
                "Success",
                "Failed",
                Success = {
                    0,
                },
                Failed = {
                    1,
                },
            },
        },
        RecordTelepoint = {
            type = "function",
            parameters = {
                "mapPath",
                "x",
                "y",
                "tag",
                mapPath = "string",
                x = "int",
                y = "int",
                tag = "string",
            },
            default = {
                [1] = "",
                [2] = 0,
                [3] = 0,
                [4] = "",
            },
            ["return"] = {},
            ExecSplit = {
                "default",
                default = "nil",
            },
        },
        OpenPlayerName = {
            type = "function",
            parameters = {},
            ["return"] = { "return", ["return"] = { "Engine", "AsyncOperation" } },
            Latent = true,
            LatentStates = { "Closed", Closed = { true } },
        },
        OpenShop = {
            type = "function",
            parameters = {
                "items",
                "canSell",
                "actor",
                items = "string[]",
                canSell = "bool",
                actor = { "Engine", "Actor" },
            },
            default = {
                [1] = {},
                [2] = true,
            },
            ["return"] = {
                "return",
                ["return"] = { "Engine", "AsyncOperation" },
            },
            Latent = true,
            LatentStates = {
                "Closed",
                Closed = {
                    true,
                },
            },
        },
        OpenAttrShop = {
            type = "function",
            parameters = {
                "actor",
                "shopName",
                "shopDescription",
                "abilities",
                "price",
                "priceIncrement",
                "moneyName",
                actor = {
                    "Engine",
                    "Actor",
                },
                shopName = "string",
                shopDescription = "string",
                abilities = "any",
                price = "any",
                priceIncrement = "int",
                moneyName = "string",
            },
            default = {
                [2] = "",
                [3] = "",
                [4] = {},
                [5] = 0,
                [6] = 1,
                [7] = "GOLD",
            },
            ["return"] = {
                "return",
                ["return"] = { "Engine", "AsyncOperation" },
            },
            Latent = true,
            LatentStates = {
                "Closed",
                Closed = {
                    true,
                },
            },
        },
        OpenAttrShopByTag = {
            type = "function",
            parameters = {
                "actorTag",
                "shopName",
                "shopDescription",
                "abilities",
                "price",
                "priceIncrement",
                "moneyName",
                actorTag = "string",
                shopName = "string",
                shopDescription = "string",
                abilities = "any",
                price = "any",
                priceIncrement = "int",
                moneyName = "string",
            },
            default = {
                [1] = "",
                [2] = "",
                [3] = "",
                [4] = {},
                [5] = 0,
                [6] = 1,
                [7] = "GOLD",
            },
            ["return"] = {
                "return",
                ["return"] = { "Engine", "AsyncOperation" },
            },
            Latent = true,
            LatentStates = {
                "Closed",
                Closed = {
                    true,
                },
            },
        },
        ShowTutorial = {
            type = "function",
            parameters = { "key", key = "string" },
            ["return"] = { "return", ["return"] = { "Engine", "AsyncOperation" } },
            Latent = true,
            LatentStates = { "Finished", Finished = { true } },
        },
        GameOver = {
            type = "function",
            parameters = {},
            ["return"] = {},
            ExecSplit = {
                "default",
                default = "nil",
            },
        },
    },
}

return _METADATA
