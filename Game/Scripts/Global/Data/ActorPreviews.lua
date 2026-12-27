local Engine = require("Engine")
local GlobalFunctions = require("GlobalFunctions")
local BlueprintActorOverrides = require("Global.Data.BlueprintActorOverrides")

local ComponentsFunctions = GlobalFunctions.Components
local Actor = Engine.Actor

local spriteMembers = { "texture", "material", "materialParameters", "instances" }

local displayFields = {
    texturePath = "texturePath",
    defaultRect = "rect",
    defaultTranslation = "translation",
    defaultRotation = "rotation",
    defaultScale = "scale",
    defaultOrigin = "origin",
    visible = "visible",
    surfaceProperties = "surfaceProperties",
    material = "material",
    materialParameters = "materialParameters",
    conditionVariable = "conditionVariable",
    conditionOperator = "conditionOperator",
    conditionValue = "conditionValue",
}

---@class Global.Data.ActorPreviews
local ActorPreviews = {}

function ActorPreviews:init(classDict, resolveClassPath, options)
    self._classDict = classDict
    self._resolveClassPath = resolveClassPath
    self._configResolver = options.configResolver
    self._conditionalActorBase = options.conditionalActorBase
    self._childActorComponentBase = options.childActorComponentBase
    self:clear()
end

function ActorPreviews:clear()
    self._templates = {}
end

---@param source Global.Data.ActorPreviewData
---@return Global.Data.ActorPreviewData
local function copyData(source)
    return {
        texturePath = source.texturePath,
        instancedSpriteComp = source.instancedSpriteComp and source.instancedSpriteComp:clonePreset(),
        rect = source.rect:copy(),
        translation = source.translation:copy(),
        rotation = source.rotation,
        scale = source.scale:copy(),
        origin = source.origin:copy(),
        visible = source.visible,
        surfaceProperties = source.surfaceProperties:copy(),
        material = source.material,
        materialParameters = deepcopy(source.materialParameters),
        conditionVariable = source.conditionVariable,
        conditionOperator = source.conditionOperator,
        conditionValue = source.conditionValue,
        children = {},
    }
end

local function resolveComponentField(componentType, attrs, key)
    local descriptor = assert(Engine.resolveAttrMetadata(componentType, key))
    local value = attrs[key]
    if value == nil and descriptor.metadata ~= nil then
        value = descriptor.metadata.default
    end
    if value == nil then
        return componentType[key]
    end
    return Engine.resolveTypedDataValue(value, descriptor.type, nil, descriptor.module)
end

function ActorPreviews:_getTemplate(classPath)
    if self._templates[classPath] ~= nil then
        return self._templates[classPath]
    end
    local classModel = self._classDict:get(classPath)
    if classModel == nil then
        return nil
    end
    assert(Class.isSubclass(classModel, Actor), "Actor preview class must derive from Engine.Actor: " .. classPath)
    local conditional = self._conditionalActorBase ~= nil and Class.isSubclass(classModel, self._conditionalActorBase)
    ---@type Global.Data.ActorPreviewData
    local data = {
        texturePath = classModel.texturePath or "",
        instancedSpriteComp = nil,
        rect = classModel.defaultRect:copy(),
        translation = classModel.defaultTranslation:copy(),
        rotation = classModel.defaultRotation,
        scale = classModel.defaultScale:copy(),
        origin = classModel.defaultOrigin:copy(),
        visible = classModel.visible,
        surfaceProperties = classModel.surfaceProperties:copy(),
        material = classModel.material,
        materialParameters = deepcopy(classModel.materialParameters or {}),
        conditionVariable = conditional and classModel.conditionVariable or "",
        conditionOperator = conditional and classModel.conditionOperator or "==",
        conditionValue = conditional and classModel.conditionValue or 0,
        children = {},
    }
    if conditional then
        data.conditionValue = classModel.conditionValue
    end
    local children = {}
    local componentTypes = {}
    local spriteName
    for _, definition in ipairs(ComponentsFunctions.getComponentDefinitions(classModel)) do
        local module, name = definition.type:match("^(.+)%.([^.]+)$")
        local componentType = assert(
            Engine.resolveMetadataType({ module, name }), "Unknown component type " .. definition.type
        )
        componentTypes[definition.name] = componentType
        if Class.isSubclass(componentType, Engine.InstancedSpriteComponent) then
            spriteName = definition.name
            local preset = {}
            for _, member in ipairs(spriteMembers) do
                preset[member] = resolveComponentField(componentType, definition.attrs, member)
            end
            data.instancedSpriteComp = Engine.InstancedSpriteComponent.new(preset)
        elseif self._childActorComponentBase ~= nil and Class.isSubclass(componentType, self._childActorComponentBase) then
            children[#children + 1] = {
                name = definition.name,
                className = resolveComponentField(componentType, definition.attrs, "className"),
                relativePosition = resolveComponentField(componentType, definition.attrs, "relativePosition"),
            }
        end
    end
    ---@type Global.Data.ActorPreviewTemplate
    local template = {
        classModel = classModel,
        conditional = conditional,
        data = data,
        children = children,
        componentTypes = componentTypes,
        spriteName = spriteName,
    }
    self._templates[classPath] = template
    return template
