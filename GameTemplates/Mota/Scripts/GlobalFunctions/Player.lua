local Engine
local function loadEngine()
    if Engine == nil then
        Engine = require("Engine")
    end
    return Engine
end

local GlobalCore
local function loadGlobalCore()
    if GlobalCore == nil then
        GlobalCore = require("GlobalCore")
    end
    return GlobalCore
end

local Context
local function loadContext()
    if Context == nil then
        Context = require("GlobalFunctions.Context")
    end
    return Context
end

local Effects
local function loadEffects()
    if Effects == nil then
        Effects = require("Source.Gameplay.Effects")
    end
    return Effects
end

local PlayerClass
local function loadPlayerClass()
    if PlayerClass == nil then
        PlayerClass = require("Source.MapActors.Player")
    end
    return PlayerClass
end

local Player = {}

local function getPlayer()
    local GameMap = require("GlobalFunctions.GameMap")

    return GameMap.GetPlayer()
end

function Player.GetPlayerFrontPosition()
    local player = getPlayer()
    if player == nil then
        return nil
    end
    local position = player:getMapCell()
    local direction = player.direction
    local x = position.x
    local y = position.y
    if direction == loadEngine().Direction.UP then
        y = y - 1
    elseif direction == loadEngine().Direction.LEFT then
        x = x - 1
    elseif direction == loadEngine().Direction.RIGHT then
        x = x + 1
    else
        y = y + 1
    end
    ---@cast x integer
    ---@cast y integer
    return sf.Vector2i.new(x, y)
end

function Player.AddItem(itemID, count)
    count = count == nil and 1 or count
    local player = getPlayer()
    if player ~= nil then
        player:addItem(itemID, count)
    end
end

function Player.RemoveItem(itemID, count)
    count = count == nil and 1 or count
    local player = getPlayer()
    if player ~= nil and player:removeItem(itemID, count) then
        return 0
    end
    return 1
end

function Player.HasItem(itemID)
    local player = getPlayer()
    return bool(player) and player:hasItem(itemID)
end

function Player.GetItemCount(itemID)
    local player = getPlayer()
    return player ~= nil and player:getItemCount(itemID) or 0
end

function Player.AddEquip(equipID, count)
    count = count == nil and 1 or count
    local player = getPlayer()
    if player ~= nil then
        player:addEquip(equipID, count)
    end
end

function Player.RemoveEquip(equipID, count)
    count = count == nil and 1 or count
    local player = getPlayer()
    if player ~= nil and player:removeEquip(equipID, count) then
        return 0
    end
    return 1
end

function Player.HasEquip(equipID)
    local player = getPlayer()
    return bool(player) and player:hasEquip(equipID)
end

function Player.EquipItem(equipID)
    local player = getPlayer()
    if player ~= nil then
        player:equip(equipID)
    end
end

function Player.UnequipSlot(slotID)
    local player = getPlayer()
    if player ~= nil then
        player:unequip(slotID)
    end
end

function Player.GetEquipInSlot(slotID)
    local player = getPlayer()
    return player ~= nil and player:getEquipInfo(slotID) or ""
end

function Player.GetPlayerAttr(attrName)
    local player = getPlayer()
    if player == nil then
        return nil
    end
    if player.attributes:getAttributeSchema(attrName) ~= nil then
        return player.attributes[attrName]
    end
    return player[attrName]
end

function Player.SetPlayerAttr(attrName, value)
    local player = getPlayer()
    if player == nil then
        return
    end
    local schema = player.attributes:getAttributeSchema(attrName)
    if schema ~= nil then
        if schema.type == "int" or schema.type == "float" then
            player:setAttr(attrName, value)
        else
            player.attributes[attrName] = value
        end
    else
        player[attrName] = value
    end
end

function Player.GetPlayerAttrRef(attrName)
    local player = getPlayer()
    if player == nil then
        return nil
    end
    local NodeUtils = require("GlobalFunctions.Utils")

    if player.attributes:getAttributeSchema(attrName) ~= nil then
        return NodeUtils.GetAttrRef(player.attributes, attrName)
    end
    return NodeUtils.GetAttrRef(player, attrName)
end

function Player.HealPlayer(amount)
    amount = amount == nil and 1 or amount
    local player = getPlayer()
    if player ~= nil then
        loadEffects()
            .ApplyInstantModifier(player, "Blueprint.Heal", "HP", loadGlobalCore().GameplayModifier.OPERATION_ADD, amount)
    end
end

function Player.DamagePlayer(amount)
    amount = amount == nil and 1 or amount
    local player = getPlayer()
    if player ~= nil then
        loadEffects()
            .ApplyInstantModifier(player, "Blueprint.Damage", "HP", loadGlobalCore().GameplayModifier.OPERATION_ADD, -amount)
    end
end

function Player.AddHP(amount)
    amount = amount == nil and 1 or amount
    local player = getPlayer()
    if player ~= nil then
        loadEffects()
            .ApplyInstantModifier(player, "Blueprint.AddHP", "HP", loadGlobalCore().GameplayModifier.OPERATION_ADD, amount)
    end
end

function Player.AddGold(amount)
    amount = amount == nil and 1 or amount
    local player = getPlayer()
    if player ~= nil then
        loadEffects()
            .ApplyInstantModifier(player, "Blueprint.AddGold", "GOLD", loadGlobalCore().GameplayModifier.OPERATION_ADD, amount)
    end
end

function Player.AddATK(amount)
    amount = amount == nil and 1 or amount
    local player = getPlayer()
    if player ~= nil then
        loadEffects()
            .ApplyInstantModifier(player, "Blueprint.AddATK", "ATK", loadGlobalCore().GameplayModifier.OPERATION_ADD, amount)
    end
end

function Player.AddDEF(amount)
    amount = amount == nil and 1 or amount
    local player = getPlayer()
    if player ~= nil then
        loadEffects()
            .ApplyInstantModifier(player, "Blueprint.AddDEF", "DEF", loadGlobalCore().GameplayModifier.OPERATION_ADD, amount)
    end
end

function Player.AddEXP(amount)
    amount = amount == nil and 1 or amount
    local player = getPlayer()
    if player ~= nil then
        loadEffects()
            .ApplyInstantModifier(player, "Blueprint.AddEXP", "EXP", loadGlobalCore().GameplayModifier.OPERATION_ADD, amount)
    end
end

function Player.MeetPlayer(actors)
    return loadPlayerClass().MeetPlayer(actors, getPlayer())
end

function Player.AddPlayerByClass(playerClass, mapPath, position)
    playerClass = playerClass == nil and "" or playerClass
    mapPath = mapPath == nil and "" or mapPath
    loadContext().RequireGameInstance():addPlayerByClass(playerClass, mapPath, position)
end

function Player.SetPlayerByClass(playerClass)
    playerClass = playerClass == nil and "" or playerClass
    loadContext().RequireGameInstance():setPlayerByClass(playerClass)
    loadContext().RequireSceneMap():applyPrimaryPlayer()
end

function Player.RemovePlayerByClass(playerClass)
    playerClass = playerClass == nil and "" or playerClass
    loadContext().RequireGameInstance():removePlayerByClass(playerClass)
end

return Player
