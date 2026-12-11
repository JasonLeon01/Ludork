local Engine = require("Engine")
local Item = require("Enums.GeneralData.Item")
local State = require("Enums.GeneralData.State")
local Data = require("Source.Data")
local EventKey = require("Enums.EventKey")
local MotaEventKey = require("Enums.MotaEventKey")
local PlayerChangeKind = require("Enums.PlayerChangeKind")
local GeneralDataTypes = require("Source.Configs.GeneralDataTypes")
local Effects = require("Source.Gameplay.Effects")
local LocaleCore = require("Source.Locale.Core")
local NumberFormat = require("Source.Utils.NumberFormat")
local IconTexture = require("Internal.UIBase.IconTexture")
local PlayerStateRowController = require("Source.Windows.HUDPlayerAttr.PlayerStateRow.Controller")
local Ui = require("Internal.UIBase.Ui")
local View = require("Internal.UI.PlayerAttrHUD")
local GameplayConstants = require("Source.Configs.GameplayConstants")

---@type fun(value: string): string
local LOC = LocaleCore.ApplyStringLocaleFormat
local Canvas = Engine.Canvas
local ToShortNumber = NumberFormat.ToShortNumber
local createStateSignature = tuple
local createSignature = tuple
---@cast createStateSignature fun(values: string[]): tuple<string>
---@cast createSignature fun(...: any): tuple<any>

---@type Source.Windows.PlayerAttrHUD.ShortcutDefinition[]
local SHORTCUTS = {
    { action = "enemyBook", items = { Item.EnemyBook } }, { action = "floorTeleporter", items = { Item.Teleport } },
    { action = "shopRecords", icon = "/Game/Assets/System/shop.png" }
}

local SHORTCUT_SIZE = 32
local SHORTCUT_TOUCH_PADDING = 4
local JOYSTICK_COMPACT_OFFSETS = {
    HpBar = 8,
    HpValue = 8,
    AtkLabel = 10,
    AtkValue = 10,
    AtkDebuff = 10,
    DefLabel = 20,
    DefValue = 20,
    DefDebuff = 20,
    ExpLabel = 60,
    ExpValue = 60,
    GoldLabel = 72,
    GoldValue = 72,
    KeyIcon = 112,
    ItemCounts = 112,
    Shortcuts = 112
}

---@param controls    Internal.UIBase.GeneratedControls.PlayerAttrHUD
---@param joystickTop number
local function reserveJoystickSpace(controls, joystickTop)
    local content = controls.HUDContent
    local availableHeight = joystickTop - content:getPosition().y - SHORTCUT_TOUCH_PADDING
    local shortcutBottom = controls.Shortcuts:getPosition().y + SHORTCUT_SIZE + SHORTCUT_TOUCH_PADDING
    local overflow = shortcutBottom - availableHeight
    if overflow <= 0 then
        return
    end
    local maxShift = JOYSTICK_COMPACT_OFFSETS.Shortcuts
    local fraction = math.min(1, overflow / maxShift)
    for name, offset in pairs(JOYSTICK_COMPACT_OFFSETS) do
        local control = controls[name]
        local position = control:getPosition()
        control:setPosition(sf.Vector2f.new(position.x, position.y - offset * fraction))
    end
    if overflow > maxShift then
        local scale = math.max(0, availableHeight) / (shortcutBottom - maxShift)
        content:setScale(content:getScale() * scale)
    end
end

local function getStateSignature(states)
    ---@type string[]
    local stateIDs = {}
    for index, state in ipairs(states) do
        stateIDs[index] = state.ID
    end
    return createStateSignature(stateIDs)
end

