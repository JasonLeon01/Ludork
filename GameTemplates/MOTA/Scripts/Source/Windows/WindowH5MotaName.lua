local Engine = require("Engine")
local Ui = require("Internal.UIBase.Ui")
local WindowBase = require("Internal.UIBase.WindowBase")
local View = require("Internal.UI.WindowH5MotaName")
local Locale = require("Source.Locale.Core")
local GameSystem = require("Source.System")

local Input = Engine.Input
---@type fun(key: string): string
local LOC = Locale.GetContent

---@class Source.Windows.WindowH5MotaName.Controller
local Controller = {}

Controller.windowOptions = { centered = true, hidden = true, returnButton = true, focusable = true }

function Controller:getFocusControls()
    return { self.host, self.ui.controls.AccountInput, self.ui.controls.CancelButton, self.ui.controls.ContinueButton }
end

function Controller:bind()
    local confirm = self:bindCallback(Controller.confirm)
    local cancel = self:bindCallback(Controller.onReturn)
    local navigate = self:bindCallback(Controller.handleKeyDown)
    local controls = self.ui.controls
    controls.ContinueButton:addClickCallback(confirm)
    controls.ContinueButton:addConfirmCallback(confirm)
    controls.CancelButton:addClickCallback(cancel)
    controls.CancelButton:addConfirmCallback(cancel)
    for _, control in ipairs({ controls.AccountInput, controls.CancelButton, controls.ContinueButton }) do
        control:setCanReceiveFocus(true)
        control:addKeyDownCallback(navigate)
        control:addCancelCallback(cancel)
    end
end

function Controller:refresh()
    self:refreshLocale()
end

function Controller:refreshLocale()
    local prompt = LOC("H5MOTA_NAME")
    self:setText("Prompt", prompt)
    self:setText("Hint", LOC("H5MOTA_ANONYMOUS"))
    self:setText("ContinueLabel", LOC("H5MOTA_CONTINUE"))
    self:setText("CancelLabel", LOC("H5MOTA_CANCEL"))
    self.ui.controls.AccountInput:setInputDialogLabels(prompt, LOC("H5MOTA_DONE"), LOC("H5MOTA_CANCEL"))
    self.view:reflow()
end

function Controller:open()
    if self._operation ~= nil then
        return self._operation
    end
    local operation = Engine.AsyncOperation.new()
    self._operation = operation
    self.ui.controls.AccountInput:setString("")
    self.host:showWithAnimation("FadeIn", function ()
        self.host:setActive(true)
        self.ui.controls.AccountInput:requestKeyboardFocus()
    end)
    return operation
end

function Controller:onKeyDown(_kwargs)
    self:handleKeyDown(self.host)
end

function Controller:onMouseButtonDown(kwargs)
    if kwargs.button == sf.Mouse.Button.Right then
        self:onReturn()
        return true
    end
    if kwargs.button == sf.Mouse.Button.Left then
        self.host:requestKeyboardFocus()
    end
    return false
end

function Controller:handleKeyDown(control)
    local controls = self.ui.controls
    if not self.host:getActive() or controls.AccountInput:isEditing() then
        return
    end
    local shiftTab = Input.getKeyPressed(sf.Keyboard.Key.Tab, true, false, false, true, false)
    if shiftTab or Input.getKeyPressed(sf.Keyboard.Key.Tab, true) then
        local order = { controls.AccountInput, controls.CancelButton, controls.ContinueButton }
        local index = table.index(order, control) or (shiftTab and 1 or 0)
        local target = assert(order[(index - 1 + (shiftTab and -1 or 1)) % #order + 1])
        target:requestKeyboardFocus()
    elseif Input.isActionTriggered(Input.getUpKeys(), true) then
        controls.AccountInput:requestKeyboardFocus()
    elseif Input.isActionTriggered(Input.getLeftKeys(), true) then
        controls.CancelButton:requestKeyboardFocus()
    elseif Input.isActionTriggered(Input.getDownKeys(), true) or Input.isActionTriggered(Input.getRightKeys(), true) then
        controls.ContinueButton:requestKeyboardFocus()
    elseif Input.isActionTriggered(Input.getCancelKeys(), true) then
        self:onReturn()
    elseif Input.isActionTriggered(Input.getConfirmKeys(), true) then
        if control == controls.ContinueButton then
            self:confirm()
        elseif control == controls.CancelButton then
            self:onReturn()
        else
            controls.AccountInput:beginEdit()
        end
    end
end

function Controller:confirm()
    if self.host:getActive() then
        self.ui.controls.AccountInput:finishEdit()
        self:close(string.stripUnicode(self.ui.controls.AccountInput:getString()))
    end
end

function Controller:onReturn()
    self:close(nil)
end

function Controller:close(signature)
    local operation = self._operation
    if operation == nil or not self.host:getActive() then
        return
    end
    self.ui.controls.AccountInput:cancelEdit()
    self.host:setActive(false)
    GameSystem.PlaySE(signature == nil and GameSystem.GetCancelSE() or GameSystem.GetDecisionSE())
    self.host:hideWithAnimation("FadeOut", function ()
        self._operation = nil
        self.ui.controls.AccountInput:setString("")
        operation:complete(signature)
    end)
end

function Controller:dismiss()
    if self._operation ~= nil then
        self._operation:cancel()
        self._operation = nil
    end
    self.ui.controls.AccountInput:cancelEdit()
    self.ui.controls.AccountInput:setString("")
    self.host:hideImmediate()
end

function Controller:dispose()
    self:dismiss()
    super(Controller, self).dispose()
end

return Ui.DefineWindow(View, Controller, WindowBase)
