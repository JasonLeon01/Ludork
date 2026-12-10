local _METADATA = {
    MotaActor = {
        moduleReturn = true,
        attrs = {},
        bases = { { "Global.BaseActor", "BaseActor" } },
        getMapPosition = {
            type = "function",
            parameters = { "self", self = { "Source.MapActors.MotaActor", "MotaActor" } },
            default = { [1] = "self" },
            ["return"] = { "pos", pos = "sf.Vector2f" },
            Pure = true
        },
        MapMove = {
            type = "function",
            parameters = {
                "self",
                "offset",
                self = { "Source.MapActors.MotaActor", "MotaActor" },
                offset = "sf.Vector2i"
            },
            default = { [1] = "self" },
            ["return"] = { "return", ["return"] = "bool" },
            ExecSplit = { "success", "fail", success = true, fail = false }
        },
        getStepOriginCell = {
            type = "function",
            parameters = { "self", self = { "Source.MapActors.MotaActor", "MotaActor" } },
            default = { [1] = "self" },
            ["return"] = { "cell", cell = "sf.Vector2i" },
            Pure = true
        },
        isInRoute = {
            type = "function",
            parameters = { "self", self = { "Source.MapActors.MotaActor", "MotaActor" } },
            default = { [1] = "self" },
            ["return"] = { "isInRoute", isInRoute = "bool" },
            Pure = true
        },
        setRoute = {
            type = "function",
            parameters = {
                "self",
                "route",
                self = { "Source.MapActors.MotaActor", "MotaActor" },
                route = "sf.Vector2i[]"
            },
            default = { [1] = "self", [2] = {} },
            ["return"] = { "return", ["return"] = { "Engine", "AsyncOperation" } },
            Meta = { MoveRouteVars = { "route" } },
            ExecSplit = { "default", default = "nil" }
        },
        getRoute = {
            type = "function",
            parameters = { "self", self = { "Source.MapActors.MotaActor", "MotaActor" } },
            default = { [1] = "self" },
            ["return"] = { "route", route = "sf.Vector2i[]" },
            Pure = true
        }
    }
}

return _METADATA
