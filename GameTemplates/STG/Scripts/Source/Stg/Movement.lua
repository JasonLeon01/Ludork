local Engine = require("Engine")
local GlobalCore = require("GlobalCore")
local InstanceContacts = require("Global.GameMap.InstanceContacts")

local Input = Engine.Input
local Axis = sf.Joystick.Axis
local CELL = Engine.GetCellSize()
local SPEED = 225
local RADIUS = 7
local STICK_X, STICK_Y, TRAVEL = 64, 416, 30

---@param key sf.Keyboard.Key
local function movementKey(key)
    return { Engine.InputActionKey.new({ kind = Engine.ActionKind.Key, code = key }) }
end

local LEFT, RIGHT = movementKey(sf.Keyboard.Key.A), movementKey(sf.Keyboard.Key.D)
local UP, DOWN = movementKey(sf.Keyboard.Key.W), movementKey(sf.Keyboard.Key.S)

local function direction()
    local x = (Input.isActionHeld(RIGHT) and 1.0 or 0.0) - (Input.isActionHeld(LEFT) and 1.0 or 0.0)
    local y = (Input.isActionHeld(DOWN) and 1.0 or 0.0) - (Input.isActionHeld(UP) and 1.0 or 0.0)
    if x ~= 0 or y ~= 0 then
        return x, y
    end
    if not Input.isJoystickBlocked() then
        for id = 0, sf.Joystick.Count - 1 do
            if sf.Joystick.isConnected(id) then
                x = sf.Joystick.getAxisPosition(id, Axis.X) / 100
                y = sf.Joystick.getAxisPosition(id, Axis.Y) / 100
                if x * x + y * y > 0.01 then
                    return x, y
                end
                x = sf.Joystick.getAxisPosition(id, Axis.PovX) / 100
                y = -sf.Joystick.getAxisPosition(id, Axis.PovY) / 100
                if x ~= 0 or y ~= 0 then
                    return x, y
                end
            end
        end
    end
    if LUDORK_ENABLE_VIRTUAL_JOYSTICK then
        local offset = Input.getVirtualJoystickMoveOffset()
        if offset ~= nil then
            return offset.x, offset.y
        end
    end
    return 0, 0
end

---@class (partial) Source.Stg.Movement
local Movement = {}

function Movement:init(gameMap)
    self._map = gameMap
    self._tiles = gameMap:rebuildPassabilityCache(gameMap:getSize())
    self._size = gameMap:getMapViewRect().size
    self._stickX, self._stickY = 0, 0
end

function Movement.ShowStick()
    return not LUDORK_ENABLE_VIRTUAL_JOYSTICK
        and (LUDORK_MOBILE or (PLATFORM == "web" and Input.getInputHintDevice() == Engine.InputHintDevice.Touch))
end

function Movement:getStickOffset()
    return self._stickX, self._stickY
end

function Movement:clearContacts()
    self._pending = nil
    self._blocked = nil
    self._overlapping = nil
end

function Movement:reset()
    self:clearContacts()
    if LUDORK_ENABLE_VIRTUAL_JOYSTICK then
        Input.setVirtualJoystickMovementEnabled(false)
    end
    if self._gesture ~= nil then
        Input.cancelTouchGesture()
        self._gesture = nil
    end
    self._stickX, self._stickY = 0, 0
end

function Movement:_input(x, y, distance)
    if LUDORK_ENABLE_VIRTUAL_JOYSTICK then
        Input.setVirtualJoystickMovementEnabled(true)
    end
    self._stickX, self._stickY = 0, 0
    local touch = Input.getTouchPosition()
    if touch ~= nil and Input.isTouchActive() then
        local scale = GlobalCore.Display.getScale()
        local start = Input.getTouchBeganPosition()
        if start ~= nil and Input.isTouchBegan(true) then
            local sx, sy = start.x / scale, start.y / scale
            self._gesture = nil
            if (sx - x) ^ 2 + (sy - y) ^ 2 <= 28 ^ 2 then
                self._gesture = "drag"
                self._grabX, self._grabY = sx - x, sy - y
            elseif Movement.ShowStick() and (sx - STICK_X) ^ 2 + (sy - STICK_Y) ^ 2 <= 48 ^ 2 then
                self._gesture = "stick"
            end
        end
        if self._gesture == "drag" then
            return touch.x / scale - self._grabX - x, touch.y / scale - self._grabY - y
        elseif self._gesture == "stick" then
            local dx, dy = touch.x / scale - STICK_X, touch.y / scale - STICK_Y
            local length = math.sqrt(dx * dx + dy * dy)
            if length > TRAVEL * 0.1 then
                local factor = TRAVEL / math.max(TRAVEL, length)
                self._stickX, self._stickY = dx * factor, dy * factor
                return self._stickX / TRAVEL * distance, self._stickY / TRAVEL * distance
            end
        end
    else
        self._gesture = nil
    end
    local dx, dy = direction()
    return dx * distance, dy * distance
