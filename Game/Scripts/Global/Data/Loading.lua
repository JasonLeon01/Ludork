local Engine = require("Engine")
local cjson = require("cjson")
local Blueprint = require("Global.Blueprint")
local FileBatch = require("Global.Utils.FileBatch")
local Logging = require("Global.Utils.Logging")
local Path = require("Global.Utils.Path")
local LoadSpecs = require("Global.Data.LoadSpecs")
local BlueprintFiles = require("Global.Data.BlueprintFiles")
local GeneralDataSchema = require("Global.Data.GeneralDataSchema")

local ResourceFileConstants = Engine.ResourceFileConstants
local animationFrameEncoding = Engine.AnimationData.new({}).frameEncoding
local BLUEPRINT_PREPARATION_BYTES = 512 * 1024
local MAX_BLUEPRINT_FILE_BYTES = 64 * 1024
local Curve = Engine.Curve
local Vector2Curve = Engine.Vector2Curve
local Vector3Curve = Engine.Vector3Curve
local Vector4Curve = Engine.Vector4Curve

local categoryFields = {
    animations = "animationData",
    commonFunctions = "commonFunctionsData",
    tilesets = "tilesetData",
    autoTiles = "autoTileData",
    general = "generalData",
    curves = "curveData",
    textConfigs = "textConfigData",
}

---@class Global.Data.Loading
local DataLoading = {
    _FILE_BATCH_POLL_LIMIT = 64,
}

---@param data Global.Data.Cache
function DataLoading:init(data)
    self._state = data
end

---@param value       Global.Data.JsonValue | userdata
---@param seen        table | nil
---@param checkpoint? fun()
---@return Global.Data.JsonValue
function DataLoading:normaliseJsonNull(value, seen, checkpoint)
    if value == cjson.null then
        return nil
    end
    if not Class.isInstance(value, "table") then
        return value
    end
    ---@cast value table
    seen = seen or {}
    if seen[value] ~= nil then
        return seen[value]
    end
    local result = {}
    seen[value] = result
    local length = value.n
    local hasLength = Class.isInstance(length, "number") and math.type(length) == "integer" and length >= 0
    local arrayValue = true
    for key in pairs(value) do
        if checkpoint then
            checkpoint()
        end
        if not (hasLength and key == "n") then
            if not Class.isInstance(key, "number") or key < 1 or key % 1 ~= 0 or (hasLength and key > length) then
                arrayValue = false
                break
            end
        end
    end
    if arrayValue then
        if hasLength then
            result.n = length
        else
            length = #value
        end
        for index = 1, length do
            if checkpoint then
                checkpoint()
            end
            local item = value[index]
            result[index] = (item == nil or item == cjson.null) and cjson.null
                or self:normaliseJsonNull(item, seen, checkpoint)
        end
        return result
    end
    for key, item in pairs(value) do
        if checkpoint then
            checkpoint()
        end
        local normalised = self:normaliseJsonNull(item, seen, checkpoint)
        if normalised ~= nil then
            result[self:normaliseJsonNull(key, seen, checkpoint)] = normalised
        end
    end
    return result
end

