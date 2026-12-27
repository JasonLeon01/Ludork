---@meta Source.Stg.Movement

---@alias Source.Stg.Movement.Contacts table<Engine.InstancedSpriteComponent, table<integer, boolean>>

---@class Source.Stg.Movement
---@field private _map         GameMap
---@field private _pending     Engine.InstancedSpriteHit[] | nil
---@field private _blocked     Source.Stg.Movement.Contacts | nil
---@field private _overlapping Source.Stg.Movement.Contacts | nil
---@field private _tiles       boolean[][]
---@field private _size        sf.Vector2i
---@field private _gesture     "stick" | "drag" | nil
---@field private _grabX       number
---@field private _grabY       number
---@field private _stickX      number
---@field private _stickY      number
local Movement = {}

--- Snapshot an ordinary map's terrain passability for the current stage.
---@param gameMap GameMap
---@return Source.Stg.Movement
function Movement.new(gameMap) end

---@param gameMap GameMap
function Movement:init(gameMap) end

--- Use the HUD stick on touch devices when the player has no native stick.
---@return boolean
function Movement.ShowStick() end

--- Thumb offset from the centre of the HUD stick in logical pixels.
---@return number, number
function Movement:getStickOffset() end

--- Release the active touch and disarm native stick movement.
function Movement:reset() end

---@private
---@param x        number
---@param y        number
---@param distance number
---@return number, number
function Movement:_input(x, y, distance) end

--- Test a world pixel against impassable tiles and map edges.
---@param x number
---@param y number
---@return boolean
function Movement:isBlocked(x, y) end

---@private
---@param x      number
---@param y      number
---@param player Engine.Actor | nil
---@return boolean
function Movement:_fits(x, y, player) end

--- Forget contacts when a movement step is interrupted.
function Movement:clearContacts() end

---@param player Engine.Actor
---@return boolean
function Movement:isActivePlayer(player) end

--- Dispatch contacts once when the player enters a sprite instance or starts pushing against it.
---@param player Engine.Actor
---@param x      number
---@param y      number
---@return boolean False if a callback moved, hid, destroyed, detached or replaced the player.
function Movement:dispatchContacts(player, x, y) end

--- Move the player's centre in world pixels inside the current viewport.
---@param x   number
---@param y   number
---@param top number World Y of the viewport's top edge.
---@param dt  number Frame time in seconds.
---@return number, number
function Movement:move(x, y, top, dt) end

return Movement