local function getStateDisplaySignature(states, language)
    ---@type string[]
    local values = { language }
    for _, state in ipairs(states) do
        local stateData = Data.GetGeneralStateData(state.ID)
        values[#values + 1] = state.ID
        values[#values + 1] = state.icon or stateData.icon or ""
        values[#values + 1] = state.name or ""
    end
    return createStateSignature(values)
end

local function stateSignatureMatches(currentSignature, rowCount, signature)
    return currentSignature == signature and rowCount == #signature
end

---@class Source.Windows.PlayerAttrHUD.Controller
local Controller = {}

Controller.refreshEvents = { EventKey.LocaleChanged, MotaEventKey.AbilitySystemChanged, MotaEventKey.PlayerChanged }

function Controller:init(inst, openMenuCallback, shortcutCallbacks)
    self._inst = inst
    self._player = inst:getPlayer()
    self._openMenuCallback = openMenuCallback
    self._shortcutCallbacks = shortcutCallbacks or {}
    self._shortcutSignature = nil
    self._avatarTexture = nil
    self._avatarRect = nil
    self._avatarOffset = 0
    self._stateSignature = nil
    self._stateDisplaySignature = nil
    self._language = ""
    self._headerSignature = nil
    self._combatSignature = nil
    self._hpSignature = nil
    self._statSignature = nil
    self._stackSignature = nil
    self._progressSignature = nil
    self._keySignature = nil
    self:_initialiseAvatar(self:getPlayer())
    self._states = self:createCollection(self.ui.controls["StateHost"], PlayerStateRowController)
end

function Controller:setInstance(inst)
    self._inst = inst
    self._player = inst:getPlayer()
    self:refreshShortcuts()
    self:refresh()
end

---@param payload Source.Configs.EventChangePayload | { language: string } | nil
function Controller:refreshFromEvent(payload)
    if payload ~= nil and payload.owner ~= nil and payload.owner ~= self:getPlayer() then
        return
    end
    super(Controller, self).refreshFromEvent(payload)
end

function Controller:onViewUpdate(payload)
    if payload ~= nil and payload.kind == PlayerChangeKind.Inventory then
        self:refreshShortcuts()
    end
end

function Controller:getPlayer()
    return self._player
end

function Controller:openShortcut(action)
    local callback = self._shortcutCallbacks[action]
    if callback ~= nil then
        callback()
    end
end

function Controller:_onShopRecordsChanged(payload)
    if payload.instance ~= self._inst then
        return
    end
    self:refreshShortcuts()
end

function Controller:refreshShortcuts()
    ---@type Source.Windows.PlayerAttrHUD.ShortcutDefinition[]
    local shortcuts = {}
    ---@type string[]
    local actions = {}
    for _, definition in ipairs(SHORTCUTS) do
        local available = false
        if definition.items ~= nil then
            for _, itemID in ipairs(definition.items) do
                if self:getPlayer():hasItem(itemID) then
                    available = true
                    break
                end
            end
        else
            available = #self._inst:getShops() > 0
        end
        if available then
            shortcuts[#shortcuts + 1] = definition
            actions[#actions + 1] = definition.action
        end
    end
    local signature = table.concat(actions, ",")
    if self._shortcutSignature == signature then
        return
    end
    self._shortcutSignature = signature
    local box = self.ui.controls.Shortcuts
    box:setCount(0)
    box:setCount(#shortcuts)
    for index, definition in ipairs(shortcuts) do
        local button = box:get(index)
        assert(Class.isInstance(button, Engine.Button), "Shortcut template must be an Engine.Button")
        ---@cast button Engine.Button
        local icon = definition.icon
        if icon == nil then
            local itemID = assert(assert(definition.items)[1])
            local itemData = Data.GetGeneralItemData(itemID)
            icon = itemData.icon
        end
        button:setTexture(IconTexture.Load(icon), true)
        button:setCanReceiveFocus(false)
        if LUDORK_MOBILE or PLATFORM == "web" then
            -- Template reflow fits each source texture to the authored 32px cell.
            local touchScale = button:getLocalBounds().size / SHORTCUT_SIZE
            local touchSize = SHORTCUT_SIZE + 2 * SHORTCUT_TOUCH_PADDING
            button:setTouchHitBounds(
                Engine.ToFloatRect(
                    -SHORTCUT_TOUCH_PADDING * touchScale.x, -SHORTCUT_TOUCH_PADDING * touchScale.y,
                    touchSize * touchScale.x, touchSize * touchScale.y
                )
            )
        end
        ---@param controller Source.Windows.PlayerAttrHUD.Controller
        local function openShortcut(controller)
            controller:openShortcut(definition.action)
        end
        button:addClickCallback(self:bindCallback(openShortcut))
    end
    self.view:reflowControl("Shortcuts", Engine.ToVector2u(box:getSize()))
end

function Controller:openMenu()
    if self._openMenuCallback ~= nil then
        self._openMenuCallback()
    end
end

---@param player Source.MapActors.Player.Player
function Controller:_initialiseAvatar(player)
    local texture = player:getTexture()
    if texture == nil then
        return
    end
    local textureSize = texture:getSize()
    local frameWidth = math.max(1, math.floor(textureSize.x / Engine.Character.SPRITE_FRAME_COLUMNS))
    local frameHeight = math.max(1, math.floor(textureSize.y / Engine.Character.SPRITE_DIRECTION_ROWS))
    local frameSize = math.min(frameWidth, frameHeight)
    self._avatarTexture = texture
    local avatarRect = sf.IntRect.new(0, 0, frameWidth, frameHeight)
    ---@cast avatarRect sf.IntRect
    self._avatarRect = avatarRect
    local authoredSize = self.ui.controls["Avatar"]:getLocalBounds().size
    self._avatarOffset = math.max(0, frameSize - math.min(authoredSize.x, authoredSize.y))
end

function Controller:bind()
    self:subscribe(MotaEventKey.ShopRecordsChanged, self:bindCallback(Controller._onShopRecordsChanged))
    self:refreshShortcuts()
    if self._avatarTexture == nil then
        self:setProperty("Avatar", "visible", false)
        return
    end
    ---@cast self._avatarTexture sf.Texture
    ---@cast self._avatarRect sf.IntRect
    self.ui.controls["Avatar"]:setTexture(self._avatarTexture, true)
    self.ui.controls["Avatar"]:setTextureRect(self._avatarRect)
    self:setProperty("Avatar", "visible", true)
    self.ui.controls["Avatar"]:addClickCallback(self:bindCallback(Controller.openMenu))
end

---@param states    Source.Configs.GeneralDataTypes.StateAttributeSet[]
---@param signature tuple<string>
function Controller:_rebuildStateRows(states, signature)
    self._states:clear()
    self._stateDisplaySignature = nil
    self._stateSignature = signature
    for _ in ipairs(states) do
        self._states:add({ iconTexture = nil, name = "" })
    end
end

---@param states Source.Configs.GeneralDataTypes.StateAttributeSet[]
function Controller:_updateStateRows(states)
    local x = 0.0
    for index, state in ipairs(states) do
        local stateData = Data.GetGeneralStateData(state.ID)
        local iconPath = state.icon or stateData.icon or ""
        local texture = IconTexture.Load(iconPath)
        local row = assert(self._states.items[index])
        row.model.iconTexture = texture
        row.model.name = state.name
        local rowRoot = row:prepare()
        rowRoot:setPosition(sf.Vector2f.new(x, rowRoot:getPosition().y))
        x = x + row:getWidth()
    end
end

function Controller:refreshStates(language)
    local states = {}
    for _, stateID in ipairs(Effects.GetStateIDs(self:getPlayer())) do
        states[#states + 1] = GeneralDataTypes.Create("State", stateID, Data.GetGeneralStateData(stateID))
    end
    local signature = getStateSignature(states)
    local rebuild = not stateSignatureMatches(self._stateSignature, #self._states.items, signature)
    if rebuild then
        self:_rebuildStateRows(states, signature)
    end
    local displaySignature = getStateDisplaySignature(states, language or LocaleCore.GetLanguage())
    if not rebuild and self._stateDisplaySignature == displaySignature then
        return false
    end
    self._stateDisplaySignature = displaySignature
    if bool(states) then
        self:_updateStateRows(states)
    end
    return true
end

function Controller:refresh()
    local layoutDirty = false
    local language = LocaleCore.GetLanguage()
    local localeChanged = self._language ~= language
    local gameMap = self:getPlayer():getMap()
    local mapName = ""
    if gameMap ~= nil then
        ---@cast gameMap GameMap
        mapName = tostring(gameMap.mapName)
    end
    local playerName = self:getPlayer():getDisplayName()
    local headerSignature = createSignature(language, mapName, playerName)
    if self._headerSignature ~= headerSignature then
        self._headerSignature = headerSignature
        self._language = language
        self:setText("MapName", LOC(tostring(mapName)))
        self:setText(
            "PlayerName",
            Engine.TextLayout.fitPlainText(
                playerName, self.ui.controls["HUDContent"]:getSize().x, self.ui.controls["PlayerName"]
            )
        )
        self:setText("HpLabel", LOC("HP"))
        self:setText("AtkLabel", LOC("ATK"))
        self:setText("DefLabel", LOC("DEF"))
        self:setText("ExpLabel", LOC("EXP"))
        self:setText("GoldLabel", LOC("GOLD"))
        layoutDirty = true
    end

    local abilitySystem = self:getPlayer():getAbilitySystemComponent()
    local combatSignature = createSignature(self:getPlayer().attributes, abilitySystem:getRevision())
    local refreshStateRows = localeChanged
    if self._combatSignature ~= combatSignature then
        self._combatSignature = combatSignature
        refreshStateRows = true

        local hpSignature = createSignature(self:getPlayer().attributes.HP, self:getPlayer().attributes.MAXHP)
        if self._hpSignature ~= hpSignature then
            self._hpSignature = hpSignature
            self:setText(
                "HpValue",
                "#default#" .. tostring(ToShortNumber(self:getPlayer().attributes.HP)) .. "/#max#"
                    .. tostring(ToShortNumber(self:getPlayer().attributes.MAXHP)) .. "#default#"
            )
            self.ui.controls["HpBar"]:setProgress(
                self:getPlayer().attributes.MAXHP > 0 and self:getPlayer().attributes.HP
                        / self:getPlayer().attributes.MAXHP or 0.0
            )
            layoutDirty = true
        end

        local statSignature = createSignature(self:getPlayer().attributes.ATK, self:getPlayer().attributes.DEF)
        if self._statSignature ~= statSignature then
            self._statSignature = statSignature
            self:setText("AtkValue", tostring(ToShortNumber(self:getPlayer().attributes.ATK)))
            self:setText("DefValue", tostring(ToShortNumber(self:getPlayer().attributes.DEF)))
            layoutDirty = true
        end

        local weakStacks = abilitySystem:getActiveEffectStacks(GameplayConstants.STATE_PREFIX .. State.Weak)
        local poisonStacks = abilitySystem:getActiveEffectStacks(GameplayConstants.STATE_PREFIX .. State.Poisoned)
        local stackSignature = createSignature(weakStacks, poisonStacks)
        if self._stackSignature ~= stackSignature then
            self._stackSignature = stackSignature
            local debuffString = weakStacks > 0 and "(-" .. tostring(weakStacks) .. ")" or ""
            self:setText("AtkDebuff", debuffString)
            self:setText("DefDebuff", debuffString)
            self:setText("HpPoison", poisonStacks > 0 and "(" .. tostring(poisonStacks) .. ")" or "")
            layoutDirty = true
        end

        local progressSignature = createSignature(
            self:getPlayer().attributes.LEVEL, self:getPlayer().attributes.EXP, self:getPlayer().attributes.GOLD
        )
        if self._progressSignature ~= progressSignature then
            self._progressSignature = progressSignature
            self:setText("Level", "Lv. " .. tostring(self:getPlayer().attributes.LEVEL))
            self:setText("ExpValue", tostring(ToShortNumber(self:getPlayer().attributes.EXP)))
            self:setText("GoldValue", tostring(ToShortNumber(self:getPlayer().attributes.GOLD)))
            layoutDirty = true
        end
    end

    local keyYCount = self:getPlayer():getItemCount(Item.KEY_Y)
    local keyBCount = self:getPlayer():getItemCount(Item.KEY_B)
    local keyRCount = self:getPlayer():getItemCount(Item.KEY_R)
    local keySignature = createSignature(keyYCount, keyBCount, keyRCount)
    if self._keySignature ~= keySignature then
        self._keySignature = keySignature
        self:setText(
            "ItemCounts",
            "#Yellow#" .. string.format("%02d", keyYCount) .. "#default#  #Blue#" .. string.format("%02d", keyBCount)
                .. "#default#  #Red#" .. string.format("%02d", keyRCount) .. "#default#"
        )
        layoutDirty = true
    end

    if refreshStateRows then
        self:refreshStates(language)
    end
    if layoutDirty then
        self.view:reflow()
        self:_applyContentLayout()
    end
end

function Controller:_applyContentLayout()
    if self._virtualJoystickTop ~= nil then
        reserveJoystickSpace(self.ui.controls, self._virtualJoystickTop)
    end
    local hpPosition = self.ui.controls["HpValue"]:getPosition()
    for _, name in ipairs({ "HpLabel", "HpPoison" }) do
        local control = self.ui.controls[name]
        local position = control:getPosition()
        control:setPosition(sf.Vector2f.new(position.x, hpPosition.y))
    end
    if self._avatarOffset <= 0 then
        return
    end
    local mapPosition = self.ui.controls["MapName"]:getPosition()
    self.ui.controls["MapName"]:setPosition(sf.Vector2f.new(mapPosition.x + self._avatarOffset, mapPosition.y))
    for _, name in ipairs({ "PlayerName", "Level", "StateHost" }) do
        local control = self.ui.controls[name]
        local position = control:getPosition()
        control:setPosition(sf.Vector2f.new(position.x, position.y + self._avatarOffset))
    end
end

function Controller:setVirtualJoystickBounds(bounds)
    local top
    if bounds ~= nil then
        local origin = self.host:getPosition()
        local content = self.ui.controls.HUDContent
        local left = origin.x + content:getPosition().x
        if bounds.position.x + bounds.size.x > left - SHORTCUT_TOUCH_PADDING
            and bounds.position.x < left + content:getSize().x + SHORTCUT_TOUCH_PADDING then
            top = bounds.position.y - origin.y
        end
    end
    if top ~= self._virtualJoystickTop then
        self._virtualJoystickTop = top
        self.view:reflow()
        self:_applyContentLayout()
    end
end

function Controller:prepare(logicalSize)
    local root = super(Controller, self).prepare(logicalSize)
    self:_applyContentLayout()
    return root
end

return Ui.DefineWindow(View, Controller, Canvas)
