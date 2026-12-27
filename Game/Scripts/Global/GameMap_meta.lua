local _METADATA = {
    GameMap = {
        moduleReturn = true,
        attrs = {
            "DefaultCoverAlpha",
            "MapViewRect",
            "HideDisconnectedRegions",
        },
        bases = {
            { "GlobalCore", "GameMapBase" },
        },
        DefaultCoverAlpha = {
            type = "int",
        },
        HideDisconnectedRegions = {
            type = "bool",
            default = false,
        },
        MapViewRect = {
            type = "sf.IntRect",
        },
        screenToWorldPosition = {
            type = "function",
            parameters = { "self", "position", self = { "Global.GameMap", "GameMap" }, position = "sf.Vector2i" },
            default = { [1] = "self" },
            ["return"] = { "point", point = "sf.Vector2f" },
            Pure = true,
        },
        pickInstanceAtScreenPosition = {
            type = "function",
            parameters = { "self", "position", self = { "Global.GameMap", "GameMap" }, position = "sf.Vector2i" },
            default = { [1] = "self" },
            ["return"] = { "hit", hit = { "Engine", "InstancedSpriteHit" } },
            Pure = true,
        },
        getPlayer = {
            type = "function",
            parameters = {
                "self",
                self = { "Global.GameMap", "GameMap" },
            },
            default = {
                [1] = "self",
            },
            ["return"] = {
                "player",
                player = {
                    "Engine",
                    "Actor",
                },
            },
            Pure = true,
        },
        setPlayer = {
            type = "function",
            parameters = {
                "self",
                "player",
                self = { "Global.GameMap", "GameMap" },
                player = {
                    "Engine",
                    "Actor",
                },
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
        getAllActors = {
            type = "function",
            parameters = {
                "self",
                self = { "Global.GameMap", "GameMap" },
            },
            default = {
                [1] = "self",
            },
            ["return"] = {
                "actors",
                actors = {
                    "Engine",
                    "Actor[]",
                },
            },
            Pure = true,
        },
        getActorsByPosition = {
            type = "function",
            parameters = {
                "self",
                "position",
                self = { "Global.GameMap", "GameMap" },
                position = "sf.Vector2i",
            },
            default = {
                [1] = "self",
            },
            ["return"] = {
                "actors",
                actors = {
                    "Engine",
                    "Actor[]",
                },
            },
            Pure = true,
        },
        getActorByLayerAndPosition = {
            type = "function",
            parameters = {
                "self",
                "layer",
                "position",
                self = { "Global.GameMap", "GameMap" },
                layer = "string",
                position = "sf.Vector2i",
            },
            default = {
                [1] = "self",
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
        getActorsByRange = {
            type = "function",
            parameters = {
                "self",
                "position",
                "radius",
                self = { "Global.GameMap", "GameMap" },
                position = "sf.Vector2i",
                radius = "int",
            },
            default = {
                [1] = "self",
            },
            ["return"] = {
                "actors",
                actors = {
                    "Engine",
                    "Actor[]",
                },
            },
            Pure = true,
        },
        getActorByTag = {
            type = "function",
            parameters = {
                "self",
                "tag",
                self = { "Global.GameMap", "GameMap" },
                tag = "string",
            },
            default = {
                [1] = "self",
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
        isPassable = {
            type = "function",
            parameters = {
                "self",
                "actor",
                "targetPosition",
                self = { "Global.GameMap", "GameMap" },
                actor = {
                    "Engine",
                    "Actor",
                },
                targetPosition = "sf.Vector2i",
            },
            default = {
                [1] = "self",
            },
            ["return"] = {
                "passable",
                passable = "bool",
            },
            Pure = true,
        },
        spawnActor = {
            type = "function",
            parameters = {
                "self",
                "actor",
                "layer",
                "emitCreateEvent",
                self = { "Global.GameMap", "GameMap" },
                actor = {
                    "Engine",
                    "Actor",
                },
                layer = "string",
                emitCreateEvent = "bool",
            },
            default = {
                [1] = "self",
                [4] = true,
            },
            ["return"] = {},
            ExecSplit = {
                "default",
                default = "nil",
            },
        },
        createActor = {
            type = "function",
            parameters = {
                "self",
                "actorClass",
                "layer",
                "kwargs",
                "emitCreateEvent",
                self = { "Global.GameMap", "GameMap" },
                actorClass = {
                    "Engine",
                    "Actor",
                },
                layer = "string",
                kwargs = "any",
                emitCreateEvent = "bool",
            },
            default = {
                [1] = "self",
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
        },
        destroyActor = {
            type = "function",
            parameters = {
                "self",
                "actor",
                self = { "Global.GameMap", "GameMap" },
                actor = {
                    "Engine",
                    "Actor",
                },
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
        getCamera = {
            type = "function",
            parameters = {
                "self",
                self = { "Global.GameMap", "GameMap" },
            },
            default = {
                [1] = "self",
            },
            ["return"] = {
                "camera",
                camera = { "GlobalCore", "Camera" },
            },
            Pure = true,
        },
        setCamera = {
            type = "function",
            parameters = {
                "self",
                "camera",
                self = { "Global.GameMap", "GameMap" },
                camera = { "GlobalCore", "Camera" },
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
        getTilemap = {
            type = "function",
            parameters = {
                "self",
                self = { "Global.GameMap", "GameMap" },
            },
            default = {
                [1] = "self",
            },
            ["return"] = {
                "tilemap",
                tilemap = { "Engine", "Tilemap" },
            },
            Pure = true,
        },
        isLayerVisible = {
            type = "function",
            parameters = { "self", "layerName", self = { "Global.GameMap", "GameMap" }, layerName = "string" },
            default = { [1] = "self" },
            ["return"] = { "visible", visible = "bool" },
            Pure = true,
        },
        setLayerVisible = {
            type = "function",
            parameters = {
                "self",
                "layerName",
                "visible",
                self = { "Global.GameMap", "GameMap" },
                layerName = "string",
                visible = "bool",
            },
            default = { [1] = "self", [3] = true },
            ["return"] = {},
            ExecSplit = { "default", default = "nil" },
        },
        getTerrainTile = {
            type = "function",
            parameters = {
                "self",
                "layerName",
                "position",
                self = { "Global.GameMap", "GameMap" },
                layerName = "string",
                position = "sf.Vector2i",
            },
            default = {
                [1] = "self",
            },
            ["return"] = {
                "tileID",
                tileID = "any",
            },
            Pure = true,
        },
        getTerrainTilePositions = {
            type = "function",
            parameters = {
                "self",
                "layerName",
                "tileID",
                self = { "Global.GameMap", "GameMap" },
                layerName = "string",
                tileID = "any",
            },
            default = {
                [1] = "self",
            },
            ["return"] = {
                "positions",
                positions = "sf.Vector2i[]",
            },
            Pure = true,
        },
        setTerrainTile = {
            type = "function",
            parameters = {
                "self",
                "layerName",
                "position",
                "tileID",
                self = { "Global.GameMap", "GameMap" },
                layerName = "string",
                position = "sf.Vector2i",
                tileID = "any",
            },
            default = {
                [1] = "self",
            },
            ["return"] = {
                "success",
                success = "bool",
            },
            ExecSplit = {
                "default",
                default = "nil",
            },
        },
        setTerrainTiles = {
            type = "function",
            parameters = {
                "self",
                "layerName",
                "positions",
                "tileID",
                self = { "Global.GameMap", "GameMap" },
                layerName = "string",
                positions = "sf.Vector2i[]",
                tileID = "any",
            },
            default = {
                [1] = "self",
            },
            ["return"] = {
                "positions",
                positions = "sf.Vector2i[]",
            },
            ExecSplit = {
                "default",
                default = "nil",
            },
        },
        getAmbientLight = {
            type = "function",
            parameters = {
                "self",
                self = { "Global.GameMap", "GameMap" },
            },
            default = {
                [1] = "self",
            },
            ["return"] = {
                "ambientLight",
                ambientLight = "sf.Color",
            },
            Pure = true,
        },
        setAmbientLight = {
            type = "function",
            parameters = {
                "self",
                "ambientLight",
                self = { "Global.GameMap", "GameMap" },
                ambientLight = "sf.Color",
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
        getSize = {
            type = "function",
            parameters = {
                "self",
                self = { "Global.GameMap", "GameMap" },
            },
            default = {
                [1] = "self",
            },
            ["return"] = {
                "size",
                size = "sf.Vector2u",
            },
            Pure = true,
        },
        getTopMaterial = {
            type = "function",
            parameters = {
                "self",
                "pos",
                self = { "Global.GameMap", "GameMap" },
                pos = "sf.Vector2i",
            },
            default = {
                [1] = "self",
            },
            ["return"] = {
                "topMaterial",
                topMaterial = {
                    "Engine",
                    "Material",
                },
            },
            Pure = true,
        },
        findPath = {
            type = "function",
            parameters = {
                "self",
                "start",
                "goal",
                "actor",
                "excludedAnchors",
                self = { "Global.GameMap", "GameMap" },
                start = "sf.Vector2i",
                goal = "sf.Vector2i",
                actor = {
                    "Engine",
                    "Actor",
                },
                excludedAnchors = "sf.Vector2i[]",
            },
            default = {
                [1] = "self",
                [5] = {},
            },
            ["return"] = {
                "path",
                path = "sf.Vector2i[]",
            },
            Pure = true,
        },
        isPathfindingPassable = {
            type = "function",
            parameters = {
                "self",
                "actor",
                "targetPosition",
                self = { "Global.GameMap", "GameMap" },
                actor = {
                    "Engine",
                    "Actor",
                },
                targetPosition = "sf.Vector2i",
            },
            default = {
                [1] = "self",
            },
            ["return"] = {
                "passable",
                passable = "bool",
            },
            Pure = true,
        },
        hasPathBlockingOverlapActor = {
            type = "function",
            parameters = {
                "self",
                "actor",
                "targetPosition",
                self = { "Global.GameMap", "GameMap" },
                actor = {
                    "Engine",
                    "Actor",
                },
                targetPosition = "sf.Vector2i",
            },
            default = {
                [1] = "self",
            },
            ["return"] = {
                "hasActor",
                hasActor = "bool",
            },
            Pure = true,
        },
        getScene = {
            type = "function",
            parameters = {
                "self",
                self = { "Global.GameMap", "GameMap" },
            },
            default = {
                [1] = "self",
            },
            ["return"] = {
                "scene",
                scene = { "GlobalCore", "SceneBase" },
            },
            Pure = true,
        },
        addCommonTip = {
            type = "function",
            parameters = {
                "self",
                "text",
                self = { "Global.GameMap", "GameMap" },
                text = "string",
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
        addDamageText = {
            type = "function",
            parameters = {
                "self",
                "text",
                "position",
                "sourceActor",
                self = { "Global.GameMap", "GameMap" },
                text = "string",
                position = "sf.Vector2f",
                sourceActor = { "Engine", "Actor" },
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
