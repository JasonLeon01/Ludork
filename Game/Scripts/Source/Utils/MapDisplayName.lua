local Engine = require("Engine")
local FileBatch = require("Global.Utils.FileBatch")
local MapPath = require("Global.Utils.MapPath")
local MapDataParser = require("Source.SceneComponents.MapBuilder.MapDataParser")
local LocaleCore = require("Source.Locale.Core")

local MapDisplayName = {}
---@type table<string, string | false>
local names = {}

function MapDisplayName.Store(mapPath, name)
    names[MapPath.Normalise(mapPath)] = name or ""
end

function MapDisplayName.GetCached(mapKey, currentMapPath)
    for _, path in ipairs(MapDataParser.GetPathCandidates(mapKey, currentMapPath)) do
        local name = names[path]
        if name == nil then
            break
        elseif name ~= false then
            return LocaleCore.ApplyStringLocaleFormat(bool(name) and name or mapKey)
        end
    end
    return LocaleCore.ApplyStringLocaleFormat(mapKey)
end

function MapDisplayName.Resolve(mapKey, currentMapPath)
    for _, path in ipairs(MapDataParser.GetPathCandidates(mapKey, currentMapPath)) do
        if names[path] == nil then
            if Engine.dataExists(MapDataParser.GetDataPath(path)) then
                local Builder = require("Source.SceneComponents.MapBuilder")

                Builder.new():loadMapData(path, currentMapPath)
            else
                names[path] = false
            end
        end
        if names[path] ~= false then
            break
        end
    end
    return MapDisplayName.GetCached(mapKey, currentMapPath)
end

function MapDisplayName.Begin(entries, currentMapPath)
    local paths = {}
    local specs = {}
    for _, entry in ipairs(entries) do
        for _, path in ipairs(MapDataParser.GetPathCandidates(entry[1], currentMapPath)) do
            if names[path] ~= false then
                if names[path] == nil and not paths[path]
                    and string.endsWith(path:lower(), Engine.ResourceFileConstants.DATA_EXTENSION) then
                    paths[path] = true
                    specs[#specs + 1] = {
                        category = path,
                        root = MapDataParser.DATA_ROOT,
                        file = path,
                        parseData = true,
                        dataLayout = "mapDisplayName",
                        required = false
                    }
                end
                break
            end
        end
    end
    if #specs == 0 then
        return nil
    end
    return { job = asyncio.start_file_batch(specs), paths = paths, entries = entries, currentMapPath = currentMapPath }
end

function MapDisplayName.Poll(request)
    local snapshot = asyncio.poll_file_batch(request.job, 16)
    if snapshot.state == asyncio.FILE_BATCH_FAILED then
        error(FileBatch.FormatError(snapshot.error))
    end
    for _, item in ipairs(snapshot.items) do
        local conversion = assert(item.conversion)
        local done, _, name = asyncio.step_file_batch_data(conversion, 1, 2)
        assert(done and Class.isInstance(name, "string"), "Invalid map display name")
        names[item.category] = name
        request.paths[item.category] = nil
    end
    if snapshot.state ~= asyncio.FILE_BATCH_COMPLETED or not snapshot.drained then
        return false
    end
    if bool(request.paths) then
        for missing in pairs(request.paths) do
            if names[missing] == nil then
                names[missing] = false
            end
        end
        local nextRequest = MapDisplayName.Begin(request.entries, request.currentMapPath)
        if nextRequest ~= nil then
            request.job = nextRequest.job
            request.paths = nextRequest.paths
            return false
        end
    end
    return true
end

function MapDisplayName.Cancel(request)
    if request ~= nil then
        asyncio.cancel_file_batch(request.job)
    end
end

return MapDisplayName
