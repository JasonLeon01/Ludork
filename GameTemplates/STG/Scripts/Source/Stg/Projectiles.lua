local Engine = require("Engine")
local Stages = require("Source.Configs.Stages")
local GameSystem = require("Source.System")

local NEEDLE = "/Game/Assets/Particles/Needle.png"
local GLINT = "/Game/Assets/Particles/Glint.png"

---@class (partial) Source.Stg.Projectiles
local Projectiles = {}

function Projectiles:init(flight)
    self._flight = flight
    self.system = Engine.ParticleSystem.new()
    self._live = {}
end

function Projectiles:clear()
    self.system:clear()
    self._live = {}
end

-- Keep the concrete sprite wrapper alive while the native callback receives ParticleBase.
function Projectiles:_emit(texture, x, y, angle, step)
    local info = Engine.ParticleInfo.new()
    info.position = sf.Vector2f.new(x, y - self._flight.top)
    info.scale = sf.Vector2f.new(1, 1)
    info.rotation = sf.degrees(angle)
    info.color = sf.Color.White
    local sprite = Engine.Particle.new(self.system, function (dt, age, particle)
        ---@cast particle Engine.Particle
        local px, py = step(dt, age)
        if px == nil or py == nil or py < self._flight.top or py > self._flight.top + self._flight.height then
            particle:destroy()
            self._live[particle] = nil
        else
            particle.info.position = sf.Vector2f.new(px, py - self._flight.top)
        end
    end, 0, texture, info
    )
    self._live[sprite] = true
    self.system:addParticle(sprite)
end

function Projectiles:burst(x, y)
    for i = 1, 8 do
        local dx, dy = math.cos(i * math.pi / 4), math.sin(i * math.pi / 4)
        self:_emit(GLINT, x, y, 0, function (_, age)
            if age < 0.22 then
                return x + dx * 155 * age, y + dy * 155 * age
            end
        end)
    end
end

function Projectiles:fire(gun, x, y)
    for _, lane in ipairs(gun.lanes) do
        local angle = math.rad(lane.angle)
        local vx, vy = math.sin(angle) * 480, -math.cos(angle) * 480
        self:_emit(NEEDLE, x + lane.offset, y, lane.angle, function (_, age)
            local px, py = x + lane.offset + vx * age, y + vy * age
            if self._flight.movement:isBlocked(px, py) then
                return
            end
            for _, enemy in ipairs(self._flight.enemies) do
                if enemy.hp > 0 and (px - enemy.x) ^ 2 + (py - enemy.y) ^ 2 <= (enemy.radius + 4) ^ 2 then
                    enemy.hp = enemy.hp - 1
                    return
                end
            end
            return px, py
        end)
    end
end

function Projectiles:volley(pattern, turn, x, y)
    local heading = pattern.aim and math.atan(self._flight.y - y, self._flight.x - x) or math.pi / 2
    for i = 1, pattern.count do
        local angle = heading + math.rad(turn + (i - (pattern.count + 1) / 2) * pattern.gap)
        local vx, vy = math.cos(angle) * pattern.speed, math.sin(angle) * pattern.speed
        self:_emit(pattern.texture, x, y, 0, function (_, age)
            if self._flight.phase ~= "fight" or pattern.travel > 0 and age >= pattern.travel + pattern.hold then
                return
            end
            local time = pattern.travel > 0 and math.min(age, pattern.travel) or age
            local px, py = x + vx * time, y + vy * time
            if self._flight.movement:isBlocked(px, py) then
                return
            end
            if self._flight:touch(px, py, pattern.radius) and pattern.hold == 0 then
                return
            end
            return px, py
        end)
    end
end

function Projectiles:drop(gun, x, y)
    local attracted = false
    self:_emit(assert(gun.bonus), x, y, 0, function (dt)
        local dx, dy = self._flight.x - x, self._flight.y - y
        local distance = math.sqrt(dx * dx + dy * dy)
        if distance < 16 then
            self._flight.pilot.gun = gun
            self._flight.pilot.remaining = Stages.powerSeconds
            GameSystem.PlaySE("/Game/Assets/Sounds/Pickup.wav")
            return
        end
        attracted = attracted or distance <= 96
        if attracted then
            local fraction = math.min(1.0, 480 * dt / distance)
            x, y = x + dx * fraction, y + dy * fraction
        else
            y = y + 66 * dt
        end
        return x, y
    end)
end

return class(Projectiles)
