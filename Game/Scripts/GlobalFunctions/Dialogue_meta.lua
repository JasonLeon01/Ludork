local _METADATA = {
    Dialogue = {
        attrs = {},
        ShowMessageByTag = {
            type = "function",
            parameters = {
                "name",
                "message",
                "refActorTag",
                name = "string",
                message = "string",
                refActorTag = "string",
            },
            default = {
                [3] = "",
            },
            ["return"] = {
                "return",
                ["return"] = { "Engine", "AsyncOperation" },
            },
            Latent = true,
            LatentStates = {
                "FinishedDialogue",
                FinishedDialogue = {
                    true,
                },
            },
        },
        ShowMessage = {
            type = "function",
            parameters = {
                "name",
                "message",
                "actor",
                name = "string",
                message = "string",
                actor = {
                    "Engine",
                    "Actor",
                },
            },
            ["return"] = {
                "return",
                ["return"] = { "Engine", "AsyncOperation" },
            },
            Latent = true,
            LatentStates = {
                "FinishedDialogue",
                FinishedDialogue = {
                    true,
                },
            },
        },
        ShowVoiceMessageByTag = {
            type = "function",
            parameters = {
                "name",
                "message",
                "voiceFileName",
                "refActorTag",
                name = "string",
                message = "string",
                voiceFileName = "string",
                refActorTag = "string",
            },
            default = {
                [4] = "",
            },
            ["return"] = {
                "return",
                ["return"] = { "Engine", "AsyncOperation" },
            },
            Latent = true,
            LatentStates = {
                "FinishedDialogue",
                FinishedDialogue = {
                    true,
                },
            },
            Meta = {
                PathVars = {
                    {
                        "voiceFileName",
                        "/Game/Assets/Voices",
                    },
                },
            },
        },
        ShowVoiceMessage = {
            type = "function",
            parameters = {
                "name",
                "message",
                "voiceFileName",
                "refActor",
                "minDistance",
                name = "string",
                message = "string",
                voiceFileName = "string",
                refActor = {
                    "Engine",
                    "Actor",
                },
                minDistance = "float",
            },
            default = {
                [5] = 64.0,
            },
            ["return"] = {
                "return",
                ["return"] = { "Engine", "AsyncOperation" },
            },
            Latent = true,
            LatentStates = {
                "FinishedDialogue",
                FinishedDialogue = {
                    true,
                },
            },
            Meta = {
                PathVars = {
                    {
                        "voiceFileName",
                        "/Game/Assets/Voices",
                    },
                },
            },
        },
        ShowSelection = {
            type = "function",
            parameters = {
                "name",
                "options",
                "refActorTag",
                "allowCancel",
                name = "string",
                options = "string[]",
                refActorTag = "string",
                allowCancel = "bool",
            },
            default = {
                [1] = "",
                [2] = {},
                [3] = "",
                [4] = true,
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
                Selected0 = {
                    0,
                },
                Selected1 = {
                    1,
                },
                Selected2 = {
                    2,
                },
                Selected3 = {
                    3,
                },
                Cancelled = {
                    -1,
                },
            },
        },
        ShowRefSelection = {
            type = "function",
            parameters = {
                "name",
                "options",
                "refActor",
                "allowCancel",
                name = "string",
                options = "string[]",
                refActor = {
                    "Engine",
                    "Actor",
                },
                allowCancel = "bool",
            },
            default = {
                [1] = "",
                [2] = {},
                [4] = true,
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
                Selected0 = {
                    0,
                },
                Selected1 = {
                    1,
                },
                Selected2 = {
                    2,
                },
                Selected3 = {
                    3,
                },
                Cancelled = {
                    -1,
                },
            },
        },
    },
}

return _METADATA
