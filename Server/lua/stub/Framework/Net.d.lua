---@meta Framework.Net

---@alias LudorkServer.RpcHandler fun(context: LudorkServer.Context, ...: LudorkServer.Value)
---@alias LudorkServer.SnapshotHandler fun(context: LudorkServer.Context, params: LudorkServer.Value): LudorkServer.Table

---@class LudorkServer.ModuleDefinition<Rpc: table<string, function>>
---@field Snapshot        LudorkServer.SnapshotHandler | nil
---@field Rpc             Rpc | nil
---@field OnStart?        fun(context: LudorkServer.Context, data: LudorkServer.Value)
---@field OnConnect?      fun(context: LudorkServer.Context)
---@field OnDisconnect?   fun(context: LudorkServer.Context, reason: string)
---@field OnTick?         fun(context: LudorkServer.Context, deltaSeconds: number)
---@field TickIntervalMs? integer
---@field OnMessage?      fun(context: LudorkServer.Context, source: string, data: LudorkServer.Value)
---@field OnVMLost?       fun(context: LudorkServer.Context, id: string)

---@class LudorkServer.Session
---@field SessionId   string
---@field PeerAddress string

local Net = {}

--- Register a unique module during project initialisation.
--- Module and RPC names contain 1 to 128 ASCII letters, digits, dots, underscores or hyphens.
--- Snapshot returns a fresh ordinary Lua table; its handler cannot write storage or send events.
--- RPC handlers receive positional arguments with nil positions preserved; their return values are discarded.
---@generic Rpc: table<string, function>
---@param name       string
---@param definition LudorkServer.ModuleDefinition<Rpc>
function Net.RegisterModule(name, definition) end

--- Host dispatch entry point. Project logic registers modules instead of calling this directly.
--- Only snapshots return an encoded value. Errors propagate to the host.
---@param request LudorkServer.Request
---@return string | nil
function Net.Dispatch(request) end

--- Return a copy of a session visible to this VM.
---@param sessionId string
---@return LudorkServer.Session | nil
function Net.GetSession(sessionId) end

---@return LudorkServer.Session[]
function Net.ListSessions() end

--- Internal bootstrap hook.
---@param online { sessionId: string, peerAddress: string } []
---@return table<string, integer>
function Net.Setup(online) end

return Net
