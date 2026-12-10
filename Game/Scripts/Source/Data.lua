local GeneralDataKey = require("Enums.GeneralDataKey")
local BlueprintRuntime = require("Source.BlueprintRuntime")
local GlobalData = require("Global.Data")
local Validation = require("Global.Data.Validation")
local GeneralDataTypes = require("Source.Configs.GeneralDataTypes")

local requireNamedValue = Validation.RequireNamedValue

---@class (partial) Source.Data
local Data = { InitializeRuntime = BlueprintRuntime.Initialize }

---@param name string
---@return table<string, table<string, Global.Data.GeneralValue>>
local function generalMembers(name)
    local data = GlobalData.GetGeneralData(name)
    local members = requireNamedValue(data, "members", "General data members not found: " .. tostring(name))
    ---@cast members table<string, table<string, Global.Data.GeneralValue>>
    return members
end

function Data.CreateGeneralAttributeSet(typeName, memberID)
    local member = requireNamedValue(
        generalMembers(typeName), memberID,
        "General data member not found: " .. tostring(typeName) .. "." .. tostring(memberID)
    )
    return GeneralDataTypes.Create(typeName, memberID, member)
end

function Data.GetGeneralClassData(key)
    return requireNamedValue(
        generalMembers(GeneralDataKey.Class), key, "General class data not found: " .. tostring(key)
    )
end

function Data.GetGeneralEnemyData(key)
    return requireNamedValue(
        generalMembers(GeneralDataKey.Enemy), key, "General enemy data not found: " .. tostring(key)
    )
end

function Data.GetGeneralPlayerData(key)
    return requireNamedValue(
        generalMembers(GeneralDataKey.Player), key, "General player data not found: " .. tostring(key)
    )
end

function Data.GetAllGeneralEquipData()
    return generalMembers(GeneralDataKey.Equip)
end

function Data.GetGeneralEquipData(key)
    return requireNamedValue(
        generalMembers(GeneralDataKey.Equip), key, "General equip data not found: " .. tostring(key)
    )
end

function Data.GetAllGeneralItemData()
    return generalMembers(GeneralDataKey.Item)
end

function Data.GetGeneralItemData(key)
    return requireNamedValue(generalMembers(GeneralDataKey.Item), key, "General item data not found: " .. tostring(key))
end

function Data.GetGeneralSpecialData(key)
    return requireNamedValue(
        generalMembers(GeneralDataKey.Special), key, "General special data not found: " .. tostring(key)
    )
end

function Data.GetGeneralStateData(key)
    return requireNamedValue(
        generalMembers(GeneralDataKey.State), key, "General state data not found: " .. tostring(key)
    )
end

return Data
