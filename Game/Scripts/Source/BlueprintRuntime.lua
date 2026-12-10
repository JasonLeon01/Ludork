local GlobalData = require("Global.Data")
local SourceSystem = require("Source.System")
local types = require("Source.Configs.BlueprintTypes")

local BlueprintRuntime = {}

function BlueprintRuntime.Initialize()
    GlobalData.InitializeRuntime({
        configResolver = SourceSystem.GetConfigValue,
        nodeModuleCandidates = function (prefix)
            return { "Source." .. prefix, "Global." .. prefix }
        end,
        conditionalActorBase = types.conditionalActorBase,
        childActorComponentBase = types.childActorComponentBase
    })
end

return BlueprintRuntime
