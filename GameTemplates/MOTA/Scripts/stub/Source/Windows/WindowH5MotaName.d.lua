---@meta

---@class Source.Windows.WindowH5MotaName.Controller: Internal.UIBase.UiController
---@field host       Source.Windows.WindowH5MotaName
---@field ui         Internal.UI.WindowH5MotaName
---@field _operation Engine.AsyncOperation | nil
local Controller = {}

---@return Engine.FunctionalBase[]
function Controller:getFocusControls() end

function Controller:bind() end

function Controller:refresh() end

function Controller:refreshLocale() end

--- Request an h5mota signature, returning the trimmed text, an empty string for anonymous or nil for cancel.
---@return Engine.AsyncOperation
function Controller:open() end

---@param kwargs Engine.UiInputEventArguments
function Controller:onKeyDown(kwargs) end

---@param kwargs Engine.UiInputEventArguments
---@return boolean
function Controller:onMouseButtonDown(kwargs) end

---@param control Engine.FunctionalBase
function Controller:handleKeyDown(control) end

function Controller:confirm() end

function Controller:onReturn() end

---@param signature string | nil
function Controller:close(signature) end

function Controller:dismiss() end

function Controller:dispose() end
