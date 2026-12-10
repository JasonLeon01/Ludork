local Engine = require("Engine")
local EventKey = require("Enums.EventKey")
local MapGameInstance = require("Source.MapGameInstance")
local GameInstanceShops = require("Source.Utils.GameInstance.Shops")
local MapPath = require("Global.Utils.MapPath")

---@class (partial) Source.GameInstance.GameInstance
local GameInstance = { EnableShopRecord = true }

function GameInstance:init(skipDefaultPlayer)
    MapGameInstance.init(self, skipDefaultPlayer)
    self._cachedNewItem = {}
    self._cachedTelepoints = {}
    self._shops = {}
    self._triggeredTutorials = list()
end

local function savedVector2u(position)
    local x = position[1]
    local y = position[2]
    ---@cast x integer
    ---@cast y integer
    local result = sf.Vector2u.new(x, y)
    ---@cast result sf.Vector2u
    return result
end

local function appendUniqueTelepoint(points, position, tag)
    assert(Class.isInstance(tag, "string"), "Telepoint tag must be a string")
    for _, point in ipairs(points) do
        if point.position.x == position.x and point.position.y == position.y then
            return
        end
    end
    points[#points + 1] = { position = position:copy(), tag = tag }
end

local function normaliseTelepoints(telepoints)
    local result = {}
    for mapPath, points in pairs(telepoints) do
        local bucket = {}
        result[MapPath.Normalise(mapPath)] = bucket
        for _, point in ipairs(points) do
            appendUniqueTelepoint(bucket, savedVector2u(point.position), point.tag)
        end
    end
    return result
end

local function serialiseTelepoints(telepoints)
    local result = {}
    for mapPath, points in pairs(telepoints) do
        local serialisedPoints = {}
        for _, point in ipairs(points) do
            serialisedPoints[#serialisedPoints + 1] = { position = { point.position.x, point.position.y }, tag = point.tag }
        end
        if bool(serialisedPoints) then
            result[mapPath] = serialisedPoints
        end
    end
    return result
end

local function normaliseObtainedItems(obtainedItems)
    local result = {}
    for itemID, obtained in pairs(obtainedItems) do
        if obtained then
            result[itemID] = true
        end
    end
    return result
end

local function normaliseTriggeredTutorials(triggeredTutorials)
    ---@type list<string>
    local result = list()
    if triggeredTutorials == nil then
        return result
    end
    assert(Class.isInstance(triggeredTutorials, "table"), "triggeredTutorials must be an array")
    local count = 0
    for index in pairs(triggeredTutorials) do
        if index ~= "n" then
            assert(
                Class.isInstance(index, "number") and math.type(index) == "integer" and index >= 1,
                "triggeredTutorials must be an array"
            )
            count = count + 1
        end
    end
    local length = rawget(triggeredTutorials, "n")
    if length ~= nil then
        assert(
            Class.isInstance(length, "number") and math.type(length) == "integer" and length == count,
            "triggeredTutorials must be a dense array"
        )
    end
    for index = 1, count do
        local key = triggeredTutorials[index]
        assert(Class.isInstance(key, "string") and bool(key), "Tutorial key must be a non-empty string")
        if not result:contains(key) then
            result:append(key)
        end
    end
    return result
end

function GameInstance:asDict(includeScreenshot)
    local data = MapGameInstance.asDict(self, includeScreenshot)
    ---@cast data Source.GameInstance.SaveData
    data.obtainedItems = deepcopy(self._cachedNewItem)
    data.telepoints = serialiseTelepoints(self._cachedTelepoints)
    local shops = list(deepcopy(self._shops)):toTable()
    ---@cast shops Source.GameInstance.ShopRecord[]
    data.shops = shops
    local tutorials = self._triggeredTutorials:toTable()
    ---@cast tutorials string[]
    data.triggeredTutorials = tutorials
    return data
end

function GameInstance:restoreFromData(data)
    MapGameInstance.restoreFromData(self, data)
    self._cachedNewItem = normaliseObtainedItems(data.obtainedItems)
    self._cachedTelepoints = normaliseTelepoints(data.telepoints)
    self._shops = GameInstanceShops.Decode(data.shops)
    self._triggeredTutorials = normaliseTriggeredTutorials(data.triggeredTutorials)
end

function GameInstance:getVisitedMapPaths()
    return table.orderedStringKeys(self._cachedTelepoints)
end

function GameInstance:recordTelepoint(mapPath, position, tag)
    mapPath = MapPath.Normalise(mapPath)
    local points = self._cachedTelepoints[mapPath] or {}
    self._cachedTelepoints[mapPath] = points
    appendUniqueTelepoint(points, position, tag)
end

function GameInstance:getTelepointsForMap(mapKey)
    local target = MapPath.WithoutExtension(mapKey)
    for _, mapPath in ipairs(table.orderedStringKeys(self._cachedTelepoints)) do
        if MapPath.WithoutExtension(mapPath) == target then
            return deepcopy(self._cachedTelepoints[mapPath])
        end
    end
    return {}
end

function GameInstance:getTelepoints(mapPath)
    return self._cachedTelepoints[MapPath.Normalise(mapPath)] or {}
end

function GameInstance:getShops()
    return deepcopy(self._shops)
end

function GameInstance:recordShop(mapPath, mapTag)
    if not GameInstance.EnableShopRecord then
        return false
    end
    local changed = GameInstanceShops.Append(self._shops, mapPath, mapTag)
    if changed then
        Engine.publish(EventKey.ShopRecordsChanged, { instance = self })
    end
    return changed
end

function GameInstance:removeShop(mapPath, mapTag)
    local changed = GameInstanceShops.Remove(self._shops, mapPath, mapTag)
    if changed then
        Engine.publish(EventKey.ShopRecordsChanged, { instance = self })
    end
    return changed
end

function GameInstance:getCachedNewItem(itemID)
    return self._cachedNewItem[itemID] == true
end

function GameInstance:setCachedNewItem(itemID)
    self._cachedNewItem[itemID] = true
end

function GameInstance:hasTriggeredTutorial(key)
    return self._triggeredTutorials:contains(key)
end

function GameInstance:recordTriggeredTutorial(key)
    assert(Class.isInstance(key, "string") and bool(key), "Tutorial key must be a non-empty string")
    if not self._triggeredTutorials:contains(key) then
        self._triggeredTutorials:append(key)
    end
end

return class(GameInstance, MapGameInstance)
