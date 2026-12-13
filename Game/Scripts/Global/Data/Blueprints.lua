local Engine = require("Engine")
local GlobalCore = require("GlobalCore")
local Blueprint = require("Global.Blueprint")
local Logging = require("Global.Utils.Logging")

local BlueprintFiles = require("Global.Data.BlueprintFiles")
local BlueprintActorOverrides = require("Global.Data.BlueprintActorOverrides")
local ActorPreviews = require("Global.Data.ActorPreviews")

local ResourceFileConstants = Engine.ResourceFileConstants
local RuntimeProviders = Engine.RuntimeProviders
local TextureManager = GlobalCore.TextureManager

local function prepareBlueprintData(data, loading)
    assert(Class.isInstance(data, "table"), "Blueprint data must be a table")
    data.graph = loading:normaliseJsonNull(data.graph)
    return data
end

---@class Global.Data.Blueprints
local DataBlueprints = {}

---@param data      Global.Data.Cache
---@param classDict Engine.ClassDict
---@param options   Global.Data.RuntimeOptions
function DataBlueprints:init(data, loading, classDict, options)
    self._state = data
    self._classDict = classDict
    self._loading = loading
    self._configResolver = options.configResolver
    self._actorPreviews = ActorPreviews.new(classDict, function (classPath)
        return self:resolveClassPath(classPath)
    end, options
    )
end

function DataBlueprints:getActorPreviewData(classPath, classVarChanges)
    return self._actorPreviews:get(classPath, classVarChanges)
end

function DataBlueprints:clearActorPreviewCache()
    self._actorPreviews:clear()
end

---@return string[]
function DataBlueprints:_loadBlueprintClassPaths()
    if self._state.blueprintClassPaths ~= nil then
        return self._state.blueprintClassPaths
    end
    local files = {}
    self._loading:drainFileBatch({ BlueprintFiles.SPEC }, function (item)
        BlueprintFiles.Collect(files, item)
    end)
    return BlueprintFiles.Publish(self._state, files)
end

function DataBlueprints:resolveClassPath(className)
    if not Class.isInstance(className, "string") then
        return ""
    end
    className = className:match("^%s*(.-)%s*$")
    if not bool(className) then
        return ""
    end
    if self._classDict:containsCached(className) then
        return className
    end
    local cachedPath = self._classDict:findCachedPathByName(className)
    if cachedPath ~= nil then
        return cachedPath
    end
    self:_loadBlueprintClassPaths()
    local blueprintPath = assert(self._state.blueprintClassPathIndex)[className]
    if blueprintPath ~= nil then
        return blueprintPath
    end
    return className
end

function DataBlueprints:getCommonFunction(name)
    if self._state.commonFunctionsData[name] == nil then
        local path = "./Data/CommonFunctions/" .. tostring(name) .. ResourceFileConstants.DATA_EXTENSION
        assert(Engine.dataExists(path), "Common function not found: " .. tostring(name))
        local loadedData = self._loading:normaliseJsonNull(Engine.loadData(path))
        ---@cast loadedData Global.Data.GraphData
        self._state.commonFunctionsData[name] = loadedData
    end
    return Blueprint.Common(self._state.commonFunctionsData[name], name)
end

---@param classVarChanges table<string, Global.Data.ClassVarValue> | nil
---@param loadTexture?    fun(path: string): sf.Texture
function DataBlueprints:genActorFromClassPath(classPath, tag, classVarChanges, loadTexture)
    if not bool(classPath) then
        return nil
    end
    local classModel = self._classDict:get(classPath)
    if classModel == nil then
        return nil
    end
    local texturePath = classModel.texturePath or ""
    local defaultRect = classModel.defaultRect
    local resolveTexture = loadTexture or TextureManager.load
    local texture = bool(texturePath) and resolveTexture(texturePath) or nil
    local actor = classModel.GenActor(classModel, texture, defaultRect, tag)
    actor:setMapTag(tag == nil and "" or tostring(tag))
    actor.texturePath = texturePath
    BlueprintActorOverrides.ApplyGeneration(actor)
    if classVarChanges ~= nil then
        BlueprintActorOverrides.ApplyChanges(actor, classVarChanges, self._configResolver, resolveTexture)
        BlueprintActorOverrides.ApplyGeneration(actor)
    end
    return actor
end

function DataBlueprints:genActorFromClassName(className, tag)
    return self:genActorFromClassPath(self:resolveClassPath(className), tag)
end

---@param classVarChanges table<string, Global.Data.ClassVarValue> | nil
---@param loadTexture?    fun(path: string): sf.Texture
function DataBlueprints:genActorFromData(actorData, layerName, classVarChanges, loadTexture)
    local tag = actorData.tag
    local position = actorData.position
    local blueprint = actorData.bp
    if blueprint == nil then
        Logging.warning("Actor %s in layer %s has no bp", tostring(tag), tostring(layerName))
        return nil
    end
    blueprint = self:resolveClassPath(blueprint)
    local actor = self:genActorFromClassPath(blueprint, tag, classVarChanges, loadTexture)
    if actor == nil then
        return nil
    end
    actor:setMapPosition(sf.Vector2f.new(position.x, position.y))
    return actor
end

function DataBlueprints:resolveBlueprintData(classPath)
    if self._state.blueprintClassPaths == nil then
        self:_loadBlueprintClassPaths()
    end
    if Class.isInstance(self._state.blueprintClassData[classPath], "string") then
        local loadedData = prepareBlueprintData(
            Engine.decodeData(tostring(self._state.blueprintClassData[classPath])), self._loading
        )
        ---@cast loadedData table<string, Global.Data.JsonValue>
        self._state.blueprintClassData[classPath] = loadedData
    end
    if self._state.blueprintClassData[classPath] ~= nil then
        return self._state.blueprintClassData[classPath]
    end
    local relative = classPath:match("^Data%.Blueprints%.(.+)$")
    if relative == nil then
        return nil
    end
    local path = "./Data/Blueprints/" .. relative:gsub("%.", "/") .. ResourceFileConstants.DATA_EXTENSION
    if not Engine.dataExists(path) then
        return nil
    end
    local loadedData = prepareBlueprintData(Engine.loadData(path), self._loading)
    ---@cast loadedData table<string, Global.Data.JsonValue>
    self._state.blueprintClassData[classPath] = loadedData
    return loadedData
end

function DataBlueprints:installRuntimeProviders()
    RuntimeProviders.installBlueprint(function (classPath)
        return self:resolveBlueprintData(classPath)
    end)
end

return class(DataBlueprints)
