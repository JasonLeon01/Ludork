local MapPath = require("Global.Utils.MapPath")
local ChildActors = require("Source.Utils.GameInstance.ChildActors")

local GameInstanceWorldPersistence = {}

---@param self Source.GameInstance.GameInstance
function GameInstanceWorldPersistence.GetAddedActors(self, mapPath)
    return self._cachedAddedActors[MapPath.Normalise(mapPath)] or {}
end

---@param self Source.GameInstance.GameInstance
function GameInstanceWorldPersistence.RecordAddedActorPosition(self, mapPath, actor, actorPosition)
    mapPath = MapPath.Normalise(mapPath)
    local actorTag = actor:getMapTag()
    if not bool(actorTag) then
        return
    end
    for _, record in ipairs(self._cachedAddedActors[mapPath] or {}) do
        if record.tag == actorTag then
            self:recordActorPosition(mapPath, actor, actorPosition)
            return
        end
    end
end

---@param self Source.GameInstance.GameInstance
function GameInstanceWorldPersistence.RecordActorPosition(self, mapPath, actor, actorPosition)
    if ChildActors.IsPlayerChild(actor) then
        return
    end
    mapPath = MapPath.Normalise(mapPath)
    local actorTag = actor:getMapTag()
    if not bool(actorTag) then
        return
    end
    if actorPosition == nil then
        actorPosition = actor:getMapCell()
    end
    self._cachedActorPositions[mapPath] = self._cachedActorPositions[mapPath] or {}
    self._cachedActorPositions[mapPath][actorTag] = actorPosition:copy()
end

---@param self Source.GameInstance.GameInstance
function GameInstanceWorldPersistence.GetActorPositions(self, mapPath)
    return self._cachedActorPositions[MapPath.Normalise(mapPath)] or {}
end

---@param self Source.GameInstance.GameInstance
function GameInstanceWorldPersistence.RecordWorldMovedActor(
    self, worldPath, actor, definitionRegion, currentRegion, layerName, actorPosition
)
    if actor:getParent() ~= nil then
        return
    end
    assert(bool(layerName), "Moved world Actor layer must be a non-empty string")
    worldPath = MapPath.Normalise(worldPath)
    definitionRegion = MapPath.Normalise(definitionRegion)
    currentRegion = MapPath.Normalise(currentRegion)
    assert(bool(definitionRegion), "Moved world Actor definition region must be a non-empty map path")
    local actorTag = actor:getMapTag()
    if not bool(actorTag) then
        return
    end
    if currentRegion == definitionRegion then
        self:recordActorPosition(worldPath, actor, actorPosition)
        self:removeWorldMovedActor(worldPath, actorTag)
        return
    end
    if actorPosition == nil then
        actorPosition = actor:getMapCell()
    end
    local records = self._cachedWorldMovedActors[worldPath] or {}
    self._cachedWorldMovedActors[worldPath] = records
    for _, record in ipairs(records) do
        if record.tag == actorTag then
            assert(
                record.definitionRegion == definitionRegion, "Moved world Actor definition region changed: " .. actorTag
            )
            if record.currentRegion == currentRegion and record.layer == layerName
                and record.position.x == actorPosition.x and record.position.y == actorPosition.y then
                return
            end
            record.currentRegion = currentRegion
            record.layer = layerName
            record.position = actorPosition:copy()
            return
        end
    end
    local actorRecord = self:_buildWorldMovedActorRecord(
        actor, definitionRegion, currentRegion, layerName, actorPosition
    )
    assert(actorRecord ~= nil, "Authored world Actor cannot be reconstructed from its class: " .. actorTag)
    records[#records + 1] = actorRecord
end

---@param self Source.GameInstance.GameInstance
function GameInstanceWorldPersistence.RemoveWorldMovedActor(self, worldPath, actorTag)
    worldPath = MapPath.Normalise(worldPath)
    local records = self._cachedWorldMovedActors[worldPath]
    ---@cast records Source.GameInstance.WorldMovedActorRecord[] | nil
    if records == nil then
        return
    end
    for index, record in ipairs(records) do
        if record.tag == actorTag then
            table.remove(records, index)
            if not bool(records) then
                self._cachedWorldMovedActors[worldPath] = nil
            end
            return
        end
    end
end

---@param self Source.GameInstance.GameInstance
function GameInstanceWorldPersistence.GetWorldMovedActors(self, worldPath)
    return self._cachedWorldMovedActors[MapPath.Normalise(worldPath)] or {}
end

function GameInstanceWorldPersistence.ValidateWorldActorRecordTags(addedActors, worldMovedActors)
    for worldPath, movedActors in pairs(worldMovedActors) do
        local addedTags = {}
        for _, record in ipairs(addedActors[worldPath] or {}) do
            addedTags[record.tag] = true
        end
        for _, record in ipairs(movedActors) do
            assert(
                not addedTags[record.tag],
                "Duplicate world Actor MapTag across addedActors and worldMovedActors in " .. worldPath
                    .. ": " .. record.tag
            )
        end
    end
end

---@param self Source.GameInstance.GameInstance
---@return boolean mapRecord
function GameInstanceWorldPersistence.RecordDestroyedActorTag(self, mapPath, actorTag)
    if not bool(actorTag) or ChildActors.RecordDestroyed(self:getPlayer(), actorTag) then
        return false
    end
    mapPath = MapPath.Normalise(mapPath)
    local records = self._cachedDestroyedActors[mapPath] or {}
    self._cachedDestroyedActors[mapPath] = records
    if not table.contains(records, actorTag) then
        records[#records + 1] = actorTag
    end
    self:removeWorldMovedActor(mapPath, actorTag)
    return true
end

---@param self Source.GameInstance.GameInstance
function GameInstanceWorldPersistence.RecordDestroyedActor(self, mapPath, actor)
    if ChildActors.IsPlayerChild(actor) then
        ChildActors.RecordDestroyed(actor, actor:getMapTag())
        return
    end
    self:recordDestroyedActorTag(mapPath, actor:getMapTag())
end

---@param self Source.GameInstance.GameInstance
function GameInstanceWorldPersistence.GetDestroyedActors(self, mapPath)
    return self._cachedDestroyedActors[MapPath.Normalise(mapPath)] or {}
end

return GameInstanceWorldPersistence
