local GlobalCore = require("GlobalCore")
local Data = require("Global.Data")
local FileBatch = require("Global.Utils.FileBatch")
local MapBuilder = require("Source.SceneComponents.MapBuilder")
local MapDataParser = require("Source.SceneComponents.MapBuilder.MapDataParser")
local MapConstants = require("Source.Configs.MapConstants")
local Teleporter = require("Source.MapActors.Teleporter")

local WARM_SECONDS = 0.002
-- Leave time for the outgoing draw and for registering the map on arrival.
local PREPARED_DEPARTURE_SECONDS = 0.018
local COLD_DEPARTURE_SECONDS = 0.022
local ARRIVAL_SECONDS = 0.015

---@class (partial) Source.Mota.FloorPreparation
local FloorPreparation = {}

function FloorPreparation:init(builder)
    self._builder = builder
    self._floors = {}
end

---@param floor Source.Mota.FloorPreparation.Floor
local function releaseRequests(floor)
    if floor.read ~= nil then
        asyncio.cancel_file_batch(floor.read)
        floor.read = nil
    end
    for _, request in pairs(floor.requests) do
        request:cancel()
    end
    floor.requests = {}
    floor.requested = nil
end

function FloorPreparation:clear()
    self._current = nil
    self._warm = nil
    for _, floor in pairs(self._floors) do
        releaseRequests(floor)
    end
    self._floors = {}
end

---@param floor Source.Mota.FloorPreparation.Floor
local function beginRead(floor)
    if floor.read == nil and floor.data == nil then
        floor.read = asyncio.start_file_batch({
            { category = "map", root = MapDataParser.DATA_ROOT, file = floor.file, parseData = true, required = true },
        })
    end
end

---@param builder  Source.SceneComponents.SceneMapBuilder
---@param floor    Source.Mota.FloorPreparation.Floor
---@param required boolean
---@return Global.GameMap.MapData | nil
local function loadTerrain(builder, floor, required)
    if floor.data ~= nil then
        return floor.data
    end
    local snapshot = asyncio.poll_file_batch(assert(floor.read), 1, required)
    if snapshot.state == asyncio.FILE_BATCH_FAILED then
        error(FileBatch.FormatError(snapshot.error))
    end
    local item = snapshot.items[1]
    if item == nil then
        assert(not required and not snapshot.drained, "Missing floor data: " .. floor.file)
        return nil
    end
    local _, data = builder:loadMapData(floor.file, nil, assert(item.conversion))
    assert(data.type ~= MapConstants.WORLD_MAP_TYPE)
    ---@cast data Global.GameMap.MapData
    floor.read = nil
    floor.data = data
    return data
end

