local GlobalCore = require("GlobalCore")
local Blueprint = require("Global.Blueprint")
local Data = require("Global.Data")
local GameplayConstants = require("Source.Configs.GameplayConstants")
local GeneralDataKey = require("Enums.GeneralDataKey")

local GameplayAbility = GlobalCore.GameplayAbility
local GameplayAbilityResult = GlobalCore.GameplayAbilityResult

---@class Source.Gameplay.GeneralDataGraphAbility: GlobalCore.GameplayAbility
local GeneralDataGraphAbility = {
    _RESULT_CODE = {
        NO_GRAPH = "NoGraph",
        EXECUTABLE_GRAPH = "ExecutableGraph",
        GRAPH_EXECUTED = "GraphExecuted",
    },
}

GeneralDataGraphAbility.generalType = ""
GeneralDataGraphAbility.memberID = ""
GeneralDataGraphAbility.graphEvent = ""

function GeneralDataGraphAbility:init(generalType, memberID, graphEvent, triggerTags)
    GameplayAbility.init(self, {})
    self.id = "GeneralData." .. generalType .. "." .. memberID .. "." .. graphEvent
    self.triggerTags = triggerTags or {}
    self.generalType = generalType
    self.memberID = memberID
    self.graphEvent = graphEvent
end

---@param self Source.Gameplay.GeneralDataGraphAbility
---@return function | nil
local function resolveEvent(self)
    local generalData = Data.GetGeneralData(self.generalType)
    local member = assert(generalData.members[self.memberID], "General Data member not found: " .. self.memberID)
    local graphData = member._graph
    if graphData == nil then
        return nil
    end
    return Blueprint.Functions(graphData, self.generalType, self.memberID)[self.graphEvent]
end

function GeneralDataGraphAbility:calculate(_abilitySystem, _eventData)
    if resolveEvent(self) == nil then
        return assert(GameplayAbilityResult.Success(GeneralDataGraphAbility._RESULT_CODE.NO_GRAPH))
    end
    return assert(GameplayAbilityResult.Success(GeneralDataGraphAbility._RESULT_CODE.EXECUTABLE_GRAPH))
end

function GeneralDataGraphAbility:activate(abilitySystem, eventData)
    local event = resolveEvent(self)
    if event == nil then
        return assert(GameplayAbilityResult.Success(GeneralDataGraphAbility._RESULT_CODE.NO_GRAPH))
    end
    eventData.payload.generalType = self.generalType
    eventData.payload.memberID = self.memberID
    eventData.payload.graphEvent = self.graphEvent
    if self.generalType == GeneralDataKey.State then
        for _, activeEffect in ipairs(abilitySystem:getActiveGameplayEffects()) do
            local effectSpec = assert(activeEffect.spec)
            local effect = assert(effectSpec.effect)
            if effect.id == GameplayConstants.STATE_PREFIX .. self.memberID then
                eventData.payload.activeEffect = activeEffect
                break
            end
        end
    end
    Blueprint.Member(event, self.graphEvent, eventData)
    return assert(GameplayAbilityResult.Success(GeneralDataGraphAbility._RESULT_CODE.GRAPH_EXECUTED))
end

return class(GeneralDataGraphAbility, GameplayAbility)
