---@meta Source.Net.Guest

---@class Source.Net.GuestCredentials
---@field userId string
---@field token  string

local Guest = {}

--- Share one login per connection. Cancelling removes only this caller's completion.
---@param callback fun(errorCode: string | nil)
---@return fun()
function Guest.Authenticate(callback) end

return Guest
