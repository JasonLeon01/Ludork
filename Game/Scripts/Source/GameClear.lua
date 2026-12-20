local Engine = require("Engine")

local GameClear = {}

function GameClear.Run()
    local operation = Engine.AsyncOperation.new()
    operation:complete(true)
    return operation
end

return GameClear
