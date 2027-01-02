local Engine = require("Engine")
local GlobalCore = require("GlobalCore")

local TextureManager = GlobalCore.TextureManager

local BlueprintActorOverrides = {}

local function mergeSurfaceProperties(target, overrides)
    for field, value in pairs(overrides) do
        target[field] = value
    end
    return target
end

function BlueprintActorOverrides.ResolveValue(owner, actorType, key, value, descriptor, configResolver)
    if key == "surfaceProperties" and Class.isInstance(value, "table") then
        value = mergeSurfaceProperties(owner.surfaceProperties:asDict(), value)
    end
    if Class.isInstance(value, "string") and not bool(value) then
        local configName, settingName = Engine.resolveConfigVar(actorType, key)
        if configName ~= nil then
            local resolved = configResolver(configName, settingName)
            return Class.isInstance(resolved, "string") and resolved or tostring(resolved)
        end
    end
    return deepcopy(Engine.resolveTypedDataValue(value, descriptor.type, nil, descriptor.module))
end

function BlueprintActorOverrides.IsBlueprintOnly(descriptor)
    local fieldMetadata = descriptor ~= nil and descriptor.metadata or nil
    local value = fieldMetadata ~= nil and fieldMetadata.Meta ~= nil and fieldMetadata.Meta.BlueprintOnly or nil
    return value == true
end

local function applyTexture(actor, loadTexture)
    local texturePath = actor.texturePath
    if not bool(texturePath) then
        actor:setTexture(nil, true)
        return
    end
    actor:setTexture(loadTexture(texturePath), true)
    local rect = actor.defaultRect
    if rect ~= nil then
        actor:setTextureRect(rect)
    end
end

local function invalidComponentFields(componentType)
    local invalid = {}
    for _, base in ipairs(Class.getMro(componentType)) do
        local metadata = Engine.getClassTypeMetadata(base)
        if metadata ~= nil and metadata.InvalidVars ~= nil then
            for _, name in ipairs(metadata.InvalidVars) do
                invalid[name] = true
            end
        end
    end
    return invalid
end

local function isReadOnly(descriptor)
    local metadata = descriptor.metadata
    return metadata ~= nil and (metadata.readOnly == true or metadata.Meta ~= nil and metadata.Meta.ReadOnly == true)
end

function BlueprintActorOverrides.ComponentDescriptors(overrides, resolveType)
    assert(Class.isInstance(overrides, "table"), "componentOverrides must be a table")
    ---@type table<string, table<string, Global.Data.ComponentFieldDescriptor>>
    local descriptors = {}
    for name, fields in pairs(overrides) do
        assert(Class.isInstance(name, "string"), "Component overrides must use string keys")
        assert(Class.isInstance(fields, "table"), "Component override " .. name .. " must be a table")
        local componentType = assert(resolveType(name), "Unknown component " .. name)
        local invalid = invalidComponentFields(componentType)
        local members = {}
        for field in pairs(fields) do
            assert(Class.isInstance(field, "string"), "Component members must use string keys")
            local descriptor = Engine.resolveAttrMetadata(componentType, field)
            assert(
                field ~= "name" and field:sub(1, 1) ~= "_" and not invalid[field] and descriptor ~= nil
                    and not BlueprintActorOverrides.IsBlueprintOnly(descriptor) and not isReadOnly(descriptor),
                "Invalid component override " .. name .. "." .. field
            )
            members[field] = descriptor
        end
        descriptors[name] = members
    end
    return descriptors
end

function BlueprintActorOverrides.ApplyComponentMembers(component, fields, descriptors)
    if fields.texture ~= nil and fields.instances ~= nil
        and Class.isInstance(component, Engine.InstancedSpriteComponent) then
        ---@cast component Engine.InstancedSpriteComponent
        if component.texture ~= fields.texture then
            component:clearInstances()
        end
    end
    for _, key in ipairs(table.orderedStringKeys(fields, { "texture", "material", "materialParameters", "instances" })) do
        local descriptor = descriptors[key]
        local resolved = Engine.resolveTypedDataValue(fields[key], descriptor.type, nil, descriptor.module)
        Engine.setRuntimeTypedAttribute(component, key, deepcopy(resolved))
    end
end

