---@meta Global.Data.BlueprintActorOverrides

---@class Global.Data.ComponentFieldDescriptor
---@field type      string | table
---@field module?   string
---@field metadata? table

local BlueprintActorOverrides = {}

---@param actor Engine.Actor
function BlueprintActorOverrides.ApplyGeneration(actor) end

---@param actor          Engine.Actor
---@param changes        table<string, Global.Data.ClassVarValue>
---@param configResolver fun(configName: string, settingName: string): string
---@param loadTexture?   fun(path: string): sf.Texture
function BlueprintActorOverrides.ApplyChanges(actor, changes, configResolver, loadTexture) end

---@param overrides   Global.Blueprint.ComponentOverrides
---@param resolveType fun(name: string): Class.ClassType<Engine.Component> | nil
---@return table<string, table<string, Global.Data.ComponentFieldDescriptor>>
function BlueprintActorOverrides.ComponentDescriptors(overrides, resolveType) end

---@param owner          Engine.Actor | Global.Data.ActorPreviewData
---@param actorType      Class.ClassType<any>
---@param key            string
---@param value          Global.Data.ClassVarValue
---@param descriptor     any
---@param configResolver fun(configName: string, settingName: string): string
---@return any
function BlueprintActorOverrides.ResolveValue(owner, actorType, key, value, descriptor, configResolver) end

---@param descriptor any
---@return boolean
function BlueprintActorOverrides.IsBlueprintOnly(descriptor) end

---@param component   Engine.Component
---@param fields      table<string, Global.Data.ClassVarValue>
---@param descriptors table<string, Global.Data.ComponentFieldDescriptor>
function BlueprintActorOverrides.ApplyComponentMembers(component, fields, descriptors) end

return BlueprintActorOverrides