end

function ActorPreviews:_get(classPath, classVarChanges, ancestors)
    classPath = self._resolveClassPath(classPath)
    if not bool(classPath) then
        return nil
    end
    assert(not ancestors[classPath], "Cyclic child Actor preview reference: " .. classPath)
    local template = self:_getTemplate(classPath)
    if template == nil then
        return nil
    end
    local data = copyData(template.data)
    ---@type Global.Blueprint.ComponentOverrides | nil
    local overrides
    if classVarChanges ~= nil then
        assert(Class.isInstance(classVarChanges, "table"), "Blueprint instance overrides must be a table")
        for _, key in ipairs(table.orderedStringKeys(classVarChanges, { "material", "materialParameters" })) do
            local value = classVarChanges[key]
            assert(Class.isInstance(key, "string"), "Blueprint instance overrides must use string keys")
            if key == "componentOverrides" then
                ---@cast value Global.Blueprint.ComponentOverrides
                overrides = value
                local descriptors = BlueprintActorOverrides.ComponentDescriptors(value, function (name)
                    return template.componentTypes[name]
                end)
                if template.spriteName ~= nil and data.instancedSpriteComp ~= nil then
                    local fields = value[template.spriteName]
                    if fields ~= nil then
                        local changes = {}
                        for _, member in ipairs(spriteMembers) do
                            changes[member] = fields[member]
                        end
                        BlueprintActorOverrides.ApplyComponentMembers(
                            data.instancedSpriteComp, changes, descriptors[template.spriteName]
                        )
                    end
                end
            else
                local descriptor = Engine.resolveAttrMetadata(template.classModel, key)
                assert(descriptor ~= nil, "Undeclared Blueprint instance override '" .. key .. "'")
                local target = displayFields[key]
                local conditionField = key == "conditionVariable" or key == "conditionOperator"
                    or key == "conditionValue"
                if target ~= nil and (not conditionField or template.conditional)
                    and not BlueprintActorOverrides.IsBlueprintOnly(descriptor) then
                    local resolved = BlueprintActorOverrides.ResolveValue(
                        data, template.classModel, key, value, descriptor, self._configResolver
                    )
                    if key == "material" and data.material ~= resolved then
                        data.materialParameters = {}
                    end
                    data[target] = resolved
                end
            end
        end
    end
    ancestors[classPath] = true
    for _, child in ipairs(template.children) do
        local fields = overrides and overrides[child.name]
        local childClassName = child.className
        local offset = child.relativePosition
        if fields ~= nil then
            local componentType = template.componentTypes[child.name]
            if fields.className ~= nil then
                childClassName = resolveComponentField(componentType, fields, "className")
            end
            if fields.relativePosition ~= nil then
                offset = resolveComponentField(componentType, fields, "relativePosition")
            end
        end
        childClassName = string.strip(childClassName)
        if bool(childClassName) then
            local appearance = self:_get(childClassName, nil, ancestors)
            if appearance ~= nil then
                data.children[#data.children + 1] = {
                    name = child.name,
                    relativePosition = offset:copy(),
                    appearance = appearance,
                }
            end
        end
    end
    ancestors[classPath] = nil
    return data
end

function ActorPreviews:get(classPath, classVarChanges)
    return self:_get(classPath, classVarChanges, {})
end

return class(ActorPreviews)