---@param relativePath string
---@return string
local function animationNameFromRelativePath(relativePath)
    local suffix = ResourceFileConstants.ANIMATION_CACHE_SUFFIX
    assert(string.endsWith(relativePath, suffix), "Invalid compressed animation file name: " .. relativePath)
    local name = relativePath:sub(1, -#suffix - 1)
    assert(bool(name), "Compressed animation name must not be empty")
    return name
end

---@param specs  FileBatchSpec[]
---@param onItem fun(item: FileBatchItem, snapshot: FileBatchSnapshot)
---@return integer
---@diagnostic disable-next-line: unused
function DataLoading:drainFileBatch(specs, onItem)
    assert(bool(asyncio), "asyncio is not initialised")
    local async = asyncio
    local job = async.start_file_batch(specs)
    while true do
        local snapshot = async.poll_file_batch(job, DataLoading._FILE_BATCH_POLL_LIMIT, true)
        if snapshot.state == asyncio.FILE_BATCH_FAILED then
            error(FileBatch.FormatError(snapshot.error))
        end
        if snapshot.state == asyncio.FILE_BATCH_CANCELLED then
            error("File batch was cancelled")
        end
        for _, item in ipairs(snapshot.items or {}) do
            onItem(item, snapshot)
        end
        if snapshot.state == asyncio.FILE_BATCH_COMPLETED and snapshot.drained then
            return snapshot.total
        end
    end
end

---@param spec         FileBatchSpec
---@param onFileLoaded fun() | nil
function DataLoading:_loadOneCategory(spec, onFileLoaded)
    local stage = self:beginInitialLoad()
    self:drainFileBatch({ spec }, function (item)
        self:applyInitialLoadItem(stage, item)
        if onFileLoaded ~= nil then
            onFileLoaded()
        end
    end)
    local field = assert(categoryFields[spec.category])
    if spec.category == "animations" then
        self._state.animationData = stage.animationData
    elseif spec.category == "curves" then
        self._state.curveData = stage.curveData
        self._state.curveTypes = stage.curveTypes
    else
        self._state[field] = stage[field]
    end
end

---@diagnostic disable-next-line: unused
function DataLoading:beginInitialLoad(includeBlueprints)
    return {
        blueprintClassData = includeBlueprints and {} or nil,
        blueprintBytesRemaining = BLUEPRINT_PREPARATION_BYTES,
        animationData = {},
        curveData = {},
        curveTypes = {},
        textConfigData = {},
        commonFunctionsData = {},
        tilesetData = {},
        autoTileData = {},
        generalData = {},
        aborted = false,
        committed = false,
    }
end

function DataLoading:prepareBlueprintData(data)
    assert(Class.isInstance(data, "table"), "Blueprint data must be a table")
    ---@cast data table
    data.graph = self:normaliseJsonNull(data.graph)
    return data
end

---@param loading Global.Data.Loading
---@param bytes   string
---@param path    string
local function prepareBlueprint(loading, bytes, path)
    local data = loading:prepareBlueprintData(Engine.decodeData(bytes))
    Blueprint.PrepareClass(data.compiledContent, path)
    return data
end

function DataLoading:applyInitialLoadItem(stage, item, remainingMilliseconds)
    assert(not stage.aborted, "Initial data stage is unavailable")
    assert(not stage.committed, "Initial data stage is already committed")
    local relativePath = item.relativePath
    local category = item.category
    Logging.debug("Loading %s: %s", category, relativePath)
    if category == BlueprintFiles.SPEC.category then
        local files = assert(stage.blueprintClassData)
        local path = BlueprintFiles.Collect(files, item)
        local bytes = assert(item.content)
        if PLATFORM ~= "web" and remainingMilliseconds
            and #bytes <= MAX_BLUEPRINT_FILE_BYTES and #bytes <= stage.blueprintBytesRemaining then
            stage.blueprintBytesRemaining = stage.blueprintBytesRemaining - #bytes
            -- Keep the original bytes on failure so the class request reports
            -- its normal error, without aborting the load of an unrelated map.
            local ok, definition = pcall(prepareBlueprint, self, bytes, path)
            if ok then
                files[path] = definition
            end
        end
        return path
    end
    local decoded
    if item.conversion ~= nil then
        decoded = FileBatch.ReadData(item.conversion, remainingMilliseconds)
    else
        decoded = Engine.decodeData(assert(item.content))
    end
    local checkpoint
    if remainingMilliseconds then
        local nodes = 0
        checkpoint = function ()
            nodes = nodes + 1
            if nodes == 256 then
                nodes = 0
                remainingMilliseconds()
            end
        end
    end
    local payload = self:normaliseJsonNull(decoded, nil, checkpoint)
    ---@cast payload table<string, Global.Data.JsonValue>
    local name = Path.NormaliseSeparators((os.path.splitext(relativePath)))
    if category == "animations" then
        assert(payload.type == "compressedAnimation", "Invalid compressed animation type: " .. relativePath)
        name = animationNameFromRelativePath(relativePath)
        if payload.frameEncoding ~= animationFrameEncoding then
            local rebuild = stage.rebuildAnimation
            assert(rebuild, "Unsupported compressed animation frame encoding: " .. relativePath)
            stage.animationData[name] = rebuild(name)
            return name
        end
        payload.type = nil
        stage.animationData[name] = Engine.AnimationData.new(payload)
    elseif category == "commonFunctions" then
        payload.type = nil
        stage.commonFunctionsData[name] = payload
    elseif category == "tilesets" then
        payload.type = nil
        ---@cast payload table<string, Engine.RuntimeDataValue>
        stage.tilesetData[name] = Engine.Tileset.fromData(payload)
    elseif category == "autoTiles" then
        payload.type = nil
        ---@cast payload table<string, string | boolean>
        stage.autoTileData[name] = Engine.AutoTile.fromData(payload)
    elseif category == "general" then
        payload.type = nil
        GeneralDataSchema.Canonicalise(payload, relativePath)
        stage.generalData[name] = payload
    elseif category == "curves" then
        local curveType = payload.type
        payload.type = nil
        if curveType == "curve" then
            local curveData = payload
            ---@cast curveData Engine.CurveData
            stage.curveData[name] = Curve.fromData(curveData)
        elseif curveType == "vector2Curve" then
            local curveData = payload
            ---@cast curveData Engine.Vector2CurveData
            stage.curveData[name] = Vector2Curve.fromData(curveData)
        elseif curveType == "vector3Curve" then
            local curveData = payload
            ---@cast curveData Engine.Vector3CurveData
            stage.curveData[name] = Vector3Curve.fromData(curveData)
        elseif curveType == "vector4Curve" then
            local curveData = payload
            ---@cast curveData Engine.Vector4CurveData
            stage.curveData[name] = Vector4Curve.fromData(curveData)
        else
            error("Invalid curve type " .. tostring(curveType) .. ": " .. relativePath)
        end
        stage.curveTypes[name] = curveType
    elseif category == "textConfigs" then
        assert(
            payload.type == "plainTextConfig" or payload.type == "richTextConfig",
            "Invalid text config type: " .. relativePath
        )
        stage.textConfigData[name] = payload
    else
        error("Unknown initial data category: " .. tostring(category))
    end
    return name
end

function DataLoading:commitInitialLoad(stage)
    assert(not stage.aborted, "Initial data stage is unavailable")
    assert(not stage.committed, "Initial data stage is already committed")
    self._state.animationData = stage.animationData
    self._state.curveData = stage.curveData
    self._state.curveTypes = stage.curveTypes
    self._state.textConfigData = stage.textConfigData
    self._state.plainTextConfigs = {}
    self._state.richTextConfigs = {}
    self._state.commonFunctionsData = stage.commonFunctionsData
    self._state.tilesetData = stage.tilesetData
    self._state.autoTileData = stage.autoTileData
    self._state.generalData = stage.generalData
    if stage.blueprintClassData ~= nil and self._state.blueprintClassPaths == nil then
        BlueprintFiles.Publish(self._state, stage.blueprintClassData)
    end
    stage.committed = true
end

---@diagnostic disable-next-line: unused
function DataLoading:abortInitialLoad(stage)
    if not stage.committed then
        stage.aborted = true
    end
end

function DataLoading:countLoadableFiles(dataRoot, needExt, recursive)
    if needExt ~= nil and not string.endsWith(tostring(needExt), "json") then
        return 0
    end
    local suffix = needExt or ResourceFileConstants.DATA_EXTENSION
    local total = 0
    self:drainFileBatch({
        {
            category = "count",
            root = dataRoot,
            suffix = suffix,
            recursive = recursive == true,
            required = false,
        },
    },
        function ()
            total = total + 1
        end)
    return total
end

function DataLoading:loadAnimations(onFileLoaded)
    self:_loadOneCategory({
        category = "animations",
        root = Engine.getAnimationCacheRoot(),
        suffix = ResourceFileConstants.ANIMATION_CACHE_SUFFIX,
        recursive = true,
        required = false,
    }, onFileLoaded)
end

function DataLoading:loadCommonFunctions(onFileLoaded)
    self:_loadOneCategory(LoadSpecs.commonFunctions, onFileLoaded)
end

function DataLoading:loadTilesets(onFileLoaded)
    self:_loadOneCategory(LoadSpecs.tilesets, onFileLoaded)
end

function DataLoading:loadAutoTiles(onFileLoaded)
    self:_loadOneCategory(LoadSpecs.autoTiles, onFileLoaded)
end

function DataLoading:loadGeneralData(onFileLoaded)
    self:_loadOneCategory(LoadSpecs.general, onFileLoaded)
end

function DataLoading:loadCurves(onFileLoaded)
    self:_loadOneCategory(LoadSpecs.curves, onFileLoaded)
end

function DataLoading:loadTextConfigs(onFileLoaded)
    self:_loadOneCategory(LoadSpecs.textConfigs, onFileLoaded)
end

return class(DataLoading)
