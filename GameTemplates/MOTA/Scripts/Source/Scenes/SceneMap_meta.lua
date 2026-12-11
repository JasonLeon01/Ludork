local _METADATA = {
    Scene = {
        moduleReturn = true,
        attrs = {},
        bases = {
            { "Source.Gameplay.GameplayScene", "GameplayScene" },
        },
        openPlayerName = {
            type = "function",
            parameters = {
                "self",
                self = { "Source.Scenes.SceneMap", "Scene" },
            },
            default = {
                [1] = "self",
            },
            ["return"] = { "return", ["return"] = { "Engine", "AsyncOperation" } },
            Latent = true,
            LatentStates = { "Closed", Closed = { true } },
        },
        showMessage = {
            type = "function",
            parameters = {
                "self",
                "name",
                "message",
                "refActor",
                "localeArgs",
                self = { "Source.Scenes.SceneMap", "Scene" },
                name = "string",
                message = "string",
                refActor = { "Engine", "Actor" },
                localeArgs = "Dict[string, any]",
            },
            default = {
                [1] = "self",
                [5] = {},
            },
            ["return"] = {
                "return",
                ["return"] = { "Engine", "AsyncOperation" },
            },
            Latent = true,
            LatentStates = {
                "FinishedDialogue",
                FinishedDialogue = { true },
            },
        },
        showSelection = {
            type = "function",
            parameters = {
                "self",
                "name",
                "options",
                "refActor",
                "allowCancel",
                "localeArgs",
                self = { "Source.Scenes.SceneMap", "Scene" },
                name = "string",
                options = "string[]",
                refActor = { "Engine", "Actor" },
                allowCancel = "bool",
                localeArgs = "Dict[string, any]",
            },
            default = {
                [1] = "self",
                [5] = true,
                [6] = {},
            },
            ["return"] = {
                "return",
                ["return"] = { "Engine", "AsyncOperation" },
            },
            Latent = true,
            LatentStates = {
                "Selected0",
                "Selected1",
                "Selected2",
                "Selected3",
                "Cancelled",
                Selected0 = { 0 },
                Selected1 = { 1 },
                Selected2 = { 2 },
                Selected3 = { 3 },
                Cancelled = { -1 },
            },
        },
        showEnemyBook = {
            type = "function",
            parameters = {
                "self",
                self = { "Source.Scenes.SceneMap", "Scene" },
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
        showFloorTeleporter = {
            type = "function",
            parameters = {
                "self",
                self = { "Source.Scenes.SceneMap", "Scene" },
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
        showShopRecords = {
            type = "function",
            parameters = {
                "self",
                self = { "Source.Scenes.SceneMap", "Scene" },
            },
            default = { [1] = "self" },
            ["return"] = {},
            ExecSplit = { "default", default = "nil" },
        },
        openMenu = {
            type = "function",
            parameters = {
                "self",
                self = { "Source.Scenes.SceneMap", "Scene" },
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
