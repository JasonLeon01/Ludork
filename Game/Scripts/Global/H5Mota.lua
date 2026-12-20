local Engine = require("Engine")
local cjson = require("cjson")

local H5Mota = {}
local bridge = _LUDORK_H5MOTA
---@type Engine.AsyncOperation | nil
local pendingScore

function H5Mota.IsEnabled()
    return bridge.enabled
end

function H5Mota.BeginGame(newGame, difficulty, elapsedMs)
    if not bridge.enabled then
        return
    end
    assert(Class.isInstance(newGame, "boolean"), "newGame must be a boolean")
    assert(difficulty == nil or Class.isInstance(difficulty, "string"), "difficulty must be a string")
    assert(elapsedMs == nil or Class.isInstance(elapsedMs, "number"), "elapsedMs must be a number")
    if elapsedMs == nil or not math.isFinite(elapsedMs) or elapsedMs < 0 then
        elapsedMs = 0
    end
    bridge.beginGame(newGame, difficulty or "", elapsedMs)
end

function H5Mota.EndGame()
    if bridge.enabled then
        bridge.endGame()
    end
end

function H5Mota.GetPlayTime()
    return bridge.enabled and math.floor(bridge.playTime()) or 0
end

local function completed(result)
    local operation = Engine.AsyncOperation.new()
    operation:complete(result)
    return operation
end

---@param value integer
local function integerField(value)
    return tostring(assert(math.tointeger(value), "Expected an integer score field"))
end

function H5Mota.SubmitScore(fields)
    if not bridge.enabled then
        return completed("disabled")
    end
    assert(Class.isInstance(fields.username, "string"), "username must be a string")
    assert(Class.isInstance(fields.ending, "string"), "ending must be a string")
    assert(fields.route == nil or Class.isInstance(fields.route, "string"), "route must be a string")
    if pendingScore ~= nil and pendingScore:getStatus() == Engine.AsyncOperation.PENDING then
        return completed("failed")
    end
    local payload = cjson.encode({
        username = fields.username,
        ending = fields.ending,
        hp = integerField(fields.hp),
        lv = integerField(fields.lv or 0),
        atk = integerField(fields.atk or 0),
        def = integerField(fields.def or 0),
        mdef = integerField(fields.mdef or 0),
        money = integerField(fields.money or 0),
        experience = integerField(fields.experience or 0),
        steps = integerField(fields.steps or 0),
        seed = integerField(fields.seed or 0),
        route = fields.route or "",
    })
    local request = bridge.submit(payload)
    pendingScore = Engine.AsyncOperation.new(function (operation)
        local state = bridge.poll(request)
        if state ~= 0 then
            pendingScore = nil
            operation:complete(state == 1 and "success" or state == 2 and "failed" or "unknown")
        end
    end)
    return pendingScore
end

return H5Mota
