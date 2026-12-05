local Engine = require("Engine")
local GlobalCore = require("GlobalCore")
local Ui = require("Internal.UIBase.Ui")
local View = require("Internal.UI.VirtualJoystick")

local Input = Engine.Input
local Display = GlobalCore.Display
local MARGIN = 16
local DEAD_ZONE = 0.1

---@param bounds sf.FloatRect
---@param point  sf.Vector2i | nil
local function insideBase(bounds, point)
    if point == nil then
        return false
    end
    local offset = Engine.ToVector2f(point) - bounds:getCenter()
    local radius = bounds.size.x / 2
    return offset:lengthSquared() <= radius * radius
end

---@param bounds sf.FloatRect
---@return "touch" | "mouse" | nil
local function capturePointer(bounds)
    if Input.isTouchBegan(false) and insideBase(bounds, Input.getTouchBeganPosition()) then
        Input.isTouchBegan(true)
        Input.isTouchTriggered(true)
        return "touch"
    end
    if PLATFORM == "web" and insideBase(bounds, Input.getMouseButtonPressedPosition(sf.Mouse.Button.Left)) then
        Input.getMouseButtonPressed(sf.Mouse.Button.Left, true)
        Input.isMouseButtonTriggered(sf.Mouse.Button.Left, true)
        Input.getMouseButtonReleased(sf.Mouse.Button.Left, true)
        return "mouse"
    end
    return nil
end

---@param source "touch" | "mouse"
---@return sf.Vector2i | nil
local function heldPosition(source)
    if source == "touch" then
        Input.isTouchLongPressed(true)
        Input.isTouchTap(true)
        if Input.isTouchActive() then
            return Input.getTouchPosition()
        end
    elseif Input.isMouseButtonDown(sf.Mouse.Button.Left) then
        return Input.getMousePosition()
    end
    return nil
end

---@class Source.Scenes.SceneMap.VirtualJoystick.Controller
local Controller = {}

function Controller:bind()
    self._thumbRest = self.ui.controls.Thumb:getPosition()
    self.ui.root:setActive(false)
    self.ui.root:setVisible(false)
end

function Controller:resetPointer()
    if self._source ~= nil then
        self._source = nil
        self.ui.controls.Thumb:setPosition(self._thumbRest)
    end
end

function Controller:hide()
    if self._source == "touch" and not Input.isFocusGained() and not Input.isTouchBegan(false) then
        Input.cancelTouchGesture()
    end
    self:resetPointer()
    self.ui.root:setVisible(false)
end

function Controller:readMoveOffset()
    local releasedMouse = self._source == "mouse" and Input.getMouseButtonReleased(sf.Mouse.Button.Left, true)
    local newTouch = self._source == "touch" and Input.isTouchBegan(false)
    if Input.isFocusGained() or releasedMouse or newTouch then
        self:resetPointer()
    end
    self.ui.root:setPosition(sf.Vector2f.new(MARGIN, Display.getGameSize().y - self.ui.root:getSize().y - MARGIN))
    self.ui.root:setVisible(true)
    local bounds = self.ui.controls.Base:getAbsoluteBounds()
    self._source = self._source or capturePointer(bounds)
    if self._source == nil then
        return nil
    end
    local position = heldPosition(self._source)
    if position == nil then
        self:resetPointer()
        return nil
    end
    local offset = Engine.ToVector2f(position) - bounds:getCenter()
    local travel = (bounds.size.x - self.ui.controls.Thumb:getAbsoluteBounds().size.x) / 2
    if offset:lengthSquared() > travel * travel then
        offset = offset:normalized() * travel
    end
    self.ui.controls.Thumb:setPosition(self._thumbRest + offset / Display.getScale())
    local x, y = math.abs(offset.x), math.abs(offset.y)
    if math.max(x, y) <= travel * DEAD_ZONE then
        return nil
    end
    if x >= y then
        return sf.Vector2i.new(offset.x < 0 and -1 or 1, 0)
    end
    return sf.Vector2i.new(0, offset.y < 0 and -1 or 1)
end

return Ui.Define(View, Controller)
