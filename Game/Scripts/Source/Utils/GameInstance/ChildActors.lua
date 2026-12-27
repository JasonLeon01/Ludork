local Engine = require("Engine")

local ChildActors = {}
local PLAYER_CHILD_PREFIX = "PLAYER/child/"

---@type table<GameMap, { game: Source.GameInstance.GameInstance, path: string }>
local maps = setmetatable({}, { __mode = "k" })

---@type table<Engine.Actor, Source.GameInstance.PlayerChildren>
local players = setmetatable({}, { __mode = "k" })

local function rootOf(actor)
    local parent = actor:getParent()
    while parent ~= nil do
        actor = parent
        parent = actor:getParent()
    end
    return actor
end

local function validChildPath(path)
    return bool(path) and path:sub(1, 1) ~= "/" and path:sub(-1) ~= "/" and path:find("//", 1, true) == nil
end

local function childPath(player, tag)
    local rootTag = player:getMapTag()
    if not bool(rootTag) then
        return nil
    end
    local prefix = rootTag .. "/child/"
    if #tag > #prefix and tag:sub(1, #prefix) == prefix then
        local suffix = tag:sub(#prefix + 1)
        local path = suffix:gsub("/child/", "/")
        if validChildPath(path) and path:gsub("/", "/child/") == suffix then
            return path
        end
    end
    return nil
end

function ChildActors.IsLegacyPlayerTag(tag)
    return tag:sub(1, #PLAYER_CHILD_PREFIX) == PLAYER_CHILD_PREFIX
end

function ChildActors.BindMap(map, game, path)
    maps[map] = { game = game, path = path }
end

function ChildActors.RestorePlayer(player, saved)
    ---@type Source.GameInstance.PlayerChildren
    local records = {}
    if saved ~= nil then
        assert(Class.isInstance(saved, "table"), "Player childActors must be an object")
        for path, record in pairs(saved) do
            assert(
                Class.isInstance(path, "string") and validChildPath(path),
                "Invalid player child Actor path: " .. tostring(path)
            )
            assert(Class.isInstance(record, "table"), "Invalid player child Actor record: " .. path)
            local offset = record.relativePosition
            if record.destroyed == true then
                assert(offset == nil, "Destroyed player child Actor cannot have a position: " .. path)
                records[path] = { destroyed = true }
            else
                assert(record.destroyed == nil and Class.isInstance(offset, "table")
                        and #offset == 2 and math.isFinite(offset[1])
                        and math.isFinite(offset[2]), "Invalid player child Actor position: " .. path)
                records[path] = { relativePosition = { offset[1], offset[2] } }
            end
        end
    end
    players[player] = records
end

local function visitChildren(player, parent, records, prune)
    for _, child in ipairs(parent:getChildren()) do
        local path = childPath(player, child:getMapTag())
        if path ~= nil then
            local record = records[path]
            if child:isDestroyed() or record ~= nil and record.destroyed == true then
                records[path] = { destroyed = true }
                if prune then
                    parent:removeChild(child)
                end
            else
                local offset = child:getRelativePosition()
                records[path] = { relativePosition = { offset.x, offset.y } }
                visitChildren(player, child, records, prune)
            end
        end
    end
end

function ChildActors.PreparePlayer(player)
    local records = players[player]
    if records ~= nil then
        visitChildren(player, player, records, true)
    end
end

function ChildActors.SavePlayer(player)
    local records = deepcopy(players[player] or {})
    visitChildren(player, player, records, false)
    for path in pairs(records) do
        local separator = path:find("/", 1, true)
        while separator ~= nil do
            local ancestor = records[path:sub(1, separator - 1)]
            if ancestor ~= nil and ancestor.destroyed == true then
                records[path] = nil
                break
            end
            separator = path:find("/", separator + 1, true)
        end
    end
    if bool(records) then
        return records
    end
    return nil
end

function ChildActors.IsPlayerChild(actor)
    if actor:getParent() == nil then
        return false
    end
    local player = rootOf(actor)
    return players[player] ~= nil and childPath(player, actor:getMapTag()) ~= nil
end

function ChildActors.RecordDestroyed(actor, tag)
    if actor == nil then
        return false
    end
    local player = rootOf(actor)
    local path = childPath(player, tag)
    if path == nil or players[player] == nil then
        return false
    end
    players[player][path] = { destroyed = true }
    return true
end

function ChildActors.RestoreOffset(map, owner, tag, offset)
    if not bool(tag) then
        return offset
    end
    local root = rootOf(owner)
    local records = players[root]
    if records ~= nil then
        local path = childPath(root, tag)
        if path ~= nil then
            local record = records[path]
            if record == nil then
                return offset
            end
            if record.destroyed == true then
                return nil
            end
            local position = assert(record.relativePosition)
            return sf.Vector2f.new(position[1], position[2])
        end
    end
    local state = maps[map]
    if state ~= nil then
        if table.contains(state.game:getDestroyedActors(state.path), tag) then
            return nil
        end
        local position = state.game:getActorPositions(state.path)[tag]
        if position ~= nil then
            local cellSize = Engine.GetCellSize()
            return sf.Vector2f.new(position.x * cellSize, position.y * cellSize) - owner:getPosition()
        end
    end
    return offset
end

return ChildActors
