local Engine = require("Engine")
local GlobalCore = require("GlobalCore")
local Special = require("Enums.GeneralData.Special")
local ActorTree = require("Global.ActorTree")
local Effects = require("Source.Gameplay.Effects")
local MotaBattleAbility = require("Source.Gameplay.MotaBattleAbility")
local GameplayScene = require("Source.Gameplay.GameplayScene")
local GameplayConstants = require("Source.Configs.GameplayConstants")
local MovementResultCode = require("Enums.MovementResultCode")

local GameplayAbilityResult = GlobalCore.GameplayAbilityResult
local GameplayEventData = GlobalCore.GameplayEventData

local MovementSpecials = {}

---@param x integer
---@param y integer
---@return tuple<integer>
local function positionKey(x, y)
    return tuple(x, y)
end

---@param enemy          Source.MapActors.Enemy
---@param playerPosition sf.Vector2i
---@param scene          Source.Gameplay.GameplayScene
local function doBlockadeRetreat(enemy, playerPosition, scene)
    local enemyPosition = enemy:getMapCell()
    local offset = sf.Vector2i.new(
        math.sign(enemyPosition.x - playerPosition.x), math.sign(enemyPosition.y - playerPosition.y)
    )
    ---@cast offset sf.Vector2i
    local moved = enemy:MapMove(offset)
    local newPosition = moved and enemyPosition + offset or enemyPosition
    ---@cast newPosition sf.Vector2i
    if moved then
        scene:recordActorPosition(enemy, newPosition)
    end
    local instance = scene:getGameInstance()
    local tag = enemy.tag or enemy.ID
    instance:setVariable("Blockade_" .. tag .. "_X", newPosition.x)
    instance:setVariable("Blockade_" .. tag .. "_Y", newPosition.y)
end

local function queryEnemy(enemy, player, playerPosition, previewContext)
    if enemy:isDestroyed() or not enemy:isVisibleInHierarchy() then
        return {}
    end
    local enemyPosition = enemy:getMapCell()
    local damage
    if previewContext == nil then
        damage = MotaBattleAbility.CalculateDamagePerRound(enemy, player)
    else
        assert(previewContext.player == player, "Movement preview context belongs to another player")
        damage = assert(previewContext.damageByEnemy[enemy], "Movement preview context is missing an enemy")
    end
    local eventData = GameplayEventData.new(enemy, player, GameplayConstants.MOVEMENT_QUERY_HAZARD_EVENT, {
        distance = Engine.ManhattanDistance(playerPosition, enemyPosition),
        damagePerRound = damage,
        playerPosition = playerPosition,
        enemyPosition = enemyPosition
    })
    return enemy:getAbilitySystemComponent():handleGameplayEvent(eventData)
end

---@param enemy  Source.MapActors.Enemy
---@param player Source.MapActors.Player.Player
---@return integer
local function queryEnemyRadius(enemy, player)
    local abilitySystem = enemy:getAbilitySystemComponent()
    local queryAbilities = abilitySystem:getGameplayEventAbilities(GameplayConstants.MOVEMENT_QUERY_HAZARD_EVENT)
    local boundsAbilities = abilitySystem:getGameplayEventAbilities(
        GameplayConstants.MOVEMENT_QUERY_HAZARD_BOUNDS_EVENT
    )
    assert(bool(queryAbilities), "Movement hazard enemy must have a hazard query ability")
    for _, spec in ipairs(queryAbilities) do
        assert(table.contains(boundsAbilities, spec), "Every movement hazard ability must declare its query bounds")
    end
    local eventData = GameplayEventData.new(enemy, player, GameplayConstants.MOVEMENT_QUERY_HAZARD_BOUNDS_EVENT)
    ---@type integer | nil
    local radius
    for _, result in ipairs(abilitySystem:handleGameplayEvent(eventData)) do
        assert(
            result.ok and result.code == MovementResultCode.HAZARD_BOUNDS,
            "Movement hazard bounds query must return MovementHazardBounds"
        )
        local resultRadius = result.data.radius
        assert(
            Class.isInstance(resultRadius, "number") and math.type(resultRadius) == "integer" and resultRadius >= 0,
            "Movement hazard bounds radius must be a non-negative integer"
        )
        ---@cast resultRadius integer
        radius = math.max(radius or 0, resultRadius)
    end
    assert(radius, "Movement hazard enemy must declare its query bounds")
    return radius