end

function Movement:isBlocked(x, y)
    local row, column = math.floor(y / CELL) + 1, math.floor(x / CELL) + 1
    return self._tiles[row] == nil or not self._tiles[row][column]
end

---@param tiles boolean[][]
---@param x     number
---@param y     number
local function fits(tiles, x, y)
    local left, right = math.floor((x - RADIUS) / CELL) + 1, math.ceil((x + RADIUS) / CELL)
    local top, bottom = math.floor((y - RADIUS) / CELL) + 1, math.ceil((y + RADIUS) / CELL)
    local first, last = tiles[top], tiles[bottom]
    return first ~= nil and last ~= nil and first[left] and first[right] and last[left] and last[right]
end

---@param x number
---@param y number
---@return sf.FloatRect
local function footprint(x, y)
    return sf.FloatRect.new(sf.Vector2f.new(x - RADIUS, y - RADIUS), sf.Vector2f.new(2 * RADIUS, 2 * RADIUS))
end

---@param hits     Engine.InstancedSpriteHit[]
---@param previous Source.Stg.Movement.Contacts | nil
---@return Source.Stg.Movement.Contacts, Engine.InstancedSpriteHit[]
local function entering(hits, previous)
    local current, entered = {}, {}
    for _, hit in ipairs(hits) do
        if hit.component ~= nil and hit.actor ~= nil then
            local active = current[hit.component]
            if active == nil then
                active = {}
                current[hit.component] = active
            end
            local id = hit.instanceId
            if not active[id] and not (previous and previous[hit.component] and previous[hit.component][id]) then
                entered[#entered + 1] = hit
            end
            active[id] = true
        end
    end
    return current, entered
end

function Movement:isActivePlayer(player)
    return not player:isDestroyed() and player:isVisibleInHierarchy()
        and player:getMap() == self._map and self._map:getPlayer() == player
end

function Movement:dispatchContacts(player, x, y)
    if self._pending == nil then
        self:clearContacts()
        return true
    end
    self._map:updateActorOccupancy(player)
    local blocked, collisions = entering(self._pending, self._blocked)
    self._pending = nil
    self._blocked = blocked
    if #collisions > 0 and not InstanceContacts.DispatchHits(player, self._map, collisions, true) then
        self:clearContacts()
        return false
    end
    local hits = self._map:_getInstanceContactsInRect(player, footprint(x, y), false)
    local overlapping, overlaps = entering(hits, self._overlapping)
    self._overlapping = overlapping
    if #overlaps > 0 and not InstanceContacts.DispatchHits(player, self._map, overlaps, false) then
        self:clearContacts()
        return false
    end
    return true
end

function Movement:_fits(x, y, player)
    if not fits(self._tiles, x, y) then
        return false
    end
    if player == nil or self._pending == nil then
        return true
    end
    local hits = self._map:_getInstanceContactsInRect(player, footprint(x, y), true)
    for _, hit in ipairs(hits) do
        self._pending[#self._pending + 1] = hit
    end
    return #hits == 0
end

function Movement:move(x, y, top, dt)
    self._pending = self._map:hasInstancedSprites() and {} or nil
    local distance = dt * SPEED
    local dx, dy = self:_input(x, y - top, distance)
    local length = math.sqrt(dx * dx + dy * dy)
    if length == 0 or distance <= 0 then
        return x, y
    end
    local player = self._pending and self._map:getPlayer() or nil
    if player ~= nil and not player:getCollisionEnabled() then
        player = nil
    end
    local factor = math.min(1, distance / length)
    dx = math.clamp(x + dx * factor, 12, self._size.x - 12) - x
    dy = math.clamp(y + dy * factor, top + 56, top + self._size.y - 20) - y
    local steps = math.ceil(math.max(math.abs(dx), math.abs(dy)))
    for _ = 1, steps do
        if dx ~= 0 and self:_fits(x + dx / steps, y, player) then
            x = x + dx / steps
        end
        if dy ~= 0 and self:_fits(x, y + dy / steps, player) then
            y = y + dy / steps
        end
    end
    return x, y
end

return class(Movement)
