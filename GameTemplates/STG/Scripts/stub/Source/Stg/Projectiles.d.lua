---@meta Source.Stg.Projectiles

---@class Source.Stg.Volley
---@field texture  string
---@field radius   number
---@field interval number
---@field speed    number
---@field count    integer
---@field gap      number
---@field aim      boolean
---@field turn     number
---@field travel   number
---@field hold     number

---@class Source.Stg.Projectiles
---@field new             fun(flight: Source.Stg.Flight): Source.Stg.Projectiles
---@field system          Engine.ParticleSystem
---@field private _flight Source.Stg.Flight
---@field private _live   table<Engine.Particle, boolean>
local Projectiles = {}

---@param flight Source.Stg.Flight
function Projectiles:init(flight) end

function Projectiles:clear() end

---@private
---@param texture string
---@param x       number
---@param y       number
---@param angle   number
---@param step    fun(dt: number, age: number): number?, number?
function Projectiles:_emit(texture, x, y, angle, step) end

---@param x number
---@param y number
function Projectiles:burst(x, y) end

---@param gun Source.Stg.Gun
---@param x   number
---@param y   number
function Projectiles:fire(gun, x, y) end

---@param pattern Source.Stg.Volley
---@param turn    number
---@param x       number
---@param y       number
function Projectiles:volley(pattern, turn, x, y) end

---@param gun Source.Stg.Gun
---@param x   number
---@param y   number
function Projectiles:drop(gun, x, y) end

return Projectiles
