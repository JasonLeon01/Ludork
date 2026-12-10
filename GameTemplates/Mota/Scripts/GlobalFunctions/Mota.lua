local Context
local function loadContext()
    if Context == nil then
        Context = require("GlobalFunctions.Context")
    end
    return Context
end

local LocaleCore
local function loadLocaleCore()
    if LocaleCore == nil then
        LocaleCore = require("Source.Locale.Core")
    end
    return LocaleCore
end

local Mota = {}

local function teleportResult(scene, succeeded)
    if succeeded then
        return 0
    end
    scene:addCommonTip(loadLocaleCore().ApplyStringLocaleFormat("FLY_FAIL"))
    return 1
end

function Mota.OpenMonsterBook()
    loadContext().RequireSceneMap():showEnemyBook()
end

function Mota.OpenFloorTeleporter()
    loadContext().RequireSceneMap():showFloorTeleporter()
end

function Mota.GetCurrentRegion()
    return loadContext().RequireGameInstance():getCurrentRegion()
end

function Mota.SetCurrentRegion(region)
    loadContext().RequireGameInstance():setCurrentRegion(region)
end

function Mota.CenterSymmetricTeleport()
    local scene = loadContext().RequireSceneMap()
    return teleportResult(scene, scene:tryCenterSymmetricTeleport())
end

function Mota.GoUpstairsSamePos()
    local scene = loadContext().RequireSceneMap()
    return teleportResult(scene, scene:tryAdjacentFloorSamePos(1))
end

function Mota.GoDownstairsSamePos()
    local scene = loadContext().RequireSceneMap()
    return teleportResult(scene, scene:tryAdjacentFloorSamePos(-1))
end

function Mota.RecordTelepoint(mapPath, x, y, tag)
    mapPath = mapPath == nil and "" or mapPath
    x = x == nil and 0 or x
    y = y == nil and 0 or y
    tag = tag == nil and "" or tag
    loadContext().RequireGameInstance():recordTelepoint(mapPath, sf.Vector2u.new(x, y), tag)
end

function Mota.OpenPlayerName()
    return loadContext().RequireSceneMap():openPlayerName()
end

function Mota.OpenShop(items, canSell, actor)
    items = copy(items or {})
    if canSell == nil then
        canSell = true
    end
    if actor == nil then
        local Engine = require("Engine")

        local owner = loadContext().GetGraphOwner(Mota.OpenShop)
        if Class.isInstance(owner, Engine.Actor) then
            ---@cast owner Engine.Actor
            actor = owner
        end
    end
    return loadContext().RequireSceneMap():openShop(items, canSell, actor)
end

function Mota.OpenAttrShop(actor, shopName, shopDescription, abilities, price, priceIncrement, moneyName)
    shopName = shopName == nil and "" or shopName
    shopDescription = shopDescription == nil and "" or shopDescription
    abilities = copy(abilities or {})
    price = price == nil and 0 or price
    priceIncrement = priceIncrement == nil and 1 or priceIncrement
    moneyName = moneyName == nil and "GOLD" or moneyName
    local scene = loadContext().RequireSceneMap()
    local Utils = require("GlobalFunctions.Utils")

    local priceRef
    if Utils.IsNodeReference(price) then
        priceRef = price
    elseif Class.isInstance(price, "string") and bool(price) then
        priceRef = Utils.GetGameVariableRef(price, 0)
    else
        local priceValue = not bool(price) and 0 or price
        priceRef = Utils.CreateLocalRef({
            price = priceValue,
        }, "price", priceValue)
    end
    return scene:openAttrShop(actor, shopName, shopDescription, abilities, priceRef, priceIncrement, moneyName)
end

function Mota.OpenAttrShopByTag(actorTag, shopName, shopDescription, abilities, price, priceIncrement, moneyName)
    actorTag = actorTag == nil and "" or actorTag
    local scene = loadContext().RequireSceneMap()
    local actor = bool(actorTag) and scene:getGameMap():getActorByTag(actorTag) or nil
    return Mota.OpenAttrShop(actor, shopName, shopDescription, abilities, price, priceIncrement, moneyName)
end

function Mota.ShowTutorial(key)
    local Tutorial = require("Source.Tutorial")

    return Tutorial.Show(key)
end

function Mota.GameOver()
    local GlobalCore = require("GlobalCore")
    ---@type { new: fun(): GlobalCore.SceneBase }
    local GameOverScene = require("Source.Scenes.SceneGameOver")

    GlobalCore.SceneManager.setScene(GameOverScene.new())
end

return Mota
