local Engine = require("Engine")
local Logging = require("Global.Utils.Logging")
local MapEventKey = require("Enums.MapEventKey")
local MotaEventKey = require("Enums.MotaEventKey")
local PlayerChangeKind = require("Enums.PlayerChangeKind")

local EnemyDamageUpdates = {}
local monitorID = "EnemyDamageText"
local monitoredFields = { "requiredItemID", "damageTextOffset" }

---@return Source.MapActors.EnemyDamageUpdates.Hints
local function hintSet()
    return setmetatable({}, { __mode = "k" })
end

local awaitingMap = hintSet()
---@type table<GameMap, Source.MapActors.EnemyDamageUpdates.Queue>
local queues = setmetatable({}, { __mode = "k" })
---@type table<Source.MapActors.EnemyDamageText, GameMap>
local maps = setmetatable({}, { __mode = "kv" })
---@type table<Source.MapActors.EnemyDamageText, Engine.Actor>
local parents = setmetatable({}, { __mode = "kv" })
---@type table<Engine.Actor, Source.MapActors.EnemyDamageUpdates.Hints>
local children = setmetatable({}, { __mode = "k" })
---@type integer[]
local tokens = {}

---@param hint   Source.MapActors.EnemyDamageText
---@param parent Engine.Actor | nil
local function bindParent(hint, parent)
    local old = parents[hint]
    if old ~= nil then
        children[old][hint] = nil
        if not bool(children[old]) then
            children[old] = nil
        end
    end
    parents[hint] = parent
    if parent ~= nil then
        children[parent] = children[parent] or hintSet()
        children[parent][hint] = true
    end
end

---@param hint  Source.MapActors.EnemyDamageText
---@param queue Source.MapActors.EnemyDamageUpdates.Queue | nil
local function refreshVisible(hint, queue)
    if hint:isDestroyed() then
        EnemyDamageUpdates.Detach(hint)
        return
    end
    if queue ~= nil then
        if not hint:isLayerHierarchyVisible() then
            queue.hidden[hint] = true
            return
        end
        queue.hidden[hint] = nil
    end
    hint:_refreshOverlay()
end

---@param hint  Source.MapActors.EnemyDamageText
---@param queue Source.MapActors.EnemyDamageUpdates.Queue | nil
local function refresh(hint, queue)
    -- Keep the error isolation of a normal Actor callback, including on first display.
    local ok, failure = xpcall(refreshVisible, debug.traceback, hint, queue)
    if not ok then
        EnemyDamageUpdates.Request(hint)
        Logging.error("EnemyDamageText refresh failed: %s", failure)
    end
end

---@param gameMap GameMap
local function flush(gameMap)
    local queue = queues[gameMap]
    if queue == nil then
        return
    end
    local pending = queue.pending
    if pending == nil then
        return
    end
    if queue.all then
        for hint in pairs(queue.members) do
            pending[hint] = true
        end
        queue.all = false
    end
    queue.pending = nil
    for hint in pairs(pending) do
        if maps[hint] == gameMap then
            refresh(hint, queue)
        end
    end
end

---@param gameMap GameMap
---@param queue   Source.MapActors.EnemyDamageUpdates.Queue
---@return Source.MapActors.EnemyDamageUpdates.Hints
local function schedule(gameMap, queue)
    if queue.pending == nil then
        queue.pending = hintSet()
        gameMap:requestRenderUpdate(flush)
    end
    return queue.pending
end

function EnemyDamageUpdates.Request(hint)
    local gameMap = maps[hint]
    if gameMap ~= nil then
        schedule(gameMap, queues[gameMap])[hint] = true
    end
end

---@param gameMap GameMap
local function requestMap(gameMap)
    local queue = queues[gameMap]
    if queue == nil or queue.all then
        return
    end
    schedule(gameMap, queue)
    queue.all = true
end

function EnemyDamageUpdates.RequestAll()
    for gameMap in pairs(queues) do
        requestMap(gameMap)
    end
end

---@param owner Engine.Actor
local function requestChildren(owner)
    local dependents = children[owner]
    if dependents ~= nil then
        for hint in pairs(dependents) do
            EnemyDamageUpdates.Request(hint)
        end
    end
end

