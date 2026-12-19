local Engine = require("Engine")
local GlobalCore = require("GlobalCore")
local Validation = require("Global.Data.Validation")
local Net = require("Global.Net")
local Stages = require("Source.Configs.Stages")
local GameSystem = require("Source.System")
local MapSceneBase = require("Source.Scenes.MapSceneBase")
local HUD = require("Source.Scenes.SceneMap.HUD.Controller")
local Flight = require("Source.Stg.Flight")

local Graphics = GlobalCore.Graphics
local Transition = GlobalCore.Transition

---@class (partial) Source.Scenes.SceneMap.SceneMap
local Scene = {}

function Scene:_releaseFlight()
    if self._leaderboard ~= nil then
        self._leaderboard:dispose()
        self._leaderboard = nil
    end
    if self._flight ~= nil then
        self._hud:dispose()
        self._flight:dispose()
    end
end

function Scene:_disposeMapServices()
    self:_releaseFlight()
    MapSceneBase._disposeMapServices(self)
end

function Scene:_bindPlayer()
    MapSceneBase._bindPlayer(self)
    self.player:setMapPosition(sf.Vector2f.new(GameSystem.GetStartPos():unpack()))
end

function Scene:loadMap(mapPath, initialPosition)
    self:_releaseFlight()
    local file = MapSceneBase.loadMap(self, mapPath, initialPosition)
    local stage = Validation.RequireNamedValue(Stages.maps, file, "Missing STG stage for " .. file)
    local pilot = self._nextPilot or { gun = Stages.single, remaining = 0, score = 0 }
    self._nextPilot = nil
    self._flight = Flight.new(self:getGameMap(), stage, pilot)
    self._hud = HUD.new(self._flight)
    self._hud:mount(self:getUIManager(), GlobalCore.Display.getGameSize())
    self._hud:sync()
    return file
end

function Scene:onInput()
    if self._leaderboard == nil then
        MapSceneBase.onInput(self)
    end
end

local function returnToTitle()
    local SceneTitle = require("Source.Scenes.SceneTitle")

    GlobalCore.SceneManager.setScene(SceneTitle.new())
end

function Scene:_tickMap(deltaTime)
    if self._leaderboard ~= nil then
        return
    end
    local paused = not self._windows:canOpenMenu() or self._mapInputBlockFrames > 0
        or self:isInputBlocked() or Transition.isInTransition()
        or Transition.isTransitionPending()
    if paused or not Engine.Input.isFocused() then
        self._flight.movement:reset()
        if paused or PLATFORM ~= "web" then
            return
        end
    end
    MapSceneBase._tickMap(self, deltaTime)
    self._flight:update(deltaTime)
    if self._flight.phase == "transfer" then
        self._nextPilot = self._flight.pilot
        self:gotoMapAndPos(assert(self._flight.stage.nextMap), nil)
    elseif self._flight.phase == "title" then
        returnToTitle()
    elseif self._flight.phase == "clear" and Net.IsEnabled() then
        local WindowLeaderboard = require("Source.Windows.WindowLeaderboard")

        self._hud:unmount()
        self._leaderboard = WindowLeaderboard.new(returnToTitle)
        self._leaderboard:mount(assert(self:getUIManager()))
        self._leaderboard:open(self._flight.pilot.score)
    else
        self._hud:sync()
    end
end

function Scene:_renderMap(deltaTime)
    MapSceneBase._renderMap(self, deltaTime)
    Graphics.setWindowMapView(self:getGameMap():getMapViewRect())
    Graphics.draw(self._flight.shots.system)
    Graphics.setWindowDefaultView()
end

return class(Scene, MapSceneBase)