---@param floor       Source.Mota.FloorPreparation.Floor
---@param data        Global.GameMap.MapData
---@param awaitBatch? fun(batch: GlobalCore.TextureLoadRequest[])
local function requestActorTextures(floor, data, awaitBatch)
    local seen = {}
    local limit = asyncio.file_worker_count()
    local batch = {}
    -- A transfer can take over while the warm-up coroutine is waiting.
    for _, request in pairs(floor.requests) do
        if request:getStatus() == GlobalCore.TextureLoadRequest.PENDING then
            batch[#batch + 1] = request
        end
    end
    for _, layerName in ipairs(data.layerOrder) do
        for _, actor in ipairs(data.actors[layerName] or {}) do
            if actor.bp ~= nil and not seen[actor.bp] then
                seen[actor.bp] = true
                local path = Data.GetBlueprintTexturePath(Data.ResolveClassPath(actor.bp))
                if path ~= nil and floor.requests[path] == nil then
                    if #batch >= limit then
                        -- Construction must not wait for speculative textures.
                        -- The next slice can fill any newly available slots.
                        if awaitBatch == nil then
                            return
                        end
                        awaitBatch(batch)
                        batch = {}
                    end
                    local request = GlobalCore.TextureManager.request(path, false, nil, false, 0)
                    floor.requests[path] = request
                    batch[#batch + 1] = request
                end
            end
        end
    end
    if awaitBatch ~= nil and #batch > 0 then
        awaitBatch(batch)
    end
    floor.requested = true
end

---@param requests table<string, GlobalCore.TextureLoadRequest> | GlobalCore.TextureLoadRequest[]
---@async
local function awaitTextures(requests)
    for _, request in pairs(requests) do
        while request:getStatus() == GlobalCore.TextureLoadRequest.PENDING do
            coroutine.yield(true)
        end
    end
end

---@param builder Source.SceneComponents.SceneMapBuilder
---@param floor   Source.Mota.FloorPreparation.Floor
---@async
local function warmFloor(builder, floor)
    beginRead(floor)
    local data = loadTerrain(builder, floor, false)
    while data == nil do
        coroutine.yield(true)
        data = loadTerrain(builder, floor, false)
    end
    ---@cast data Global.GameMap.MapData
    coroutine.yield()
    ---@param requests table<string, GlobalCore.TextureLoadRequest>
    ---@async
    local function awaitTiles(requests)
        floor.requests = requests
        awaitTextures(requests)
    end
    floor.tilemap = MapBuilder.GenerateTilemap(data.layers, data.layerOrder, data.width, data.height, awaitTiles)
    -- Tile layers now own their textures. Keep actor requests alive until map entry.
    releaseRequests(floor)
    coroutine.yield()
    requestActorTextures(floor, data, awaitTextures)
end

---@param file string
---@return boolean
local function ordinaryFloor(file)
    return not bool(os.path.dirname(file)) and file ~= MapConstants.WORLD_MANIFEST_FILE
end

function FloorPreparation:reset(current, maps)
    self:clear()
    self._current = current
    if PLATFORM == "web" or maps == nil or os.path.basename(current) == MapConstants.WORLD_MANIFEST_FILE then
        return
    end
    local index = Teleporter.FindCurrentMapIndex(maps, current)
    if index == nil then
        return
    end
    local targets = {}
    for _, step in ipairs({ 1, -1 }) do
        local key = maps[index + step]
        if key ~= nil then
            local file = self._builder:resolveMapPath(key, current)
            if ordinaryFloor(file) and file ~= current and self._floors[file] == nil then
                ---@type Source.Mota.FloorPreparation.Floor
                local floor = { file = file, requests = {} }
                self._floors[file] = floor
                targets[#targets + 1] = floor
            end
        end
    end
    ---@async
    local function prepare()
        for _, floor in ipairs(targets) do
            -- Speculative work must not fail the current map. Required entry
            -- loads the original resources and reports any errors normally.
            if not pcall(warmFloor, self._builder, floor) then
                releaseRequests(floor)
                floor.data = nil
                floor.tilemap = nil
            end
        end
    end
    self._warm = coroutine.create(prepare)
end

function FloorPreparation:warm(current, maps)
    if self._current ~= current then
        self:reset(current, maps)
    end
    if self._warm == nil then
        return
    end
    local deadline = perfCounter() + WARM_SECONDS
    repeat
        local ok, waiting = coroutine.resume(self._warm)
        if not ok then
            self._warm = nil
            error(waiting)
        end
        if coroutine.status(self._warm) == "dead" then
            self._warm = nil
            return
        end
    until waiting or perfCounter() >= deadline
end

function FloorPreparation:take(file)
    self._warm = nil
    for otherFile, other in pairs(self._floors) do
        if otherFile ~= file then
            releaseRequests(other)
            self._floors[otherFile] = nil
        end
    end
    if PLATFORM == "web" or not ordinaryFloor(file) then
        return nil
    end
    local floor = self._floors[file] or { file = file, requests = {} }
    self._floors[file] = floor
    -- Overlap a cold read with drawing the departure frame.
    beginRead(floor)
    return floor
end

function FloorPreparation:advance(floor, departing)
    local budget = ARRIVAL_SECONDS
    if departing then
        budget = floor.requested and PREPARED_DEPARTURE_SECONDS or COLD_DEPARTURE_SECONDS
    end
    local deadline = perfCounter() + budget
    local data = assert(loadTerrain(self._builder, floor, true))
    if not floor.requested then
        -- Only the actual actor constructor resolves a texture. A speculative
        -- hint may differ from an inherited or overridden texture.
        requestActorTextures(floor, data)
    end
    if floor.tilemap == nil then
        floor.tilemap = MapBuilder.GenerateTilemap(data.layers, data.layerOrder, data.width, data.height)
    end
    if floor.build == nil then
        floor.build = MapBuilder.CreateActorBatch(data)
    end
    local actors = floor.build(deadline)
    if actors ~= nil then
        return { file = floor.file, data = data, tilemap = floor.tilemap, actors = actors }
    end
    return nil
end

return class(FloorPreparation)
