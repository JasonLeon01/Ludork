local _METADATA = {
    BaseActor = {
        moduleReturn = true,
        attrs = {},
        bases = { { "Engine", "Actor" } },
        moveTo = {
            type = "function",
            parameters = {
                "self",
                "destination",
                self = { "Global.BaseActor", "BaseActor" },
                destination = "sf.Vector2f"
            },
            default = { [1] = "self" },
            ["return"] = { "return", ["return"] = "bool" },
            ExecSplit = { "success", "fail", success = true, fail = false }
        },
        getVelocity = {
            type = "function",
            parameters = { "self", self = { "Global.BaseActor", "BaseActor" } },
            default = { [1] = "self" },
            ["return"] = { "velocity", velocity = "sf.Vector2f" },
            Pure = true
        },
        isMoving = {
            type = "function",
            parameters = { "self", self = { "Global.BaseActor", "BaseActor" } },
            default = { [1] = "self" },
            ["return"] = { "isMoving", isMoving = "bool" },
            Pure = true
        },
        getMoveEnabled = {
            type = "function",
            parameters = { "self", self = { "Global.BaseActor", "BaseActor" } },
            default = { [1] = "self" },
            ["return"] = { "moveEnabled", moveEnabled = "bool" },
            Pure = true
        },
        setMoveEnabled = {
            type = "function",
            parameters = { "self", "enabled", self = { "Global.BaseActor", "BaseActor" }, enabled = "bool" },
            default = { [1] = "self" },
            ["return"] = {},
            ExecSplit = { "default", default = "nil" }
        },
        stop = {
            type = "function",
            parameters = { "self", self = { "Global.BaseActor", "BaseActor" } },
            default = { [1] = "self" },
            ["return"] = {},
            ExecSplit = { "default", default = "nil" }
        }
    }
}

return _METADATA
