local Engine = require("Engine")
local EventKey = require("Enums.EventKey")
local Stages = require("Source.Configs.Stages")
local Locale = require("Source.Locale.Core")
local Movement = require("Source.Stg.Movement")
local Ui = require("Internal.UIBase.Ui")
local View = require("Internal.UI.Starfall")

local LOC = Locale.GetContent
local makeSignature = tuple
---@cast makeSignature fun(...: any): tuple<any>

---@class (partial) Source.Scenes.SceneMap.HUD.Controller
local Controller = {}

Controller.refreshEvents = { EventKey.LocaleChanged }

---@param image Engine.Image
---@param index integer
local function setFrame(image, index)
    local size = image:getTextureRect().size
    image:setTextureRect(sf.IntRect.new(index * size.x, 0, size.x, size.y))
end

---@param hearts Engine.WrapBox
---@param count  integer
local function layoutHearts(hearts, count)
    hearts:setCount(count)
    if count > 1 then
        local width = assert(hearts:get(1)):getSize().x
        local gap = (hearts:getSize().x - count * width) / (count - 1)
        if gap < hearts:getSpacing().x then
            hearts:setSpacing(sf.Vector2f.new(math.floor(gap), 0))
        end
    end
end

function Controller:bind()
    layoutHearts(self.ui.controls.Hearts, Stages.lives)
    self:watch(self.model, "lives", Controller.refreshHearts)
    self._clockFrames = self.ui.controls.PowerClock:getTexture():getSize().x
        // self.ui.controls.PowerClock:getTextureRect().size.x
end

function Controller:refreshHearts()
    for i = 1, Stages.lives do
        local heart = self.ui.controls.Hearts:get(i)
        assert(Class.isInstance(heart, Engine.Image), "Heart template must be an Engine.Image")
        ---@cast heart Engine.Image
        setFrame(heart, i <= self.model.lives and 0 or 1)
    end
end

function Controller:syncClock(remaining)
    local ticks = remaining > 0 and math.ceil(remaining / Stages.powerSeconds * self._clockFrames) or 0
    if ticks == self._ticks then
        return
    end
    self._ticks = ticks
    self.ui.controls.PowerClock:setVisible(ticks > 0)
    if ticks > 0 then
        setFrame(self.ui.controls.PowerClock, self._clockFrames - ticks)
    end
end

function Controller:refresh()
    local count = #self.model.stage.waves - 1
    local area = self.model.wave > count and LOC("STG_BOSS") or string.format("%d / %d", self.model.wave, count)
    self:setText("Stage", Locale.ApplyStringLocaleFormat(self.model.map.mapName) .. "    " .. area)
    self:setText("Score", string.format("%s  %07d", LOC("STG_SCORE"), self.model.pilot.score))
    self:setText("Advance", LOC("STG_FORWARD"))
    self.ui.controls.Advance:setVisible(self.model.phase == "advance")
    self.ui.controls.BossHealth:setVisible(self.model.wave > count and self.model.phase == "fight")
    local line = self.model:dialogue()
    local finished = self.model.phase == "clear" or self.model.phase == "over"
    self.ui.controls.Message:setVisible(line ~= nil or finished)
    if line ~= nil then
        self:setText("Speaker", LOC(line.speaker))
        self:setText("Prompt", LOC("STG_NEXT"))
        self:setText("Line", Engine.TextLayout.wrapPlainText(LOC(line.text), 504, self.ui.controls.Line))
    elseif finished then
        self:setText("Speaker", LOC(self.model.phase == "clear" and "STG_CLEAR" or "STG_OVER"))
        self:setText("Prompt", LOC("STG_TITLE"))
        self:setText("Line", self.ui.controls.Score:getString())
    end
end

function Controller:sync()
    local signature = makeSignature(self.model.phase, self.model.wave, self.model.line, self.model.pilot.score)
    if signature ~= self._signature then
        self._signature = signature
        self:prepare()
    end
    self:syncClock(self.model.pilot.remaining)
    if self.model.wave == #self.model.stage.waves and self.model.phase == "fight" then
        local boss = assert(self.model.enemies[1])
        self.ui.controls.BossHealth:setProgress(boss.hp / boss.spec.hp)
    end
    local stick = Movement.ShowStick() and self.model:isPlaying()
    self.ui.assets.Joystick.root:setVisible(stick)
    if stick then
        local dx, dy = self.model.movement:getStickOffset()
        self.ui.assets.Joystick.controls.Thumb:setPosition(sf.Vector2f.new(30 + dx, 30 + dy))
    end
end

return Ui.Define(View, Controller)
