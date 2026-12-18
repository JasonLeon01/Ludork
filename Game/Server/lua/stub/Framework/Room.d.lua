---@meta Framework.Room

---@class LudorkServer.Room
local Room = {}

--- Create a room using a project channel dedicated to this room.
--- The in-memory roster changes immediately. Channel operations commit with the handler.
---@param channel string
---@return LudorkServer.Room
function Room.New(channel) end

--- Join the room and queue the channel subscription. Repeated joins return false.
---@param context   LudorkServer.Context
---@param sessionId string
---@return boolean
function Room:Join(context, sessionId) end

--- Remove a member and queue the unsubscribe. Also call this when a member disconnects.
---@param context   LudorkServer.Context
---@param sessionId string
---@return boolean removed
function Room:Leave(context, sessionId) end

---@param sessionId string
---@return boolean
function Room:Has(sessionId) end

---@return integer
function Room:Count() end

--- Return a new array of member IDs in unspecified order.
---@return string[]
function Room:Members() end

--- Queue one channel event, including the caller if subscribed.
---@param context LudorkServer.Context
---@param event   string
---@param ...     LudorkServer.Value
function Room:Broadcast(context, event, ...) end

--- Unsubscribe the roster, empty the room and prevent future joins and broadcasts.
---@param context LudorkServer.Context
function Room:Close(context) end

return Room
