local _METADATA = {
    Scene = {
        attrs = {},
        GotoMap = {
            type = "function",
            parameters = {
                "mapPath",
                "blockTransition",
                "position",
                mapPath = "string",
                blockTransition = "bool",
                position = "sf.Vector2i",
            },
            default = {
                [1] = "",
                [2] = false,
            },
            ["return"] = {},
            ExecSplit = {
                "default",
                default = "nil",
            },
            Meta = {
                Transfer = {
                    {
                        "position",
                        "mapPath",
                    },
                },
            },
        },
        AddTimer = {
            type = "function",
            parameters = {
                "interval",
                "blocking",
                interval = "float",
                blocking = "bool",
            },
            default = {
                [2] = false,
            },
            ["return"] = {
                "return",
                ["return"] = { "Engine", "AsyncOperation" },
            },
            Latent = true,
            LatentStates = {
                "TimeUp",
                TimeUp = {
                    true,
                },
            },
        },
        GameClear = {
            type = "function",
            parameters = {},
            ["return"] = { "return", ["return"] = { "Engine", "AsyncOperation" } },
            Latent = true,
            LatentStates = { "Finished", Finished = { true } },
        },
        LockCamera = {
            type = "function",
            parameters = {},
            ["return"] = {},
            ExecSplit = {
                "default",
                default = "nil",
            },
        },
        UnlockCamera = {
            type = "function",
            parameters = {},
            ["return"] = {},
            ExecSplit = {
                "default",
                default = "nil",
            },
        },
        AttachCamera = {
            type = "function",
            parameters = {
                "actor",
                actor = {
                    "Engine",
                    "Actor",
                },
            },
            ["return"] = {},
            ExecSplit = {
                "default",
                default = "nil",
            },
        },
        MoveCamera = {
            type = "function",
            parameters = {
                "delta",
                delta = "sf.Vector2f",
            },
            ["return"] = {},
            ExecSplit = {
                "default",
                default = "nil",
            },
        },
        CreateActorFromBPPath = {
            type = "function",
            parameters = {
                "bpPath",
                "layerName",
                "position",
                "tag",
                "emitCreateEvent",
                bpPath = "string",
                layerName = "string",
                position = "sf.Vector2i",
                tag = "string",
                emitCreateEvent = "bool",
            },
            default = {
                [1] = "",
                [2] = "default",
                [4] = "",
                [5] = true,
            },
            ["return"] = {
                "actor",
                actor = {
                    "Engine",
                    "Actor",
                },
            },
            ExecSplit = {
                "default",
                default = "nil",
            },
            Meta = {
                BlueprintClassVars = {
                    "bpPath",
                },
            },
        },
        CreateActorFromBPPathWithDefaults = {
            type = "function",
            parameters = {
                "bpPath",
                "defaults",
                "layerName",
                "position",
                "tag",
                "emitCreateEvent",
                bpPath = "string",
                defaults = "any",
                layerName = "string",
                position = "sf.Vector2i",
                tag = "string",
                emitCreateEvent = "bool",
            },
            default = {
                [1] = "",
                [2] = {},
                [3] = "default",
                [5] = "",
                [6] = true,
            },
            ["return"] = {
                "actor",
                actor = {
                    "Engine",
                    "Actor",
                },
            },
            ExecSplit = {
                "default",
                default = "nil",
            },
            Meta = {
                BlueprintClassVars = {
                    "bpPath",
                },
            },
        },
        DestroyTerrain = {
            type = "function",
            parameters = {
                "layerName",
                "position",
                "tileID",
                layerName = "string",
                position = "sf.Vector2i",
                tileID = "any",
            },
            ["return"] = {},
            ExecSplit = {
                "default",
                default = "nil",
            },
        },
        DestroyTerrainList = {
            type = "function",
            parameters = {
                "layerName",
                "positions",
                "tileID",
                layerName = "string",
                positions = "sf.Vector2i[]",
                tileID = "any",
            },
            default = {
                [2] = {},
            },
            ["return"] = {},
            ExecSplit = {
                "default",
                default = "nil",
            },
        },
        GetTerrainTile = {
            type = "function",
            parameters = {
                "layerName",
                "position",
                layerName = "string",
                position = "sf.Vector2i",
            },
            ["return"] = {
                "tileID",
                tileID = "any",
            },
            Pure = true,
        },
        GetTerrainTilePositions = {
            type = "function",
            parameters = {
                "layerName",
                "tileID",
                layerName = "string",
                tileID = "any",
            },
            ["return"] = {
                "positions",
                positions = "sf.Vector2i[]",
            },
            Pure = true,
        },
        RecordAddedActor = {
            type = "function",
            parameters = {
                "actor",
                actor = {
                    "Engine",
                    "Actor",
                },
            },
            ["return"] = {},
            ExecSplit = {
                "default",
                default = "nil",
            },
        },
        SelfRecordAdded = {
            type = "function",
            parameters = {},
            ["return"] = {},
            ExecSplit = {
                "default",
                default = "nil",
            },
        },
        RecordActorPosition = {
            type = "function",
            parameters = {
                "actor",
                actor = {
                    "Engine",
                    "Actor",
                },
            },
            ["return"] = {},
            ExecSplit = {
                "default",
                default = "nil",
            },
        },
        SelfRecordActorPosition = {
            type = "function",
            parameters = {},
            ["return"] = {},
            ExecSplit = {
                "default",
                default = "nil",
            },
        },
        RecordDestroyedActor = {
            type = "function",
            parameters = {
                "actor",
                actor = {
                    "Engine",
                    "Actor",
                },
            },
            ["return"] = {},
            ExecSplit = {
                "default",
                default = "nil",
            },
        },
        SelfRecordDestroyed = {
            type = "function",
            parameters = {},
            ["return"] = {},
            ExecSplit = {
                "default",
                default = "nil",
            },
        },
        RecordAndDestroyActor = {
            type = "function",
            parameters = {
                "actor",
                actor = {
                    "Engine",
                    "Actor",
                },
            },
            ["return"] = {},
            ExecSplit = {
                "default",
                default = "nil",
            },
        },
        SelfRecordAndDestroy = {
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
