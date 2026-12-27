local Engine = require("Engine")
local GlobalCore = require("GlobalCore")
local GeneralDataKey = require("Enums.GeneralDataKey")
local Particle = require("Enums.Particle")
local Data = require("Global.Data")
local Validation = require("Global.Data.Validation")
local Stages = require("Source.Configs.Stages")
local Movement = require("Source.Stg.Movement")
local Projectiles = require("Source.Stg.Projectiles")
local GameSystem = require("Source.System")

local Input = Engine.Input

---@param player  Engine.Actor
---@param powered boolean
local function syncStardust(player, powered)
    local component = player:findComponentByName("Stardust")
    if not Class.isInstance(component, Engine.EmitterComponent) then
        return
    end
    ---@cast component Engine.EmitterComponent
    if component.resource ~= Particle.Stardust then
        return
    end
    local emitter = assert(component:getEmitter())
    if powered then
        emitter:setFloatParameter("Intensity", 1.3)
    else
        emitter:resetFloatParameter("Intensity")
    end
end

---@param flight Source.Stg.Flight
---@param spawn  Source.Stg.Spawn
---@param index  integer
---@return Source.Stg.Enemy
local function spawnEnemy(flight, spawn, index)
    local types = Data.GetGeneralData(GeneralDataKey.Enemy).members
    local volleys = Data.GetGeneralData(GeneralDataKey.Volley).members
    ---@cast types table<Enums.GeneralData.Enemy, Source.Stg.EnemyType>
    ---@cast volleys table<Enums.GeneralData.Volley, Source.Stg.Volley>
    local spec = Validation.RequireNamedValue(types, spawn.enemy, "Unknown enemy " .. spawn.enemy)
    local texture = assert(GlobalCore.TextureManager.load(spec.sheet))
    local actor = Engine.Actor.new(texture, sf.IntRect.new(0, spec.row * 32, 32, 32))
    actor:setOrigin(sf.Vector2f.new(16, 16))
    actor:setScale(sf.Vector2f.new(spec.scale, spec.scale))
    actor:setAnimatable(true)
    actor:setCollisionEnabled(false)
    actor:setPosition(sf.Vector2f.new(spawn.x, flight.top + spawn.y))
    flight.map:spawnActor(actor, "default")
    ---@type Source.Stg.Attack[]
    local attacks = {}
    for i, key in ipairs(spec.volleys) do
        local pattern = Validation.RequireNamedValue(volleys, key, "Unknown volley " .. key)
        assert(pattern.interval > 0 and (pattern.speed > 0 or pattern.travel > 0), "Unbounded volley " .. key)
        attacks[i] = { pattern = pattern, delay = 0.45 + index * 0.14 + (i - 1) * 0.55, turn = 0 }
    end
    return {
        actor = actor,
        spec = spec,
        spawn = spawn,
        hp = spec.hp,
        radius = 13 * spec.scale,
        x = spawn.x,
        y = flight.top + spawn.y,
        attacks = attacks,
    }
end

---@class (partial) Source.Stg.Flight
local Flight = {}

