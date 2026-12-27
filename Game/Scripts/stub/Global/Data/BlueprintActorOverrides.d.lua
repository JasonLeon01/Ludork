---@meta Global.Data.BlueprintActorOverrides

local BlueprintActorOverrides = {}

---@param actor Engine.Actor
function BlueprintActorOverrides.ApplyGeneration(actor) end

---@param actor          Engine.Actor
---@param changes        table<string, Global.Data.ClassVarValue>
---@param configResolver fun(configName: string, settingName: string): string
---@param loadTexture?   fun(path: string): sf.Texture
function BlueprintActorOverrides.ApplyChanges(actor, changes, configResolver, loadTexture) end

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

---@param component Engine.InstancedSpriteComponent | nil
---@param changes   table<string, Global.Data.ClassVarValue> | nil
---@return Engine.InstancedSpriteComponent
function BlueprintActorOverrides.ResolveInstancedSprites(component, changes) end

return BlueprintActorOverrides
