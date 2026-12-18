local Net = {}
---@type table<string, LudorkServer.ModuleDefinition<table<string, function>>>
local modules = {}
local order = {}
local started = false
---@type table<string, LudorkServer.Session | nil>
local sessions = {}
local nextTimer = 0
---@type table<integer, { callback: fun(context: LudorkServer.Context), repeating: boolean } | nil>
local timers = {}

local function validName(name)
    return type(name) == "string" and #name > 0 and #name <= 128 and name:match("^[%w._-]+$")
end

function Net.RegisterModule(name, definition)
    assert(not started, "Register network modules during initialisation.")
    assert(validName(name), "A module name is required.")
    assert(modules[name] == nil, "The module is already registered.")
    assert(type(definition) == "table", "A module definition is required.")
    for _, key in ipairs({ "Snapshot", "OnConnect", "OnDisconnect", "OnTick", "OnStart", "OnMessage", "OnVMLost" }) do
        assert(definition[key] == nil or type(definition[key]) == "function", key .. " must be a function.")
    end
    local interval = definition.TickIntervalMs
    if interval ~= nil then
        assert(type(interval) == "number" and math.type(interval) == "integer"
                and interval >= 1 and interval <= 2147483647, "Invalid TickIntervalMs.")
    end
    assert(
        definition.AllowAnonymous == nil or type(definition.AllowAnonymous) == "boolean",
        "AllowAnonymous must be a boolean."
    )
    for _, field in ipairs({ "Rpc", "Send" }) do
        local handlers = definition[field]
        assert(handlers == nil or type(handlers) == "table", field .. " must be a table.")
        for key, value in pairs(handlers or {}) do
            assert(validName(key) and type(value) == "function", field .. " entries must be named functions.")
        end
    end
    ---@cast definition LudorkServer.ModuleDefinition<table<string, function>>
    modules[name] = definition
    order[#order + 1] = name
end

local function addSession(session)
    sessions[session.sessionId] = {
        SessionId = session.sessionId,
        PeerAddress = session.peerAddress,
        ClientAddress = session.clientAddress,
        AccountId = session.accountId
    }
end

function Net.Setup(online)
    started = true
    for _, session in ipairs(online) do
        addSession(session)
    end
    local registered = {}
    for name, definition in pairs(modules) do
        registered[name] = {
            interval = definition.OnTick and (definition.TickIntervalMs or 50) or 0,
            allowAnonymous = definition.AllowAnonymous == true
        }
    end
    return registered
end

function Net.BindSessionAccount(sessionId, accountId)
    local session = sessions[sessionId]
    if session then session.AccountId = accountId end
end

function Net.GetSession(sessionId)
    local session = sessions[sessionId]
    if session then
        return {
            SessionId = sessionId,
            PeerAddress = session.PeerAddress,
            ClientAddress = session.ClientAddress,
            AccountId = session.AccountId
        }
    end
end

function Net.ListSessions()
    local result = {}
    for id in pairs(sessions) do
        result[#result + 1] = Net.GetSession(id)
    end
    return result
end

---@param request LudorkServer.Request
---@param module  string
---@return LudorkServer.Context
local function contextFor(request, module)
    local context = {
        SessionId = request.sessionId,
        ModuleName = module,
        ProjectName = request.projectName,
        PeerAddress = request.peerAddress,
        VMId = request.vmId,
        AccountId = request.accountId,
        ClientAddress = request.clientAddress,
        Crypto = {},
        Storage = {}
    }
    local owner = coroutine.running()
    local function check()
        assert(coroutine.running() == owner, "The context belongs to a different invocation.")
    end
    ---@param name LudorkServer.HostOperation
    ---@param ...  LudorkServer.Value
    ---@return LudorkServer.Value
    local function hostCall(name, ...)
        check()
        ---@type LudorkServer.HostResult
        ---@diagnostic disable-next-line: await-in-sync -- The host always dispatches on its own resumable thread.
        local response = coroutine.yield(name, ...)
        if not response.ok then
            error(
                { code = response.code, message = response.message, retryAfterSeconds = response.retryAfterSeconds }, 0
            )
        end
        ---@cast response LudorkServer.HostSuccess
        return response.data
    end
    for _, name in ipairs(
        { "AccountExists", "ListAccounts", "ListAccountsPage", "ReadField", "ListFields", "WriteField", "WriteBatch" }
    ) do
        context.Storage[name] = function (_, ...)
            return hostCall(name, ...)
        end
    end
    for name, operation in pairs({
        RandomBytes = "Crypto.RandomBytes",
        PasswordHash = "Crypto.PasswordHash",
        PasswordVerify = "Crypto.PasswordVerify",
        HmacSha256 = "Crypto.HmacSha256",
        TimingSafeEqual = "Crypto.TimingSafeEqual"
    }) do
        context.Crypto[name] = function (_, ...)
            return hostCall(operation, ...)
        end
    end
    function context.BindAccount(_, accountId)
        hostCall("BindAccount", accountId)
        context.AccountId = accountId
    end
    function context.WithLocks(_, keys, callback)
        hostCall("Acquire", keys)
        local result = table.pack(pcall(callback))
        hostCall("Release")
        if not result[1] then error(result[2], 0) end
        return table.unpack(result, 2, result.n)
    end
    local function emit(kind, targets, event, ...)
        check()
        __QueueEvent(kind, targets, module, event, ...)
    end
    function context.Notify(_, event, ...)
        emit("send", { request.sessionId }, event, ...)
    end
    function context.Send(_, sessionId, event, ...)
        assert(type(sessionId) == "string", "Expected a session ID.")
        emit("send", { sessionId }, event, ...)
    end
    function context.Broadcast(_, event, ...)
        emit("broadcast", {}, event, ...)
    end
    function context.JoinChannel(_, channel, sessionId)
        emit("join", { channel, sessionId or request.sessionId }, "")
    end
    function context.LeaveChannel(_, channel, sessionId)
        emit("leave", { channel, sessionId or request.sessionId }, "")
    end
    function context.Publish(_, channel, event, ...)
        emit("publish", { channel }, event, ...)
    end
    function context.PublishMany(_, channels, event, ...)
        emit("publish", channels, event, ...)
    end
    function context.Multicast(_, recipients, event, ...)
        emit("multicast", recipients, event, ...)
    end
    local function schedule(ms, callback, repeating)
        assert(type(callback) == "function", "A timer callback is required.")
        nextTimer = nextTimer + 1
        local id = nextTimer
        hostCall("Schedule", id, ms, repeating, module)
        timers[id] = { callback = callback, repeating = repeating }
        return id
    end
    function context.After(_, ms, callback)
        return schedule(ms, callback, false)
    end
    function context.Every(_, ms, callback)
        return schedule(ms, callback, true)
    end
    function context.CancelTimer(_, id)
        hostCall("CancelTimer", id)
        timers[id] = nil
    end
    function context.CreateVM(_, id, entry, names, data)
        hostCall("CreateVM", id, entry, names, data)
    end
    function context.BindSession(_, id, sessionId)
        hostCall("BindSession", id, sessionId or request.sessionId)
    end
    function context.UnbindSession(_, id, sessionId)
        hostCall("UnbindSession", id, sessionId or request.sessionId)
    end
    function context.DestroyVM(_, id)
        hostCall("DestroyVM", id)
    end
    function context.Post(_, id, destination, data)
        hostCall("Post", id, destination, data)
    end
    ---@cast context LudorkServer.Context
    return context
end

---@param request LudorkServer.Request
function Net.Dispatch(request)
    if request.type == "connect" or request.type == "disconnect" or request.type == "start" or request.type == "lost" then
        if request.type == "connect" then addSession(request) end
        if request.type == "disconnect" then sessions[request.sessionId] = nil end
        for _, name in ipairs(order) do
            local definition = modules[name]
            if request.type == "connect" and definition.OnConnect then
                definition.OnConnect(contextFor(request, name))
            elseif request.type == "disconnect" and definition.OnDisconnect then
                definition.OnDisconnect(contextFor(request, name), assert(request.reason))
            elseif request.type == "start" and definition.OnStart then
                ---@cast request LudorkServer.MessageRequest
                definition.OnStart(contextFor(request, name), request.data)
            elseif request.type == "lost" and definition.OnVMLost then
                definition.OnVMLost(contextFor(request, name), request.source)
            end
        end
        return
    end
    local definition = modules[request.module]
    if definition == nil then
        error({ code = "InvalidArgument", message = "The network module is not registered." }, 0)
    end
    local context = contextFor(request, request.module)
    if request.type == "tick" then
        ---@cast request LudorkServer.TickRequest
        assert(definition.OnTick)(context, request.deltaSeconds)
    elseif request.type == "timer" then
        ---@cast request LudorkServer.TimerRequest
        local timer = timers[request.timerId]
        if timer then
            if not timer.repeating then timers[request.timerId] = nil end
            timer.callback(context)
        end
    elseif request.type == "message" then
        ---@cast request LudorkServer.MessageRequest
        assert(definition.OnMessage)(context, request.source, request.data)
    elseif request.type == "snapshot" then
        ---@cast request LudorkServer.SnapshotRequest
        if definition.Snapshot == nil then
            error({ code = "InvalidArgument", message = "The module does not provide a snapshot." }, 0)
        end
        local snapshot = definition.Snapshot(context, request.params)
        if type(snapshot) ~= "table" then error("Snapshot must return an ordinary table.") end
        return snapshot
    else
        local handlers = definition.Rpc
        if request.type == "send" then handlers = definition.Send end
        local callback = handlers and rawget(handlers, request.name)
        if not callback then
            error({ code = "InvalidArgument", message = "The function is not registered for this call type." }, 0)
        end
        local args = assert(request.args)
        return callback(context, table.unpack(args, 1, args.n))
    end
end

return Net
