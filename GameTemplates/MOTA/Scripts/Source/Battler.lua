local Engine = require("Engine")
local GlobalCore = require("GlobalCore")
local AbilitySystemChangeKind = require("Enums.AbilitySystemChangeKind")
local MotaEventKey = require("Enums.MotaEventKey")
local Particle = require("Enums.Particle")
local Data = require("Global.Data")
local GameSystem = require("Source.System")

local AbilitySystemComponent = GlobalCore.AbilitySystemComponent
local Animation = GlobalCore.Animation
local AttributeSet = GlobalCore.AttributeSet

local Battler = {}

local function onAttributeWrite(oldValue, newValue, abilitySystem, name)
    if abilitySystem ~= nil then
        abilitySystem:onAttributeWrite(name, oldValue, newValue)
    end
end

local function onNumericAttributeChanged(oldValue, newValue, _change, battler, name)
    if battler == nil then
        return
    end
    if battler.getLoading ~= nil and battler:getLoading() then
        return
    end
    if oldValue == newValue then
        return
    end
    Engine.publish(MotaEventKey.AbilitySystemChanged, {
        owner = battler,
        kind = AbilitySystemChangeKind.Attribute,
        name = name
    })
end

function Battler:init(attributes)
    assert(Class.isInstance(attributes, AttributeSet), "Battler requires a generated AttributeSet")
    self.attributes = attributes
    self._abilitySystemComponent = AbilitySystemComponent.new(self, attributes)
    self._attributeMonitorParams = {}
    self._attributeChangeListenerParams = {}
    for _, name in ipairs(attributes:getAttributeNames()) do
        local schema = attributes:getAttributeSchema(name)
        if schema.type == "int" or schema.type == "float" then
            local params = setmetatable({ self._abilitySystemComponent, name }, { __mode = "v" })
            self._attributeMonitorParams[#self._attributeMonitorParams + 1] = params
            Class.monitor(attributes, name, onAttributeWrite, params, true)
            local listenerParams = setmetatable({ self, name }, { __mode = "v" })
            self._attributeChangeListenerParams[#self._attributeChangeListenerParams + 1] = listenerParams
            self._abilitySystemComponent:addAttributeChangeListener(name, onNumericAttributeChanged, listenerParams)
        end
    end
end

function Battler:getAbilitySystemComponent()
    return self._abilitySystemComponent
end

function Battler:getAttr(name, base)
    local abilitySystem = self:getAbilitySystemComponent()
    if base then
        return abilitySystem:getNumericAttributeBase(name)
    end
    return abilitySystem:getNumericAttribute(name)
end

function Battler:setAttr(name, value)
    self:getAbilitySystemComponent():setNumericAttributeBase(name, value)
end

function Battler:addAttr(name, delta)
    self:setAttr(name, self:getAttr(name, true) + delta)
end

---@param position sf.Vector2f
local function playSparksHit(position)
    local sound = GameSystem.GetConfigValue("Audio", "sparksHitSE")
    if bool(sound) then
        GlobalCore.AudioManager.playSound(
            sound,
            Engine.SoundFilter.new({
                spatial = true,
                position = sf.Vector3f.new(position.x, position.y, 0.0),
                relativeToListener = false
            })
        )
    end
end

---@param tags      Engine.AnimationTimeTag[]
---@param earliest? number
---@return number | nil
local function earliestDamageTime(tags, earliest)
    for _, tag in ipairs(tags) do
        if tag.tag == "dmg" and tag.time >= 0 and (earliest == nil or tag.time < earliest) then
            earliest = tag.time
        end
    end
    return earliest
end

function Battler:playAttackAnimationAt(scene, targetPosition)
    local halfCell = Engine.GetCellSize() * 0.5
    local centre = sf.Vector2f.new(targetPosition.x + halfCell, targetPosition.y + halfCell)
    local duration = 0.0
    ---@type number | nil
    local damageTime
    ---@type GlobalCore.Animation | nil
    local animation = nil
    if bool(self.attributes.animationKey) then
        animation = Animation.new(Data.GetAnimation(self.attributes.animationKey), true)
        animation:setPosition(centre)
        scene:addAnim(animation)
        duration = animation:getVisualDuration()
        damageTime = earliestDamageTime(animation:getAllTimeTags())
    end
    if bool(self.attributes.particleKey) then
        local emissionDuration, tags = scene:getGameMap():playParticleOnce(self.attributes.particleKey, centre)
        duration = math.max(duration, emissionDuration)
        damageTime = earliestDamageTime(tags, damageTime)
        if self.attributes.particleKey == Particle.Sparks then
            playSparksHit(centre)
        end
    end
    if damageTime == nil or damageTime > duration then
        damageTime = 0
    end
    return animation, duration, damageTime
end

return class(Battler)