function Flight:init(map, stage, pilot)
    self.map = map
    self.stage = stage
    self.pilot = pilot
    self.height = map:getMapViewRect().size.y
    self.movement = Movement.new(map)
    self.shots = Projectiles.new(self)
    self._camera = assert(map:getCamera())
    self._camera:setParent(nil)
    self.top = map:getSize().y * Engine.GetCellSize() - self.height
    assert(self.top == (#stage.waves - 1) * self.height, "Each STG formation needs one screen of map height")
    self._camera:setViewPosition(sf.Vector2f.new(0, self.top))
    local start = GameSystem.GetStartPos()
    self.x = (start.x + 0.5) * Engine.GetCellSize()
    self.y = self.top + ((start.y + 0.5) * Engine.GetCellSize()) % self.height
    self._player = assert(map:getPlayer())
    self._player:setColor(sf.Color.White)
    self._player:setPosition(sf.Vector2f.new(self.x - 16, self.y - 16))
    syncStardust(self._player, pilot.remaining > 0)
    self._protection = 0
    self._cooldown = 0
    self.lives = Stages.lives
    self.wave = 0
    self.line = 0
    self:_spawnWave()
end

function Flight:_spawnWave()
    self.wave = self.wave + 1
    self.enemies = {}
    self._elapsed = 0
    local formation = assert(self.stage.waves[self.wave])
    assert(#formation > 0 and (self.wave < #self.stage.waves or #formation == 1), "Invalid STG formation")
    for i, spawn in ipairs(formation) do
        self.enemies[i] = spawnEnemy(self, spawn, i)
    end
    if self.wave == #self.stage.waves then
        self:_pause("intro")
    else
        self.phase = "fight"
    end
end

function Flight:_pause(phase)
    self.phase = phase
    self.line = 1
    self.movement:reset()
    self.shots:clear()
    self._player:setColor(sf.Color.White)
end

function Flight:touch(x, y, radius)
    if (x - self.x) ^ 2 + (y - self.y) ^ 2 > (radius + 5) ^ 2 then
        return false
    end
    if self._protection <= 0 then
        self.lives = self.lives - 1
        self._protection = 1.6
        self.shots:burst(self.x, self.y)
        GameSystem.PlaySE("/Game/Assets/Sounds/Hurt.wav")
    end
    return true
end

function Flight:_updateEnemies(dt)
    self._elapsed = self._elapsed + dt
    for i = #self.enemies, 1, -1 do
        local enemy = self.enemies[i]
        if enemy.hp <= 0 then
            self.pilot.score = self.pilot.score + enemy.spec.points
            self.shots:burst(enemy.x, enemy.y)
            if enemy.spawn.drop ~= nil then
                self.shots:drop(enemy.spawn.drop, enemy.x, enemy.y)
            end
            GameSystem.PlaySE("/Game/Assets/Sounds/Break.wav")
            enemy.actor:destroy()
            table.remove(self.enemies, i)
        else
            enemy.x = enemy.spawn.x + math.sin(self._elapsed * 1.25) * enemy.spec.sway
            enemy.actor:setPosition(sf.Vector2f.new(enemy.x, enemy.y))
            self:touch(enemy.x, enemy.y, enemy.radius)
            for _, attack in ipairs(enemy.attacks) do
                attack.delay = attack.delay - dt
                if attack.delay <= 0 then
                    self.shots:volley(attack.pattern, attack.turn, enemy.x, enemy.y)
                    attack.delay = attack.delay + attack.pattern.interval
                    attack.turn = attack.turn + attack.pattern.turn
                end
            end
        end
    end
end

function Flight:_advance(dt)
    local destination = (#self.stage.waves - self.wave - 1) * self.height
    local follow = math.min(self.top, self.y - 0.75 * self.height)
    self.top = math.max(destination, follow, self.top - 300 * dt)
    self._camera:setViewPosition(sf.Vector2f.new(0, self.top))
    if self.top == destination then
        self:_spawnWave()
        return true
    end
    return false
end

function Flight:dialogue()
    if self.phase == "intro" then
        return self.stage.intro[self.line]
    elseif self.phase == "outro" then
        return self.stage.outro[self.line]
    end
end

function Flight:_confirm()
    if not Input.isActionTriggered(Input.getConfirmKeys(), true) then
        return
    end
    if self.phase == "over" or self.phase == "clear" then
        self.phase = "title"
        return
    end
    self.line = self.line + 1
    if self:dialogue() == nil then
        if self.phase == "intro" then
            self.phase = "fight"
        elseif self.stage.nextMap ~= nil then
            self.phase = "transfer"
        else
            self.phase = "clear"
        end
    end
end

function Flight:isPlaying()
    return self.phase == "fight" or self.phase == "advance"
end

function Flight:update(dt)
    if not self:isPlaying() then
        self:_confirm()
        return
    end
    local wasPowered = self.pilot.remaining > 0
    local elapsed = math.min(dt, 0.2)
    local steps = math.max(1, math.ceil(elapsed * 30))
    for _ = 1, steps do
        if not self:_step(elapsed / steps) then
            return
        end
        if not self:isPlaying() then
            break
        end
    end
    local powered = self.pilot.remaining > 0
    if powered ~= wasPowered then
        syncStardust(self._player, powered)
    end
end

function Flight:_syncPlayerPosition()
    local position = self._player:getPosition()
    self.x, self.y = position.x + 16, position.y + 16
    self.map:updateActorOccupancy(self._player)
    self._resync = false
end

function Flight:_step(dt)
    if not self.movement:isActivePlayer(self._player) then
        self.movement:clearContacts()
        self._resync = true
        return false
    end
    if self._resync then
        self:_syncPlayerPosition()
    end
    self.x, self.y = self.movement:move(self.x, self.y, self.top, dt)
    self._player:setPosition(sf.Vector2f.new(self.x - 16, self.y - 16))
    if not self.movement:dispatchContacts(self._player, self.x, self.y) then
        if self.movement:isActivePlayer(self._player) then
            self:_syncPlayerPosition()
        else
            self._resync = true
        end
        return false
    end
    if self._protection > 0 then
        self._protection = math.max(0, self._protection - dt)
        local flash = math.floor(self._protection * 12) % 2 == 1
        self._player:setColor(flash and sf.Color.new(255, 150, 180, 110) or sf.Color.White)
    end
    if self.pilot.remaining > 0 then
        self.pilot.remaining = math.max(0, self.pilot.remaining - dt)
        if self.pilot.remaining == 0 then
            self.pilot.gun = Stages.single
        end
    end
    if self.phase == "advance" and self:_advance(dt) then
        return true
    end
    self._cooldown = self._cooldown - dt
    if self._cooldown <= 0 then
        self.shots:fire(self.pilot.gun, self.x, self.y - 12)
        self._cooldown = self._cooldown + 0.115
    end
    self.shots.system:onTick(dt)
    if self.phase == "fight" then
        self:_updateEnemies(dt)
        if self.lives == 0 then
            self:_pause("over")
        elseif #self.enemies == 0 then
            if self.wave == #self.stage.waves then
                self:_pause("outro")
            else
                self.phase = "advance"
            end
        end
    end
    return true
end

function Flight:dispose()
    self.movement:reset()
    self.shots:clear()
end

return class(Flight)