---@param hint    Source.MapActors.EnemyDamageText
---@param gameMap GameMap | nil
local function bindMap(hint, gameMap)
    local previous = maps[hint]
    if previous ~= nil then
        local queue = queues[previous]
        queue.members[hint] = nil
        queue.hidden[hint] = nil
        if queue.pending ~= nil then
            queue.pending[hint] = nil
        end
        if not bool(queue.members) then
            previous:cancelRenderUpdate(flush)
            queues[previous] = nil
        end
    end
    maps[hint] = gameMap
    if gameMap ~= nil then
        local queue = queues[gameMap]
        if queue == nil then
            queue = { members = hintSet(), hidden = hintSet(), all = false }
            queues[gameMap] = queue
        end
        queue.members[hint] = true
    end
end

---@param actor Engine.Actor
local function onVisualChanged(actor)
    requestChildren(actor)
    local gameMap = maps[actor]
    if gameMap == nil and not awaitingMap[actor] then
        return
    end
    ---@cast actor Source.MapActors.EnemyDamageText
    if actor:isDestroyed() then
        EnemyDamageUpdates.Detach(actor)
        return
    end
    local currentMap = actor:getMap()
    ---@cast currentMap GameMap | nil
    local parent = actor:getParent()
    local moved = currentMap ~= gameMap
    local reparented = parent ~= parents[actor]
    if moved then
        awaitingMap[actor] = currentMap == nil or nil
        bindMap(actor, currentMap)
    end
    if reparented then
        bindParent(actor, parent)
    end
    if moved or reparented or actor.visible ~= actor._overlayVisible then
        EnemyDamageUpdates.Request(actor)
    end
end

---@param owner any
local function onRevisionChanged(owner)
    requestChildren(owner)
    for gameMap in pairs(queues) do
        if rawequal(owner, gameMap:getPlayer()) then
            requestMap(gameMap)
        end
    end
end

---@param event Source.MapActors.EnemyDamageUpdates.PlayerEvent
local function onPlayerChanged(event)
    if event.kind == PlayerChangeKind.Inventory then
        onRevisionChanged(event.owner)
    end
end

local function onLayerShown()
    for _, queue in pairs(queues) do
        for hint in pairs(queue.hidden) do
            EnemyDamageUpdates.Request(hint)
        end
    end
end

function EnemyDamageUpdates.ReleaseMap(gameMap)
    local queue = queues[gameMap]
    if queue ~= nil then
        for hint in pairs(queue.members) do
            EnemyDamageUpdates.Detach(hint)
        end
    end
end

local function subscribe()
    tokens = {
        Engine.subscribe(MapEventKey.ActorVisualChanged, onVisualChanged),
        Engine.subscribe(MapEventKey.AbilitySystemRevisionChanged, onRevisionChanged),
        Engine.subscribe(MapEventKey.RenderScaleChanged, EnemyDamageUpdates.RequestAll),
        Engine.subscribe(MapEventKey.TileLayerShown, onLayerShown),
        Engine.subscribe(MapEventKey.PlayerChanged, requestMap),
        Engine.subscribe(MotaEventKey.PlayerChanged, onPlayerChanged)
    }
end

function EnemyDamageUpdates.Detach(hint)
    if maps[hint] == nil and not awaitingMap[hint] then
        return
    end
    for _, field in ipairs(monitoredFields) do
        Class.unmonitor(hint, field, monitorID)
    end
    awaitingMap[hint] = nil
    bindParent(hint, nil)
    bindMap(hint, nil)
    if not bool(queues) and not bool(awaitingMap) then
        for _, token in ipairs(tokens) do
            Engine.unsubscribe(token)
        end
        tokens = {}
    end
end

function EnemyDamageUpdates.Attach(hint)
    EnemyDamageUpdates.Detach(hint)
    if #tokens == 0 then
        subscribe()
    end
    local gameMap = hint:getMap()
    ---@cast gameMap GameMap | nil
    awaitingMap[hint] = gameMap == nil or nil
    bindMap(hint, gameMap)
    bindParent(hint, hint:getParent())
    local function requestRefresh()
        EnemyDamageUpdates.Request(hint)
    end
    for _, field in ipairs(monitoredFields) do
        Class.monitor(hint, field, requestRefresh, nil, false, monitorID)
    end
    refresh(hint, gameMap and queues[gameMap])
end

return EnemyDamageUpdates
