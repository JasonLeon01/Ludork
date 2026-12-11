local Engine = require("Engine")
local GlobalCore = require("GlobalCore")
local AbilitySystemChangeKind = require("Enums.AbilitySystemChangeKind")
local GeneralDataGraphAbility = require("Source.Gameplay.GeneralDataGraphAbility")
local SpecialAbilities = require("Source.Gameplay.SpecialAbilities")
local Data = require("Source.Data")
local MotaEventKey = require("Enums.MotaEventKey")
local GameplayConstants = require("Source.Configs.GameplayConstants")
local GeneralDataKey = require("Enums.GeneralDataKey")
local State = require("Enums.GeneralData.State")

local GameplayEffect = GlobalCore.GameplayEffect
local GameplayEffectSpec = GlobalCore.GameplayEffectSpec
local Effects = {}

---@param target   Source.Battler.Battler
---@param stateID? string
local function publishStateChanged(target, stateID)
    local Player = require("Source.MapActors.Player")
    if Class.isInstance(target, Player) then
        ---@cast target Source.MapActors.Player.Player
        if target:getLoading() then
            return
        end
    end
    Engine.publish(MotaEventKey.AbilitySystemChanged, {
        owner = target,
        kind = AbilitySystemChangeKind.State,
        name = stateID
    })
end

function Effects.CreateInstantModifierSpec(effectID, attribute, operation, magnitude, eventData)
    local effect = GameplayEffect.new({
        id = effectID,
        durationPolicy = GameplayEffect.DURATION_INSTANT,
        stackingPolicy = GameplayEffect.STACKING_NONE,
        modifiers = {
            {
                attribute = attribute,
                operation = operation,
                magnitude = magnitude
            }
        }
    })
    return GameplayEffectSpec.new(effect, eventData)
end

function Effects.ApplyInstantModifier(target, effectID, attribute, operation, magnitude, eventData)
    return target
        :getAbilitySystemComponent()
        :applyGameplayEffectSpec(Effects.CreateInstantModifierSpec(effectID, attribute, operation, magnitude, eventData))
end

function Effects.CreateEquipmentEffect(equipID, slot, attrPlus)
    local modifiers = {}
    for attribute, magnitude in pairs(attrPlus) do
        modifiers[#modifiers + 1] = {
            attribute = attribute,
            operation = GlobalCore.GameplayModifier.OPERATION_ADD,
            magnitude = magnitude
        }
    end
    table.sort(modifiers, function (left, right)
        return left.attribute < right.attribute
    end)
    return GameplayEffect.new({
        id = GameplayConstants.EQUIPMENT_PREFIX .. slot .. "." .. equipID,
        durationPolicy = GameplayEffect.DURATION_INFINITE,
        stackingPolicy = GameplayEffect.STACKING_NONE,
        modifiers = modifiers,
        grantedTags = { GameplayConstants.EQUIPMENT_SLOT_TAG_PREFIX .. slot },
        data = { equipID = equipID, slot = slot }
    })
end

function Effects.CreateStateEffect(stateID)
    local stateData = Data.GetGeneralStateData(stateID)
    local modifiers = {}
    local grantedAbilities = {
        GeneralDataGraphAbility.new(GeneralDataKey.State, stateID, "onWalk", { GameplayConstants.MOVEMENT_STEP_EVENT }),
        GeneralDataGraphAbility.new(
            GeneralDataKey.State, stateID, "onHookTriggered",
            { GameplayConstants.STATE_TRIGGER_EVENT_PREFIX .. stateID }
        )
    }
    if stateID == State.Weak then
        modifiers = {
            { attribute = "ATK", operation = GlobalCore.GameplayModifier.OPERATION_ADD, magnitude = -1, minimum = 0 },
            { attribute = "DEF", operation = GlobalCore.GameplayModifier.OPERATION_ADD, magnitude = -1, minimum = 0 }
        }
    elseif stateID == State.Poisoned then
        grantedAbilities[#grantedAbilities + 1] = SpecialAbilities.CreatePoisonedAbility()
    end
    return GameplayEffect.new({
        id = GameplayConstants.STATE_PREFIX .. stateID,
        durationPolicy = GameplayEffect.DURATION_INFINITE,
        stackingPolicy = bool(stateData.stackable) and GameplayEffect.STACKING_AGGREGATE or GameplayEffect.STACKING_NONE,
        modifiers = modifiers,
        grantedTags = { GameplayConstants.STATE_PREFIX .. stateID },
        grantedAbilities = grantedAbilities,
        data = { stateID = stateID }
    })
end

function Effects.ApplyState(target, stateID, stacks, eventData)
    local handle = target
        :getAbilitySystemComponent()
        :applyGameplayEffectSpec(Effects.CreateStateSpec(stateID, stacks, eventData))
    publishStateChanged(target, stateID)
    return handle
end

function Effects.CreateStateSpec(stateID, stacks, eventData)
    stacks = stacks or 1
    assert(math.type(stacks) == "integer" and stacks > 0, "State stacks must be positive")
    local effect = Effects.CreateStateEffect(stateID)
    return GameplayEffectSpec.new(effect, eventData, stacks, GameplayConstants.STATE_PREFIX .. stateID)
end

function Effects.RemoveState(target, stateID)
    local abilitySystem = target:getAbilitySystemComponent()
    local handle = Effects.FindActiveEffectHandle(abilitySystem, GameplayConstants.STATE_PREFIX .. stateID)
    if handle == nil then
        return false
    end
    local removed = abilitySystem:removeActiveGameplayEffect(handle)
    if removed then
        publishStateChanged(target, stateID)
    end
    return removed
end

function Effects.ReduceState(target, stateID, stacks)
    stacks = stacks or 1
    local abilitySystem = target:getAbilitySystemComponent()
    local handle = Effects.FindActiveEffectHandle(abilitySystem, GameplayConstants.STATE_PREFIX .. stateID)
    if handle == nil then
        return false
    end
    local removed = abilitySystem:removeActiveGameplayEffect(handle, stacks)
    if removed then
        publishStateChanged(target, stateID)
    end
    return removed
end

function Effects.ClearStates(target)
    local abilitySystem = target:getAbilitySystemComponent()
    local handles = {}
    for _, activeEffect in ipairs(abilitySystem:getActiveGameplayEffects()) do
        local spec = assert(activeEffect.spec)
        local effect = assert(spec.effect)
        if string.startsWith(effect.id, GameplayConstants.STATE_PREFIX) then
            handles[#handles + 1] = activeEffect.handle
        end
    end
    if #handles == 0 then
        return
    end
    for _, handle in ipairs(handles) do
        abilitySystem:removeActiveGameplayEffect(handle)
    end
    publishStateChanged(target)
end

function Effects.GetStateStacks(target)
    local result = {}
    for _, activeEffect in ipairs(target:getAbilitySystemComponent():getActiveGameplayEffects()) do
        local spec = assert(activeEffect.spec)
        local effect = assert(spec.effect)
        local stateID = effect.data.stateID
        if stateID ~= nil then
            result[stateID] = activeEffect.stacks
        end
    end
    return result
end

function Effects.GetStateIDs(target)
    return table.orderedStringKeys(Effects.GetStateStacks(target))
end

function Effects.FindActiveEffectHandle(abilitySystem, effectID)
    for _, activeEffect in ipairs(abilitySystem:getActiveGameplayEffects()) do
        local spec = assert(activeEffect.spec)
        local effect = assert(spec.effect)
        if effect.id == effectID then
            return activeEffect.handle
        end
    end
    return nil
end

return Effects
