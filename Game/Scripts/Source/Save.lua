local Engine = require("Engine")
local Logging = require("Global.Utils.Logging")

local ResourceFileConstants = Engine.ResourceFileConstants

local Save = {}
---@type Engine.SaveWriteRequest | nil
local autoSave
local SAVE_FILE_EXTENSION = PLATFORM ~= "web" and bool(SAVE_AS_LDC) and ResourceFileConstants.ENCRYPTED_DATA_EXTENSION
    or ResourceFileConstants.DATA_EXTENSION

local function assertConfiguredSavePath(filePath)
    local _, fileExtension = os.path.splitext(filePath)
    assert(
        fileExtension:lower() == SAVE_FILE_EXTENSION,
        "Save file extension must match SAVE_AS_LDC (" .. SAVE_FILE_EXTENSION .. ")"
    )
end

function Save.SaveGame(filePath, instance)
    assertConfiguredSavePath(filePath)
    Engine.SaveWriteRequest.write(filePath, instance:asDict())
    autoSave = nil
    Logging.info("Saved game to %s", filePath)
end

function Save.BeginLoadGame(filePath)
    assertConfiguredSavePath(filePath)
    return Engine.SaveReadRequest.begin(filePath)
end

---@param data     table | nil
---@param filePath string
local function restoreGame(data, filePath)
    if data == nil then
        return nil
    end
    local GameInstance = require("Source.GameInstance")

    ---@cast data Source.GameInstance.SaveData
    local instance = GameInstance.FromDict(data)
    Logging.info("Loaded game from %s", filePath)
    return instance
end

function Save.LoadGame(filePath)
    return restoreGame(Save.BeginLoadGame(filePath):wait(), filePath)
end

function Save.FinishLoadGame(request, filePath)
    local ok, instance = pcall(function ()
        return restoreGame(request:getResult(), filePath)
    end)
    if not ok then
        Logging.warning("Unable to load save %s: %s", filePath, tostring(instance))
        return nil
    end
    return instance
end

local function slotPrefix()
    return Engine.getSavePath() .. "/Save_"
end

function Save.GetSavePath(slot)
    return slotPrefix() .. tostring(slot or 1) .. SAVE_FILE_EXTENSION
end

function Save.BeginSlotScan(maxSlots)
    local scan = Engine.SavePreviewReader.new()
    scan:requestScan(slotPrefix(), SAVE_FILE_EXTENSION, maxSlots)
    return scan
end

---@param maxSlots integer
local function scanSlots(maxSlots)
    local scan = Save.BeginSlotScan(maxSlots)
    scan:waitScan()
    assert(scan:getScanError() == "", scan:getScanError())
    return scan
end

function Save.FindLatestSlot(maxSlots)
    local slot = scanSlots(maxSlots):getLatestSlot()
    return slot > 0 and slot or nil
end

function Save.FindNextEmptySlot(maxSlots)
    return scanSlots(maxSlots):getNextSlot()
end

function Save.PeekAutoSave()
    return autoSave
end

function Save.AcknowledgeAutoSave(request)
    if request == autoSave then
        autoSave = nil
    end
end

function Save.BeginAutoSave(maxSlots, instance, screenImage)
    local request = Engine.SaveWriteRequest.beginAuto(
        slotPrefix(), SAVE_FILE_EXTENSION, maxSlots, instance:asDict(false), screenImage
    )
    instance:trackSaveScreenshot(request)
    autoSave = request
    return request
end

function Save.BeginSaveSlot(slot, instance, screenImage)
    local request = Engine.SaveWriteRequest.begin(Save.GetSavePath(slot), instance:asDict(false), screenImage)
    autoSave = nil
    instance:trackSaveScreenshot(request)
    return request
end

function Save.SaveSlot(slot, instance, screenImage)
    Save.BeginSaveSlot(slot, instance, screenImage):wait()
    Logging.info("Saved game to %s", Save.GetSavePath(slot))
end

return Save