---@param actor         Engine.Actor
---@param overrides     Global.Blueprint.ComponentOverrides
---@param storedChanges table<string, Global.Data.ClassVarValue>
local function applyComponentChanges(actor, overrides, storedChanges)
    local targets = {}
    local descriptors = BlueprintActorOverrides.ComponentDescriptors(overrides, function (name)
        local component = actor:findComponentByName(name)
        if component == nil then
            return nil
        end
        targets[name] = component
        return Class.type(component)
    end)
    local stored = storedChanges.componentOverrides or {}
    ---@cast stored Global.Blueprint.ComponentOverrides
    for name, fields in pairs(overrides) do
        local previous = stored[name] or {}
        local component = targets[name]
        if fields.material ~= nil and Class.isInstance(component, Engine.InstancedSpriteComponent) then
            ---@cast component Engine.InstancedSpriteComponent
            if component.material ~= fields.material then
                previous.materialParameters = nil
            end
        end
        BlueprintActorOverrides.ApplyComponentMembers(component, fields, descriptors[name])
        for field, value in pairs(fields) do
            previous[field] = deepcopy(value)
        end
        if bool(previous) then
            stored[name] = previous
        end
    end
    if bool(stored) then
        storedChanges.componentOverrides = stored
    end
end

---@param target table | userdata
---@return boolean
local function hasTransformOverride(target)
    return Class.hasOwnField(target, "setTranslation") or Class.hasOwnField(target, "setRotation")
        or Class.hasOwnField(target, "setScale") or Class.hasOwnField(target, "setOrigin")
end

-- Instance overrides and script members (including later mixins) take
-- precedence over the native API. Script rotation receives degrees.
---@param actor Engine.Actor
---@return boolean
local function requiresScriptTransform(actor)
    if hasTransformOverride(actor) then
        return true
    end
    for _, owner in ipairs(Class.getMro(actor)) do
        if rawget(owner, "__ludorkClass") and (rawget(owner, "__getters") ~= nil or hasTransformOverride(owner)) then
            return true
        end
    end
    return false
end

function BlueprintActorOverrides.ApplyGeneration(actor)
    if not requiresScriptTransform(actor) then
        actor:_applyGenerationTransform()
        return
    end
    actor:setTranslation(actor.defaultTranslation)
    actor:setRotation(actor.defaultRotation)
    actor:setScale(actor.defaultScale)
    actor:setOrigin(actor.defaultOrigin)
end

function BlueprintActorOverrides.ApplyChanges(actor, changes, configResolver, loadTexture)
    assert(Class.isInstance(changes, "table"), "Blueprint instance overrides must be a table")
    local actorType = Class.type(actor)
    local descriptors = {}
    for key in pairs(changes) do
        assert(Class.isInstance(key, "string"), "Blueprint instance overrides must use string keys")
        if key ~= "componentOverrides" then
            local descriptor = Engine.resolveAttrMetadata(actorType, key)
            assert(descriptor ~= nil, "Undeclared Blueprint instance override '" .. key .. "'")
            descriptors[key] = descriptor
        end
    end
    ---@type Global.Data.GeneratedActor
    local generatedActor = actor
    local storedChanges = generatedActor.classVarChanges
    if storedChanges == nil then
        storedChanges = {}
    else
        storedChanges = deepcopy(storedChanges)
    end
    if changes.componentOverrides ~= nil then
        applyComponentChanges(actor, changes.componentOverrides, storedChanges)
    end
    for _, key in ipairs(table.orderedStringKeys(changes, { "material", "materialParameters" })) do
        local value = changes[key]
        if key ~= "componentOverrides" then
            local descriptor = descriptors[key]
            if not BlueprintActorOverrides.IsBlueprintOnly(descriptor) then
                local previous = storedChanges[key]
                if key == "surfaceProperties" and Class.isInstance(previous, "table")
                    and Class.isInstance(value, "table") then
                    mergeSurfaceProperties(previous, value)
                else
                    storedChanges[key] = deepcopy(value)
                end
                local resolved = BlueprintActorOverrides.ResolveValue(
                    actor, actorType, key, value, descriptor, configResolver
                )
                if key == "material" and actor.material ~= resolved then
                    storedChanges.materialParameters = nil
                end
                Engine.setRuntimeTypedAttribute(actor, key, resolved)
            end
        end
    end
    if bool(storedChanges) then
        generatedActor.classVarChanges = storedChanges
    end
    actor:normaliseAutoSoundParams()
    if changes.texturePath ~= nil or changes.defaultRect ~= nil then
        applyTexture(actor, loadTexture or TextureManager.load)
    end
end

return BlueprintActorOverrides
