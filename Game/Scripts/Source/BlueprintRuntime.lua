local GlobalData = require("Global.Data")
local SourceSystem = require("Source.System")
local ChildActorComponent = require("Source.Components.ChildActorComponent")
local types = require("Source.Configs.BlueprintTypes")

---@diagnostic disable-next-line: cast-type-mismatch, imported declarations describe instance fields rather than the validated class object
---@cast ChildActorComponent Class.ClassType<Engine.Component>

local BlueprintRuntime = {}

function BlueprintRuntime.Initialize()
    GlobalData.InitializeRuntime({
        configResolver = SourceSystem.GetConfigValue,
        conditionalActorBase = types.conditionalActorBase,
        childActorComponentBase = ChildActorComponent,
    })
end

return BlueprintRuntime
