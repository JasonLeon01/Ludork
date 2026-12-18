---@meta

---@alias LudorkServer.Key boolean | number | string
---@alias LudorkServer.Value nil | boolean | number | string | table<LudorkServer.Key, LudorkServer.Value>
---@alias LudorkServer.Table table<LudorkServer.Key, LudorkServer.Value>

---@class LudorkServer.Arguments: table<integer, LudorkServer.Value>
---@field n integer

---@class LudorkServer.RequestBase
---@field accountId?    string
---@field clientAddress string
---@field vmId          string
---@field module        string
---@field sessionId     string
---@field projectName   string
---@field peerAddress   string

---@class LudorkServer.SnapshotRequest: LudorkServer.RequestBase
---@field id     string
---@field type   "snapshot"
---@field params LudorkServer.Value

---@class LudorkServer.RpcRequest: LudorkServer.RequestBase
---@field id   string
---@field type "rpc"
---@field name string
---@field args LudorkServer.Arguments

---@class LudorkServer.SendRequest: LudorkServer.RequestBase
---@field type "send"
---@field name string
---@field args LudorkServer.Arguments

---@class LudorkServer.SessionRequest: LudorkServer.RequestBase
---@field type    "connect" | "disconnect"
---@field reason? string

---@class LudorkServer.TickRequest: LudorkServer.RequestBase
---@field type         "tick"
---@field deltaSeconds number

---@class LudorkServer.TimerRequest: LudorkServer.RequestBase
---@field type    "timer"
---@field timerId integer

---@class LudorkServer.MessageRequest: LudorkServer.RequestBase
---@field type   "message" | "start"
---@field source string
---@field data   LudorkServer.Value

---@class LudorkServer.LostRequest: LudorkServer.RequestBase
---@field type   "lost"
---@field source string

---@alias LudorkServer.Request LudorkServer.SnapshotRequest | LudorkServer.RpcRequest | LudorkServer.SendRequest | LudorkServer.SessionRequest | LudorkServer.TickRequest | LudorkServer.TimerRequest | LudorkServer.MessageRequest | LudorkServer.LostRequest
---@alias LudorkServer.HostOperation "AccountExists" | "ListAccounts" | "ReadField" | "ListFields" | "WriteField" | "ListAccountsPage" | "BindAccount" | "Crypto.RandomBytes" | "Crypto.PasswordHash" | "Crypto.PasswordVerify" | "Crypto.HmacSha256" | "Crypto.TimingSafeEqual" | "WriteBatch" | "Acquire" | "Release" | "Schedule" | "CancelTimer" | "Post" | "CreateVM" | "BindSession" | "UnbindSession" | "DestroyVM"

---@class LudorkServer.HostResultBase
---@field type   "host_result"
---@field hostId integer

---@class LudorkServer.HostSuccess: LudorkServer.HostResultBase
---@field ok   true
---@field data LudorkServer.Value

---@class LudorkServer.HostFailure: LudorkServer.HostResultBase
---@field ok                false
---@field code              string
---@field message           string
---@field retryAfterSeconds integer | nil

---@alias LudorkServer.HostResult LudorkServer.HostSuccess | LudorkServer.HostFailure

---@param kind    "send" | "multicast" | "publish" | "broadcast" | "join" | "leave"
---@param targets string[]
---@param module  string
---@param event   string
---@param ...     LudorkServer.Value
function __QueueEvent(kind, targets, module, event, ...) end
