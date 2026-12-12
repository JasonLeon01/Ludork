---@class LudorkServer.RoomImpl
---@field channel string
---@field members table<string, boolean>
---@field count   integer
---@field closed  boolean
local Room = {}
Room.__index = Room

function Room.New(channel)
    assert(
        type(channel) == "string" and #channel >= 1 and #channel <= 128 and channel ~= "." and channel ~= ".."
            and utf8.len(channel) and not channel:find("[%z\1-\31\127]"), "Invalid room channel."
    )
    return setmetatable({ channel = channel, members = {}, count = 0, closed = false }, Room)
end

function Room:Join(context, sessionId)
    assert(not self.closed, "The room is closed.")
    assert(type(sessionId) == "string" and #sessionId > 0, "A session ID is required.")
    if self.members[sessionId] then
        return false
    end
    context:JoinChannel(self.channel, sessionId)
    self.members[sessionId] = true
    self.count = self.count + 1
    return true
end

function Room:Leave(context, sessionId)
    if not self.members[sessionId] then
        return false
    end
    context:LeaveChannel(self.channel, sessionId)
    self.members[sessionId] = nil
    self.count = self.count - 1
    return true
end

function Room:Has(sessionId)
    return self.members[sessionId] == true
end

function Room:Count()
    return self.count
end

function Room:Members()
    local result = {}
    for sessionId in pairs(self.members) do
        result[#result + 1] = sessionId
    end
    return result
end

function Room:Broadcast(context, event, ...)
    assert(not self.closed, "The room is closed.")
    context:Publish(self.channel, event, ...)
end

function Room:Close(context)
    for sessionId in pairs(self.members) do
        context:LeaveChannel(self.channel, sessionId)
    end
    self.members = {}
    self.count = 0
    self.closed = true
end

return Room
