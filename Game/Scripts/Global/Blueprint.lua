local Engine = require("Engine")
local cjson = require("cjson")

local Runtime = { Null = cjson.null }
local functions = setmetatable({}, { __mode = "k" })
local commonFunctions = setmetatable({}, { __mode = "k" })
local literalCopiers = setmetatable({}, { __mode = "k" })
local preparedClasses = setmetatable({}, { __mode = "k" })

---@class Global.Blueprint.Debugger
---@field Program  fun(key: string, source: string, metadata: string): string
---@field Parent   fun(entering: boolean)
---@field Suspend  fun(context: integer, operation: Engine.AsyncOperation): integer?
---@field Complete fun(invocation: integer, operation: Engine.AsyncOperation)
---@field Abort    fun(context: integer)

---@type Global.Blueprint.Debugger?
local debugger = package.loaded["Ludork.BlueprintDebug"]

---@class Global.Blueprint.Frame
---@field id           integer
---@field key          string
---@field owner        any
---@field locals       table<string, any>
---@field classType?   Class.ClassType<any>
---@field locks?       table<string, Global.Blueprint.Frame>
---@field parameters?  string[]
---@field arguments?   table
---@field completion?  fun()
---@field active       integer
---@field pending      integer
---@field steps        integer
---@field actorOwner?  boolean
---@field synchronous? boolean
---@field cancelled?   boolean
---@field finished?    boolean
---@field loops?       function[]

local runningThread = coroutine.running
---@type Global.Blueprint.Frame?
local mainFrame
---@type table<thread, Global.Blueprint.Frame?>
local contexts = setmetatable({}, { __mode = "k" })
local serial = 0

local function current()
    local thread, main = runningThread()
    if main then
        return mainFrame
    end
    return contexts[thread]
end

local function memberSegment(member)
    if member == "." or member == ".." then
        return (member:gsub("%.", "%%2E"))
    end
    return (member:gsub("%%", "%%25"):gsub("/", "%%2F"):gsub("\\", "%%5C"))
end

