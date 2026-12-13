local Engine = require("Engine")
local Net = require("Global.Net")
local ConditionalActor = require("Source.MapActors.ConditionalActor")
local Player = require("Source.MapActors.Player")

local AsyncOperation = Engine.AsyncOperation
local TITLE = "LEADERBOARD_TITLE"

---@param board Source.Net.Board
---@return string
local function formatScores(board)
    if #board.entries == 0 then
        return "LEADERBOARD_EMPTY"
    end
    local lines = {}
    for rank, entry in ipairs(board.entries) do
        local line = string.format("%2d.  %s    %d HP", rank, entry.userId:sub(-8), entry.score)
        lines[rank] = entry.userId == board.userId and "#FFD966#" .. line .. "#default#" or line
    end
    return table.concat(lines, "\n")
end

---@class Source.MapActors.LeaderboardKeeper
local LeaderboardKeeper = {}

LeaderboardKeeper.visible = Net.IsEnabled()
LeaderboardKeeper.collisionEnabled = LeaderboardKeeper.visible

function LeaderboardKeeper:onCollision(other)
    if self._dialogue ~= nil or not self:isVisibleInHierarchy() then
        return
    end
    local map = self:getMap()
    ---@cast map GameMap | nil
    if map == nil or Player.MeetPlayer(other, map:getPlayer()) == nil then
        return
    end
    local scene = map:getScene()
    ---@cast scene Source.Scenes.SceneMap.SceneMap
    self._dialogue = scene:showSelection(TITLE, {
        "LEADERBOARD_SUBMIT",
        "LEADERBOARD_VIEW",
        "LEADERBOARD_LEAVE"
    }, self
    )
    self:setTickable(true, false)
end

function LeaderboardKeeper:_finishInteraction()
    self._dialogue = nil
    self:setTickable(false, false)
    if self._cancelRequest ~= nil then
        self._cancelRequest()
        self._cancelRequest = nil
    end
end

function LeaderboardKeeper:onTick(_deltaTime)
    if self._dialogue == nil or self._dialogue:getStatus() == AsyncOperation.PENDING then
        return
    end
    if self._dialogue:getStatus() == AsyncOperation.CANCELLED or self._cancelRequest ~= nil then
        self:_finishInteraction()
        return
    end
    local choice = self._dialogue:getResult()
    if choice ~= 0 and choice ~= 1 then
        self:_finishInteraction()
        return
    end
    local map = assert(self:getMap())
    ---@cast map GameMap
    local scene = map:getScene()
    ---@cast scene Source.Scenes.SceneMap.SceneMap
    local score = choice == 0 and scene:getPlayer().attributes.HP or nil
    local waiting = scene:showMessage(TITLE, "LEADERBOARD_WAIT", self)
    self._dialogue = waiting
    ---@param board Source.Net.Board | nil
    local function completed(board)
        if self._dialogue ~= waiting or waiting:getStatus() ~= AsyncOperation.PENDING then
            return
        end
        self._cancelRequest = nil
        self:_finishInteraction()
        if not scene:isGameplayRequestActive() or self:getMap() ~= map or scene:getGameMap() ~= map then
            return
        end
        if board == nil or (score ~= nil and board.best == nil) then
            scene:showMessage(TITLE, "LEADERBOARD_ERROR", self)
        elseif score ~= nil then
            scene:showMessage(TITLE, "LEADERBOARD_RESULT", self, { score = score, best = board.best })
        else
            scene:showMessage(TITLE, formatScores(board))
        end
    end
    local Leaderboard = require("Source.Net.Leaderboard")
    local cancel = score ~= nil and Leaderboard.Submit(score, completed) or Leaderboard.GetTop(completed)
    if self._dialogue == waiting then
        self._cancelRequest = cancel
    end
end

function LeaderboardKeeper:onDestroy()
    self:_finishInteraction()
    super(LeaderboardKeeper, self).onDestroy()
end

function LeaderboardKeeper:onWorldSleep()
    self:_finishInteraction()
    super(LeaderboardKeeper, self).onWorldSleep()
end

return class(LeaderboardKeeper, ConditionalActor)
