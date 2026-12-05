---@meta Source.Scenes.SceneMap.VirtualJoystick.Controller

---@class Source.Scenes.SceneMap.VirtualJoystick.Controller: Internal.UIBase.UiController
---@field ui                 Internal.UI.VirtualJoystick
---@field new                fun(): Source.Scenes.SceneMap.VirtualJoystick.Controller
---@field private _source    "touch" | "mouse" | nil
---@field private _thumbRest sf.Vector2f
local Controller = {}

function Controller:bind() end

---@private
function Controller:resetPointer() end

function Controller:hide() end

---@return sf.Vector2i | nil
function Controller:readMoveOffset() end

return Controller