end

function MovementSpecials.CreatePreviewContext(enemies, player)
    local damageByEnemy = {}
    local radiusByEnemy = {}
    for _, enemy in ipairs(enemies) do
        radiusByEnemy[enemy] = queryEnemyRadius(enemy, player)
        damageByEnemy[enemy] = MotaBattleAbility.CalculateDamagePerRound(enemy, player)
    end
    return { player = player, damageByEnemy = damageByEnemy, radiusByEnemy = radiusByEnemy }
end

---@param enemies        Source.MapActors.Enemy[]
---@param player         Source.MapActors.Player.Player
---@param playerPosition sf.Vector2i
---@param ignoredEnemies Source.MapActors.Enemy[] | nil
---@param previewContext Source.Utils.MovementSpecials.PreviewContext | nil
---@return GlobalCore.GameplayAbilityResult
function MovementSpecials.Preview(enemies, player, playerPosition, ignoredEnemies, previewContext)
    ---@type table<Source.MapActors.Enemy, boolean> | nil
    local ignoredEnemySet = nil
    if bool(ignoredEnemies) then
        ---@cast ignoredEnemies - nil
        ignoredEnemySet = ActorTree.ToSet(ignoredEnemies)
    end
    local totalDamage = 0
    local sources = {}
    ---@type { enemy: Source.MapActors.Enemy, damage: integer } []
    local flankEnemies = {}
    for _, enemy in ipairs(enemies) do
        for _, result in ipairs(queryEnemy(enemy, player, playerPosition, previewContext)) do
            if result.code == MovementResultCode.HAZARD and result.data.active then
                if result.data.special == Special.Flank then
                    flankEnemies[#flankEnemies + 1] = { enemy = enemy, damage = result.data.damage }
                elseif ignoredEnemySet == nil or not ignoredEnemySet[enemy] then
                    totalDamage = totalDamage + result.data.damage
                    sources[#sources + 1] = {
                        enemy = enemy,
                        special = result.data.special,
                        damage = result.data.damage
                    }
                end
            end
        end
    end
    ---@type dict<tuple<integer>, { enemy: Source.MapActors.Enemy, damage: integer }>
    local positionMap = dict()
    for _, candidate in ipairs(flankEnemies) do
        local enemyPosition = candidate.enemy:getMapCell()
        local offsetX = enemyPosition.x - playerPosition.x
        local offsetY = enemyPosition.y - playerPosition.y
        ---@cast offsetX integer
        ---@cast offsetY integer
        local key = positionKey(offsetX, offsetY)
        positionMap[key] = candidate
    end
    local flankPairs = { { positionKey(-1, 0), positionKey(1, 0) }, { positionKey(0, -1), positionKey(0, 1) } }
    for _, pair in ipairs(flankPairs) do
        local first = positionMap:get(pair[1])
        local second = positionMap:get(pair[2])
        if first ~= nil and second ~= nil then
            for _, candidate in ipairs({ first, second }) do
                if ignoredEnemySet == nil or not ignoredEnemySet[candidate.enemy] then
                    totalDamage = totalDamage + candidate.damage
                    sources[#sources + 1] = {
                        enemy = candidate.enemy,
                        special = Special.Flank,
                        damage = candidate.damage
                    }
                end
            end
        end
    end
    return assert(GameplayAbilityResult.Success(MovementResultCode.HAZARD, {
            damage = totalDamage,
            sources = sources,
            playerPosition = playerPosition:copy()
        }))
end

function MovementSpecials.CollectEnemies(gameMap)
    local Enemy = require("Source.MapActors.Enemy")

    ---@type Source.MapActors.Enemy[]
    local enemies = {}
    for _, actor in ipairs(gameMap:getAllActors()) do
        if Class.isInstance(actor, Enemy) and not actor:isDestroyed() and actor:isVisibleInHierarchy() then
            ---@cast actor Source.MapActors.Enemy
            local abilitySystem = actor:getAbilitySystemComponent()
            if abilitySystem:hasMatchingGameplayTag(GameplayConstants.MOVEMENT_HAZARD_TAG) then
                enemies[#enemies + 1] = actor
            end
        end
    end
    return enemies
end

function MovementSpecials.Commit(player, pathPositions)
    local gameMap = player:getMap()
    ---@type Source.MapActors.Enemy[]
    local enemies = {}
    if gameMap ~= nil then
        enemies = MovementSpecials.CollectEnemies(gameMap)
    end
    if gameMap == nil or not bool(enemies) then
        return assert(GameplayAbilityResult.Success(MovementResultCode.NO_HAZARD, { damage = 0, sources = {} }))
    end
    local totalDamage = 0
    local allSources = {}
    local blockadeRetreats = {}
    local previewContext = MovementSpecials.CreatePreviewContext(enemies, player)
    for _, playerPosition in ipairs(pathPositions) do
        local result = MovementSpecials.Preview(enemies, player, playerPosition, nil, previewContext)
        totalDamage = totalDamage + result.data.damage
        for _, source in ipairs(result.data.sources) do
            allSources[#allSources + 1] = source
            if source.special == Special.Blockade then
                blockadeRetreats[#blockadeRetreats + 1] = {
                    enemy = source.enemy,
                    playerPosition = playerPosition:copy()
                }
            end
        end
    end
    if totalDamage <= 0 and not bool(blockadeRetreats) then
        return assert(GameplayAbilityResult.Success(MovementResultCode.NO_HAZARD, { damage = 0, sources = allSources }))
    end
    local scene = gameMap:getScene()
    assert(
        Class.isInstance(scene, GameplayScene), "Movement hazard settlement requires a GameplayScene on its owning map"
    )
    ---@cast scene Source.Gameplay.GameplayScene
    for _, retreat in ipairs(blockadeRetreats) do
        doBlockadeRetreat(retreat.enemy, retreat.playerPosition, scene)
    end
    if totalDamage <= 0 then
        return assert(GameplayAbilityResult.Success(MovementResultCode.NO_HAZARD, { damage = 0, sources = allSources }))
    end
    local animationLength = 0.0
    local playerPosition = player:getPosition()
    ---@type table<Source.MapActors.Enemy, number>
    local damageTimes = {}
    ---@type number | nil
    local damageTime
    for _, source in ipairs(allSources) do
        if damageTimes[source.enemy] == nil then
            local _, duration, time = source.enemy:playAttackAnimationAt(scene, playerPosition)
            damageTimes[source.enemy] = time
            animationLength = math.max(animationLength, duration)
        end
        if source.damage > 0 then
            damageTime = math.min(damageTime or math.huge, damageTimes[source.enemy])
        end
    end
    local eventData = GameplayEventData.new(
        allSources[1].enemy, player, GameplayConstants.MOVEMENT_HAZARD_DAMAGE_EVENT, { sources = allSources }
    )
    Effects.ApplyInstantModifier(
        player, "Movement.HazardDamage", "HP", GlobalCore.GameplayModifier.OPERATION_ADD, -totalDamage, eventData
    )
    scene:showDamageText(player, totalDamage, damageTime or 0)
    if player.attributes.HP <= 0 then
        scene:requestGameOver(player, animationLength)
    end
    return assert(GameplayAbilityResult.Success(MovementResultCode.HAZARD_COMMITTED, {
            damage = totalDamage,
            sources = allSources
        }))
end

function MovementSpecials.NotifyPlayerMovementFinished(player, pathPositions)
    if not bool(pathPositions) then
        pathPositions = { player:getMapCell() }
    end
    return MovementSpecials.Commit(player, pathPositions)
end

return MovementSpecials