local function decode(content, path, prepareOnly)
    assert(Class.isInstance(content, "table"), "Invalid compiledContent in " .. path)
    local binary = Class.isInstance(content.lua, "string")
    ---@type "t" | "b"
    local mode = binary and "b" or "t"
    ---@param field "lua" | "meta"
    ---@return string
    local function sourceOf(field)
        local value = content[field]
        local message = "Invalid compiledContent." .. field .. " in " .. path
        local source
        if binary then
            assert(Class.isInstance(value, "string") and #value > 0, message)
            source = base64.decode(value)
        else
            assert(Class.isInstance(value, "table") and #value > 0 and (value.n == nil or value.n == #value), message)
            for index = 1, #value do
                assert(Class.isInstance(value[index], "string"), message)
            end
            source = table.concat(value, "\n")
        end
        return source
    end
    local function chunk(source, suffix, environment)
        local fn, loadError = load(source, "@" .. path .. suffix, mode, environment)
        assert(fn, loadError)
        return fn
    end
    local metaSource = sourceOf("meta")
    local luaSource = sourceOf("lua")
    if debugger then
        assert(not binary, "Blueprint debugging requires editable source")
        local key = path:sub(1, 5) == "Data/" and path:sub(6) or path:sub(6):gsub("%.", "/")
        luaSource = debugger.Program(key, luaSource, metaSource)
    end
    if prepareOnly then
        preparedClasses[content] = {
            path = path,
            mode = mode,
            metaSource = metaSource,
            luaSource = luaSource,
            meta = chunk(metaSource, "_meta.lua", {}),
            program = chunk(luaSource, ".lua", _G),
        }
        return
    end
    local prepared = preparedClasses[content]
    if prepared ~= nil then
        preparedClasses[content] = nil
        if prepared.path ~= path or prepared.mode ~= mode
            or prepared.metaSource ~= metaSource or prepared.luaSource ~= luaSource then
            prepared = nil
        end
    end
    local metadata = (prepared and prepared.meta or chunk(metaSource, "_meta.lua", {}))()
    assert(Class.isInstance(metadata, "table"), "Expected metadata table")
    local name, info = next(metadata)
    assert(
        Class.isInstance(name, "string") and Class.isInstance(info, "table") and next(metadata, name) == nil,
        "Expected metadata for one type"
    )
    ---@cast info table
    assert(Class.isInstance(info.attrs, "table"), "Missing attribute list in metadata")
    local program = (prepared and prepared.program or chunk(luaSource, ".lua", _G))(Runtime, metadata, debugger)
    assert(Class.isInstance(program, "table"), "Expected Blueprint table")
    if not info.moduleReturn then
        for key, fn in pairs(program) do
            assert(
                Class.isInstance(fn, "function") and info[key] and info[key].type == "function",
                "Invalid generated function " .. tostring(key)
            )
        end
    end
    return program
end

local function loadProgram(content, path)
    local ok, result = pcall(decode, content, path)
    if not ok then
        error("Failed to load " .. path .. ". Run Export. " .. tostring(result), 0)
    end
    return result
end

function Runtime.PrepareClass(content, path)
    if debugger == nil then
        decode(content, path, true)
    end
end

function Runtime.LoadClass(content, path)
    local program = loadProgram(content, path)
    assert(
        program.attrs and program.methods and program.metadata and program.dispatch
            and Class.isInstance(program.components, "table") and Class.isInstance(program.componentOverrides, "table"),
        "Invalid generated class in " .. path .. ". Run Export."
    )
    return program
end

function Runtime.Functions(data, path, memberID)
    local cached = functions[data]
    if cached == nil then
        if memberID then
            path = "Data/General/" .. path .. "/" .. memberSegment(memberID)
        end
        cached = loadProgram(data.compiledContent, path)
        functions[data] = cached
    end
    return cached
end

local function copyFlatTable(source)
    local result = {}
    for key, item in pairs(source) do
        result[key] = item
    end
    return result
end

local function tableCopier(value)
    if Class.isInstance(Class.type(value), "table") then
        return nil
    end
    if getmetatable(value) ~= nil then
        return deepcopy
    end
    for _, item in pairs(value) do
        if Class.isInstance(item, "table") or Class.isInstance(item, "userdata") then
            return deepcopy
        end
    end
    return copyFlatTable
end

function Runtime.Literal(value, schema, module)
    if value == Runtime.Null or value == nil then
        return nil
    end
    local resolved = Engine.resolveTypedDataValue(value, schema, nil, module)
    if Class.isInstance(resolved, "table") then
        literalCopiers[resolved] = tableCopier(resolved)
    elseif Class.isInstance(resolved, "userdata") then
        literalCopiers[resolved] = deepcopy
    end
    return resolved
end

function Runtime.CopyLiteral(value)
    local copier = literalCopiers[value]
    if copier then
        return copier(value)
    end
    return value
end

function Runtime.Input(value, schema, module, receiver)
    if receiver then
        assert(value ~= nil, "Blueprint method requires a receiver")
    end
    if schema ~= "any" then
        Engine.resolveRuntimeTypedValue(value, schema, module)
    end
    return value
end

function Runtime.Cast(value, target)
    ---@type Class.ClassType<any> | nil
    local classType
    if Class.isInstance(target, "string") then
        local Data = require("Global.Data")
        classType = Data.GetClass(target)
    else
        classType = Engine.resolveMetadataType(target)
    end
    assert(classType ~= nil, "Blueprint Cast target is unavailable")
    if Class.isInstance(value, classType) then
        return value
    end
    return nil
end

local function release(frame)
    if frame.locks then
        frame.locks[frame.key] = nil
    end
end

local function stopped(frame)
    return frame.cancelled or frame.finished
end

local function abort(frame)
    if stopped(frame) then
        return
    end
    frame.cancelled = true
    if debugger then
        debugger.Abort(frame.id)
    end
    frame.loops = nil
    frame.completion = nil
    release(frame)
    if frame.pending > 0 then
        assert(Engine.latentManager):discard(frame.id)
        frame.pending = 0
    end
end

local function finish(frame)
    if stopped(frame) or frame.active > 0 or frame.pending > 0 then
        return
    end
    frame.finished = true
    release(frame)
    if frame.completion then
        frame.completion()
    end
end

local scopeMeta = {
    __close = function (scope)
        contexts[runningThread()] = scope.previous
        if not scope.returned then
            scope.frame.active = scope.frame.active - 1
            abort(scope.frame)
        end
    end,
}

local function enter(frame, fn, ...)
    ---@type boolean, any
    local ok, result
    local thread, main = runningThread()
    frame.active = frame.active + 1
    if main then
        local previous = mainFrame
        mainFrame = frame
        ok, result = pcall(fn, ...)
        mainFrame = previous
    else
        local scope <close> = setmetatable({ frame = frame, previous = contexts[thread] }, scopeMeta)
        contexts[thread] = frame
        ok, result = pcall(fn, ...)
        scope.returned = true
    end
    frame.active = frame.active - 1
    if not ok then
        abort(frame)
        error(result, 0)
    end
    finish(frame)
    return result
end

---@return Global.Blueprint.Frame
local function newFrame(owner, key, locals)
    serial = serial + 1
    return { id = serial, owner = owner, key = key, locals = locals or {}, active = 0, pending = 0, steps = 0 }
end

function Runtime.DefineClass(definition, metadata, components, componentOverrides)
    assert(components == nil or Class.isInstance(components, "table"), "Blueprint components must be an array")
    assert(
        componentOverrides == nil or Class.isInstance(componentOverrides, "table"),
        "Blueprint componentOverrides must be an object"
    )
    local _, info = next(metadata)
    local program = {
        attrs = {},
        metadata = info,
        methods = {},
        components = components or {},
        componentOverrides = componentOverrides or {},
    }
    local running = setmetatable({}, { __mode = "k" })
    local function execute(self, key, args, locals, completion)
        local locks = running[self]
        if locks == nil then
            locks = setmetatable({}, { __mode = "v" })
            running[self] = locks
        elseif locks[key] then
            if completion then
                completion()
            end
            return
        end
        local frame = newFrame(self, key, locals)
        frame.classType = program.classType
        frame.locks = locks
        frame.completion = completion
        frame.parameters = info[key].parameters
        frame.arguments = args
        locks[key] = frame
        return enter(frame, definition[key], self, table.unpack(args, 1, #frame.parameters))
    end
    function program.dispatch(self, key, values, locals, completion)
        local args = {}
        for index, name in ipairs(info[key].parameters) do
            if values ~= nil then
                args[index] = values[name]
            end
            if args[index] == nil and locals ~= nil then
                args[index] = locals[name]
            end
        end
        return execute(self, key, args, locals, completion)
    end
    for name, value in pairs(definition) do
        if Class.isInstance(value, "function") then
            assert(info[name] and info[name].type == "event", "Missing event metadata for " .. name)
            program.methods[name] = function (self, ...)
                return execute(self, name, { ... })
            end
        else
            program.attrs[name] = value
        end
    end
    return program
end

function Runtime.Locals()
    local frame = current()
    return frame and frame.locals
end

function Runtime.Owner()
    local frame = current()
    return frame and frame.owner
end

function Runtime.Parent(owner, key, args, locals)
    local frame = assert(current(), "Parent event requires a Blueprint context")
    local eventName = key or frame.key
    local classType = frame.classType or Class.type(owner)
    local context = locals or frame.locals
    local saved = {}
    for index, name in ipairs(frame.parameters or {}) do
        local parameter = "__" .. name .. "__"
        saved[index] = context[parameter]
        context[parameter] = assert(frame.arguments)[index]
    end
    if debugger then
        debugger.Parent(true)
    end
    local previous = mainFrame
    mainFrame = frame
    local ok, result = pcall(Engine.BPBase.ExecuteParentEvent, owner, classType, eventName, args, nil, context)
    mainFrame = previous
    if debugger then
        debugger.Parent(false)
    end
    for index, name in ipairs(frame.parameters or {}) do
        context["__" .. name .. "__"] = saved[index]
    end
    if not ok then
        error(result, 0)
    end
    return result
end

function Runtime.Member(fn, key, eventData)
    local frame = newFrame(eventData, key)
    frame.synchronous = true
    enter(frame, fn, eventData)
end

function Runtime.Common(data, name)
    if commonFunctions[data] == nil then
        local handlers = Runtime.Functions(data, "Data/CommonFunctions/" .. name)
        local fn = handlers.common or handlers[table.orderedStringKeys(handlers)[1]]
        assert(fn, "Common function has no entry: " .. name)
        commonFunctions[data] = function ()
            if current() then
                return fn()
            end
            local result = enter(newFrame(nil, "common"), function ()
                return table.pack(fn())
            end)
            return table.unpack(result, 1, result.n)
        end
    end
    return commonFunctions[data]
end

local function ownerDestroyed(frame)
    return frame.actorOwner and frame.owner:isDestroyed()
end

function Runtime.Step()
    local thread, main = runningThread()
    local frame = mainFrame
    if not main then
        frame = contexts[thread]
    end
    assert(frame, "Missing Blueprint execution context")
    if frame.cancelled or (frame.pending > 0 and ownerDestroyed(frame)) then
        abort(frame)
        return false
    end
    frame.steps = frame.steps + 1
    if frame.steps > 1000000 then
        error("Max steps exceeded in Blueprint event " .. frame.key)
    end
    return true
end

local function resumeLoops(frame, invocation, operation)
    local loops = frame.loops
    while loops and #loops > 0 and frame.pending == 0 and not frame.cancelled do
        local resume = table.remove(loops)
        resume()
    end
    if debugger and invocation then
        debugger.Complete(invocation, operation)
    end
end

function Runtime.CanContinue(operation)
    local frame = assert(current(), "Missing Blueprint execution context")
    if stopped(frame) then
        return false
    end
    if operation:getStatus() == Engine.AsyncOperation.CANCELLED or ownerDestroyed(frame) then
        abort(frame)
        return false
    end
    return true
end

function Runtime.Watch(operation, callback)
    local frame = assert(current(), "Missing Blueprint execution context")
    assert(not frame.synchronous, "General Data cannot wait for asynchronous work")
    assert(Class.isInstance(operation, Engine.AsyncOperation), "Latent node must return an Engine.AsyncOperation")
    if stopped(frame) then
        return operation
    end
    if frame.actorOwner == nil then
        frame.actorOwner = Class.isInstance(frame.owner, Engine.Actor)
    end
    if frame.actorOwner and operation:getStatus() == Engine.AsyncOperation.PENDING then
        frame.owner:trackAsyncOperation(operation)
    end
    frame.pending = frame.pending + 1
    local invocation = debugger and debugger.Suspend(frame.id, operation)
    assert(Engine.latentManager):watch(operation, frame.id, function (value, done, cancelled)
        if stopped(frame) then
            return
        end
        if cancelled or ownerDestroyed(frame) then
            abort(frame)
        elseif done then
            frame.pending = frame.pending - 1
            enter(frame, resumeLoops, frame, invocation, operation)
        else
            enter(frame, callback, value, operation)
        end
    end)
    return operation
end

local function iterate(body, completed, advance, last)
    local frame = assert(current(), "Missing Blueprint execution context")
    local function resume()
        while body and not frame.cancelled do
            local item, index = advance()
            if item == nil then
                break
            end
            last = item
            local depth = frame.loops and #frame.loops or 0
            local firstNewOperation = frame.pending + 1
            body(item, index)
            if frame.pending >= firstNewOperation then
                frame.loops = frame.loops or {}
                table.insert(frame.loops, depth + 1, resume)
                return
            end
        end
        if not frame.cancelled then
            return completed(last)
        end
    end
    return resume()
end

function Runtime.ForLoop(first, last, step, body, completed)
    first = math.floor(first or 0)
    last = math.floor(last or 0)
    step = math.floor(step or 1)
    assert(step ~= 0, "ForLoop step cannot be 0")
    local index = first
    local exhausted = false
    return iterate(body, completed, function ()
        if exhausted or (step > 0 and index > last) or (step < 0 and index < last) then
            return
        end
        local value = index
        index = index + step
        exhausted = (step > 0 and index < value) or (step < 0 and index > value)
        return value
    end, 0
    )
end

local function snapshotForEach(items)
    local values = {}
    local count = 0
    if Class.isInstance(items, list) then
        for _, value in ipairs(items) do
            count = count + 1
            if value ~= cjson.null then
                values[count] = value
            end
        end
        return values, count
    end
    local message = "ForEach requires an array or list"
    assert(Class.isInstance(items, "table"), message)
    local mt = getmetatable(items)
    assert(mt == nil or rawequal(mt, cjson.array_mt) or rawequal(mt, cjson.empty_array_mt), message)
    local length = rawget(items, "n")
    if length ~= nil then
        assert(Class.isInstance(length, "number") and math.type(length) == "integer" and length >= 0, message)
    end
    local size = length or rawlen(items)
    for key, value in next, items do
        if key ~= "n" then
            assert(
                Class.isInstance(key, "number") and math.type(key) == "integer" and key >= 1 and key <= size, message
            )
            count = count + 1
            if value ~= cjson.null then
                values[key] = value
            end
        end
    end
    assert(length ~= nil or count == size, message)
    return values, size
end

function Runtime.ForEach(items, body, completed)
    local values, count = snapshotForEach(items)
    local index = -1
    return iterate(
        body
            and function (i)
                body(values[i + 1], i)
            end,
        function (i)
            return completed(values[i + 1], i)
        end,
        function ()
            index = index + 1
            if index < count then
                return index
            end
        end,
        -1
    )
end

return Runtime
