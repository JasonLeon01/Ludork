local EventKey = require("Enums.EventKey")
local CommandRow = require("Internal.UIBase.CommandRow.Controller")
local Ui = require("Internal.UIBase.Ui")
local WindowSelectable = require("Internal.UIBase.WindowSelectable")
local View = require("Internal.UI.WindowLeaderboard")
local Locale = require("Source.Locale.Core")
local Leaderboard = require("Source.Net.Leaderboard")
local GameSystem = require("Source.System")
local Entry = require("Source.Windows.WindowLeaderboard.Entry")

local LOC = Locale.GetContent

---@class Source.Windows.WindowLeaderboard.Controller
local Controller = {}

Controller.windowOptions = { centered = true, hidden = true, returnButton = true, list = "Actions" }
Controller.refreshEvents = { EventKey.LocaleChanged }

function Controller:init(onClose)
    self._onClose = onClose
    self._actions = self:createCollection(self.ui.controls.Actions, CommandRow)
    self._entries = self:createCollection(self.ui.controls.Entries, Entry)
end

function Controller:open(score)
    self._score = score
    self._board = nil
    self._failed = false
    if score == nil then
        self:_request()
    else
        self:prepare()
    end
    self._transition:show("FadeIn", function ()
        self.host:setActive(true)
        self.host:requestKeyboardFocus()
    end)
end

function Controller:_request()
    if self._loading then
        return
    end
    self._loading = true
    self._failed = false
    self:prepare()
    local callback = self:bindCallback(Controller._receive)
    if self._score ~= nil then
        self._cancel = Leaderboard.Submit(self._score, callback)
    else
        self._cancel = Leaderboard.GetTop(callback)
    end
end

function Controller:_receive(board)
    self._cancel = nil
    self._loading = false
    self._board = board
    self._failed = board == nil
    self:prepare()
end

function Controller:_cancelRequest()
    self._loading = false
    if self._cancel ~= nil then
        self._cancel()
        self._cancel = nil
    end
end

function Controller:onReturn()
    if not self._transition:isOpen() then
        return
    end
    self:_cancelRequest()
    GameSystem.PlaySE(GameSystem.GetCancelSE())
    self._transition:hide("FadeOut", self._onClose)
end

function Controller:_addAction(key, callback)
    local size = self.ui.controls.Actions:getDefaultItemSize()
    local rowSize = sf.Vector2u.new(math.floor(size.x), math.floor(size.y))
    ---@cast rowSize sf.Vector2u
    self._actions:add({ localeKey = key, callback = callback }, rowSize)
end

function Controller:refresh()
    self._actions:clear()
    self._entries:clear()
    local prompt = self._score ~= nil and not self._loading and not self._failed and self._board == nil
    self:setText("Heading", LOC(prompt and "STG_CLEAR" or "STG_LEADERBOARD"))
    self:setText("Best", "")
    self:setText("RunScore", prompt and string.format("%07d", self._score) or "")
    self:setText("Status", "")
    if prompt then
        self:setText("Status", LOC("STG_SUBMIT_PROMPT"))
        self:_addAction("STG_SKIP", self:bindCallback(Controller.onReturn))
        self:_addAction("STG_SUBMIT", self:bindCallback(Controller._request))
    else
        self:_addAction("STG_BACK", self:bindCallback(Controller.onReturn))
        if self._loading then
            self:setText("Status", LOC(self._score == nil and "STG_LOADING" or "STG_SUBMITTING"))
        elseif self._failed then
            self:setText("Status", LOC(self._score == nil and "STG_READ_ERROR" or "STG_SEND_ERROR"))
            self:_addAction("STG_RETRY", self:bindCallback(Controller._request))
        elseif self._board ~= nil then
            local best = self._board.best
            self:setText("Best", LOC("STG_BEST") .. "    " .. (best ~= nil and string.format("%07d", best) or "—"))
            if #self._board.entries == 0 then
                self:setText("Status", LOC("STG_EMPTY_BOARD"))
            end
            for rank, entry in ipairs(self._board.entries) do
                self._entries:add({
                    rank = rank,
                    userId = entry.userId,
                    score = entry.score,
                    current = entry.userId == self._board.userId
                }, nil)
            end
            self._entries:layout()
        end
    end
    self._actions:layout()
    self.host:resetSelection()
end

function Controller:dispose()
    self:_cancelRequest()
    super(Controller, self).dispose()
end

return Ui.DefineWindow(View, Controller, WindowSelectable)
