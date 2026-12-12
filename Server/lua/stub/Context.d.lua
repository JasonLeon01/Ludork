---@meta

---@class LudorkServer.FieldResult
---@field found boolean
---@field value LudorkServer.Value

---@class LudorkServer.FieldEntry
---@field key   string
---@field value LudorkServer.Value

---@class LudorkServer.FieldPage
---@field entries    LudorkServer.FieldEntry[]
---@field nextCursor string | nil

---@class LudorkServer.Storage
local Storage = {}

---@param account string
---@return boolean
function Storage:AccountExists(account) end

--- Return all eligible accounts in UTF-8 byte order when sampleCount is nil or zero.
--- A positive count samples distinct accounts, capped at the number of eligible accounts.
---@param sampleCount    integer | nil
---@param categoryFilter string | nil
---@return string[]
function Storage:ListAccounts(sampleCount, categoryFilter) end

---@param account  string
---@param category string
---@param field    string
---@return LudorkServer.FieldResult
function Storage:ReadField(account, category, field) end

--- Return fields in descending UTF-8 byte order, excluding beforeKey and earlier pages.
--- A nil limit selects 50 entries; explicit limits must be from 1 through 100.
---@param account   string
---@param category  string
---@param beforeKey string | nil
---@param limit     integer | nil
---@return LudorkServer.FieldPage
function Storage:ListFields(account, category, beforeKey, limit) end

--- Persist an ordinary Lua value. A nil value removes the field.
--- Available to main VM handlers except snapshots.
---@param account  string
---@param category string
---@param field    string
---@param value    LudorkServer.Value
---@return nil
function Storage:WriteField(account, category, field, value) end

--- Return an ascending UTF-8 page, excluding the cursor.
---@param categoryFilter string | nil
---@param after          string | nil
---@param limit          integer | nil
---@return { accounts: string[], nextCursor: string | nil }
function Storage:ListAccountsPage(categoryFilter, after, limit) end

---@class LudorkServer.Crypto
local Crypto = {}

---@param length integer 1–4096
---@return string
function Crypto:RandomBytes(length) end

---@param password string
---@return string
function Crypto:PasswordHash(password) end

---@param password string
---@param hash     string
---@return boolean
function Crypto:PasswordVerify(password, hash) end

--- Returns the raw 32-byte MAC using a host-managed key.
---@param keyName string
---@param message string
---@return string
function Crypto:HmacSha256(keyName, message) end

--- Different lengths return false. Equal lengths are compared in constant time.
---@param left  string
---@param right string
---@return boolean
function Crypto:TimingSafeEqual(left, right) end

---@class LudorkServer.Context
---@field AccountId?    string
---@field ClientAddress string
---@field Crypto        LudorkServer.Crypto
---@field SessionId     string
---@field VMId          string               Empty in the main VM.
---@field ModuleName    string
---@field ProjectName   string
---@field PeerAddress   string
---@field Storage       LudorkServer.Storage
local Context = {}

--- Bind this connection after authentication in a main VM RPC. The identity is fixed until disconnect.
---@param accountId string
function Context:BindAccount(accountId) end

--- Queue a named event for this caller in the current module.
--- Events are sent only after the handler succeeds, to currently connected sessions.
--- Snapshot handlers cannot send events. Events never refresh client proxy snapshots.
---@param event string
---@param ...   LudorkServer.Value
function Context:Notify(event, ...) end

--- Queue a named event for an online session in the current module.
--- Delivery follows the same rules as Notify; disconnected recipients have no replay queue.
---@param sessionId string
---@param event     string
---@param ...       LudorkServer.Value
function Context:Send(sessionId, event, ...) end

--- Queue a named event for all online sessions visible to this VM in the current module.
--- Delivery follows the same rules as Notify.
---@param event string
---@param ...   LudorkServer.Value
function Context:Broadcast(event, ...) end

---@class LudorkServer.StorageChange
---@field account  string
---@field category string
---@field field    string
---@field value?   LudorkServer.Value

--- Commit up to 256 distinct fields in up to 64 category files within this project.
--- A missing value deletes the field. Only writable main VM handlers can commit a batch.
---@param changes LudorkServer.StorageChange[]
---@return nil
function Storage:WriteBatch(changes) end

--- Acquire all distinct keys within this VM until callback returns or fails, including during I/O.
--- Nested acquisitions are not supported.
---@generic T
---@param keys     string[]
---@param callback fun(): T
---@return T
function Context:WithLocks(keys, callback) end

---@param channel    string
---@param sessionId? string Defaults to the current session.
function Context:JoinChannel(channel, sessionId) end

---@param channel    string
---@param sessionId? string Defaults to the current session.
function Context:LeaveChannel(channel, sessionId) end

---@param channel string
---@param event   string
---@param ...     LudorkServer.Value
function Context:Publish(channel, event, ...) end

--- Send once to each member of the union of the selected channels.
---@param channels string[]
---@param event    string
---@param ...      LudorkServer.Value
function Context:PublishMany(channels, event, ...) end

---@param recipients string[]
---@param event      string
---@param ...        LudorkServer.Value
function Context:Multicast(recipients, event, ...) end

--- Schedule a callback with a fresh context and no calling session.
---@param ms       integer
---@param callback fun(context: LudorkServer.Context)
---@return integer
function Context:After(ms, callback) end

--- Repeat without overlapping invocations or replaying missed periods.
---@param ms       integer
---@param callback fun(context: LudorkServer.Context)
---@return integer
function Context:Every(ms, callback) end

---@param id integer
function Context:CancelTimer(id) end

--- Start a child VM with a project-relative Lua entry and a set of routed modules.
---@param id    string
---@param entry string
---@param names string[]
---@param data? LudorkServer.Value
function Context:CreateVM(id, entry, names, data) end

---@param id         string
---@param sessionId? string
function Context:BindSession(id, sessionId) end

---@param id         string
---@param sessionId? string
function Context:UnbindSession(id, sessionId) end

---@param id string
function Context:DestroyVM(id) end

--- Post a control message to a module in a child VM or to the main VM (empty ID).
---@param id          string
---@param destination string
---@param data?       LudorkServer.Value
function Context:Post(id, destination, data) end
