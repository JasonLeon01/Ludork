---@meta Source.Stg.Flight

---@class Source.Stg.EnemyType
---@field sheet   string
---@field row     integer
---@field scale   number
---@field hp      integer
---@field points  integer
---@field sway    number
---@field volleys Enums.GeneralData.Volley[]

---@class Source.Stg.Attack
---@field pattern Source.Stg.Volley
---@field delay   number
---@field turn    number

---@class Source.Stg.Enemy
---@field actor   Engine.Actor
---@field spec    Source.Stg.EnemyType
---@field spawn   Source.Stg.Spawn
---@field hp      integer
---@field radius  number
---@field x       number
---@field y       number
---@field attacks Source.Stg.Attack[]

---@class Source.Stg.Pilot
---@field score     integer
---@field gun       Source.Stg.Gun
---@field remaining number

---@alias Source.Stg.Phase "fight" | "advance" | "intro" | "outro" | "transfer" | "clear" | "over" | "title"

---@class Source.Stg.Flight
---@field private _resync     boolean | nil
---@field new                 fun(map: GameMap, stage: Source.Stg.Stage, pilot: Source.Stg.Pilot): Source.Stg.Flight
---@field map                 GameMap
---@field stage               Source.Stg.Stage
---@field pilot               Source.Stg.Pilot
---@field movement            Source.Stg.Movement
---@field shots               Source.Stg.Projectiles
---@field enemies             Source.Stg.Enemy[]
---@field height              number
---@field top                 number
---@field x                   number
---@field y                   number
---@field phase               Source.Stg.Phase
---@field line                integer
---@field wave                integer
---@field lives               integer
---@field private _camera     GlobalCore.Camera
---@field private _player     Engine.Actor
---@field private _protection number
---@field private _cooldown   number
---@field private _elapsed    number
local Flight = {}

---@param map   GameMap
---@param stage Source.Stg.Stage
---@param pilot Source.Stg.Pilot
function Flight:init(map, stage, pilot) end

---@private
function Flight:_spawnWave() end

---@private
---@param phase "intro" | "outro" | "over"
function Flight:_pause(phase) end

--- Test contact in world pixels and apply damage outside the grace period.
---@param x      number
---@param y      number
---@param radius number
---@return boolean
function Flight:touch(x, y, radius) end

---@private
---@param dt number
function Flight:_updateEnemies(dt) end

---@private
---@param dt number
---@return boolean
function Flight:_advance(dt) end

---@return Source.Stg.Line | nil
function Flight:dialogue() end

---@private
function Flight:_confirm() end

---@return boolean
function Flight:isPlaying() end

---@private
function Flight:_syncPlayerPosition() end

---@private
---@param dt number
---@return boolean False when the current frame must stop after a player state change.
function Flight:_step(dt) end

---@param dt number
function Flight:update(dt) end

function Flight:dispose() end

return Flight
