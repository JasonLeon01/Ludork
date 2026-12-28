local Engine = require("Engine")
local GlobalCore = require("GlobalCore")
local MapEventKey = require("Enums.MapEventKey")
local GameMapActors = require("Global.GameMap.Actors")
local GameMapTerrain = require("Global.GameMap.Terrain")
local GameMapLighting = require("Global.GameMap.Lighting")
local GameMapPresentation = require("Global.GameMap.Presentation")
local GameMapRendering = require("Global.GameMap.Rendering")

local Display = GlobalCore.Display
local Graphics = GlobalCore.Graphics
local ActorPixelShatterShader = GlobalCore.ActorPixelShatterShader
local WeatherController = GlobalCore.WeatherController

local Actor = Engine.Actor
local Camera = GlobalCore.Camera
local GameMapBase = GlobalCore.GameMapBase
local GameMapRenderer = GlobalCore.GameMapRenderer

---@type DamageTextParticle | nil
local damageTextParticle

---@class (partial) GameMap
local GameMap = {}

---@alias GameMapImplState GameMap

GameMap.HideDisconnectedRegions = false

---@param gameMap GameMap
---@return sf.IntRect
local function validateMapViewRect(gameMap)
    local gameSize = Display.getGameSize()
    local configured = gameMap.MapViewRect
    local rect = configured ~= nil and configured:copy() or sf.IntRect.new(0, 0, gameSize.x, gameSize.y)
    ---@cast rect sf.IntRect
    assert(rect.position.x >= 0 and rect.position.y >= 0, "MapViewRect position must not be negative")
    assert(rect.size.x > 0 and rect.size.y > 0, "MapViewRect size must be positive")
    assert(
        rect.position.x + rect.size.x <= gameSize.x and rect.position.y + rect.size.y <= gameSize.y,
        "MapViewRect must fit inside the logical game size"
    )
    return rect
end

---@param gameMap GameMap
---@param camera  GlobalCore.Camera
local function configureCamera(gameMap, camera)
    local rect = gameMap:getMapViewRect()
    camera:setMap(gameMap)
    camera:setViewSize(sf.Vector2f.new(rect.size.x, rect.size.y))
    camera:fixViewPosition()
end

function GameMap:init(mapName, tilemap, camera, previewOnly, sparseWorldConfig)
    previewOnly = bool(previewOnly)
    local actorPixelShatterShader = nil
    if sf.Shader.isAvailable() and not previewOnly then
        actorPixelShatterShader = ActorPixelShatterShader.load()
    end
    GameMapBase.init(self)
    self:setHideDisconnectedRegions(self.HideDisconnectedRegions and sparseWorldConfig == nil)
    if sparseWorldConfig ~= nil then
        self:configureSparseWorld(sparseWorldConfig.size, sparseWorldConfig.layerOrder, sparseWorldConfig.regionRects)
    end
    self._actorPixelShatterShader = actorPixelShatterShader
    self._previewOnly = previewOnly
    self.mapName = mapName
    self._scene = nil
    self._tilemap = tilemap
    self._mapViewRect = validateMapViewRect(self)
    self._layersTopFirst = {}
    local layerNames = sparseWorldConfig ~= nil and copy(sparseWorldConfig.layerOrder)
        or self._tilemap:getLayerNameList()
    self._layerNames = layerNames
    for index = #layerNames, 1, -1 do
        self._layersTopFirst[#self._layersTopFirst + 1] = self._tilemap:getLayer(layerNames[index])
    end
    self._actors = {}
    self._particleSystem = nil
    if not self._previewOnly then
        self._particleSystem = Engine.ParticleSystem.new()
    end
    self._actorsOnDestroy = {}
    self._actorPixelShatterEffects = {}
    self._actorPixelShatterByActor = setmetatable({}, {
        __mode = "k",
    })
    self._actorPixelShatterSeed = 0
    self._camera = nil
    if not self._previewOnly then
        self._camera = camera or Camera.new()
    end
    self._ambientLight = sf.Color.new(255, 255, 255, 255)
    self._materialDirty = true
    self._materialRevision = 0
    self._shaderTime = 0.0
    self._tilePassableGrid = nil
    self._player = nil
    self._components = {}
    self._renderUpdates = {}
    self._autoTileResolver = nil
    self._damageTextSpeedCurve = nil
    self._damageTextConfig = nil
    self._renderer = nil
    self._fogController = GlobalCore.FogController.new()
    self:setTilemap(self._tilemap)
    if self._camera ~= nil then
        configureCamera(self, self._camera)
    end
    self._renderer = GameMapRenderer.new(
        self, self._tilemap, self._camera, self._layerNames, self.DefaultCoverAlpha, self._previewOnly
    )
    self._renderer:setFogController(self._fogController)
    ---@type GameMap[]
    local selfRef = setmetatable({ self }, {
        __mode = "v",
    })
    self._renderEffectTarget = nil
    self._drawLayerEffects = function (layerName, target, _states)
        local gameMap = selfRef[1]
        if gameMap ~= nil and (gameMap:isWorldMap() or gameMap:isLayerVisible(layerName)) then
            gameMap._renderEffectTarget = target
            gameMap:drawLayerEffects(layerName)
            gameMap._renderEffectTarget = nil
        end
    end
    self._drawOverlay = function ()
        local gameMap = selfRef[1]
        if gameMap ~= nil and gameMap._camera ~= nil then
            for _, component in ipairs(gameMap._components) do
                component:onRender(gameMap._camera)
            end
        end
    end
    self._billboardLayerVisible = function (actor, layerName)
        local gameMap = selfRef[1]
        return gameMap ~= nil and gameMap:_isBillboardActorVisible(actor, layerName)
    end
    self:setActorListUpdater(function ()
        local gameMap = selfRef[1]
        if gameMap ~= nil then
            gameMap:updateActorList()
        end
    end)
    self:setActorDestroyer(function (actor)
        local gameMap = selfRef[1]
        if gameMap ~= nil then
            gameMap:destroyActor(actor)
        end
    end)
    self:updateActorList()
end

---@diagnostic disable-next-line: unused
function GameMap:isWorldMap()
    return false
end

function GameMap:updateAutoTileAnimation(deltaTime)
    self._tilemap:updateAutoTileAnimation(deltaTime)
end

function GameMap:disposeStreaming()
    if damageTextParticle ~= nil and self._particleSystem ~= nil then
        damageTextParticle.Clear(self._particleSystem)
    end
end

---@diagnostic disable-next-line: unused
function GameMap:addComponent(component)
    assert(component ~= nil, "GameMap component must not be nil")
    self._components[#self._components + 1] = component
end

function GameMap:setAutoTileResolver(resolver)
    self._autoTileResolver = resolver
end

function GameMap:setDamageTextSpeedCurve(curve)
    assert(curve ~= nil, "DamageText speed curve must not be nil")
    self._damageTextSpeedCurve = curve
end

function GameMap:setDamageTextConfig(config)
    assert(config ~= nil, "DamageText config must not be nil")
    self._damageTextConfig = config
end

function GameMap:getCamera()
    return self._camera
end

function GameMap:setCamera(camera)
    self._camera = camera
    configureCamera(self, camera)
    if self._renderer ~= nil then
        self._renderer:setCamera(camera)
    end
end

function GameMap:getTilemap()
    return self._tilemap
end

---@param gameMap   GameMap
---@param layerName string
local function requireTileLayer(gameMap, layerName)
    assert(not gameMap:isWorldMap(), "Layer visibility requires a standalone map")
    return assert(gameMap:getTilemap():getLayer(layerName), "Unknown map layer: " .. layerName)
end

function GameMap:isLayerVisible(layerName)
    return requireTileLayer(self, layerName):getVisible()
end

function GameMap:setLayerVisible(layerName, visible)
    requireTileLayer(self, layerName):setVisible(visible)
end

function GameMap:getSize()
    return GameMapBase.getSize(self)
end

---@return Global.WorldGeometry.CellRect
function GameMap:getGameplayCellRect()
    local size = self:getSize()
    return { x = 0, y = 0, width = size.x, height = size.y }
end

function GameMap:getMapViewRect()
    return self._mapViewRect
end

function GameMap:drawLayerEffects(layerName)
    if self._renderEffectTarget ~= nil then
        self:_drawActorPixelShatterEffects(self._renderEffectTarget, layerName)
    end
end

function GameMap:getScene()
    return self._scene
end

function GameMap:setScene(scene)
    if self._scene ~= nil and self._scene ~= scene then
        self._scene:setEmitterMap(nil)
    end
    self._scene = scene
    if scene ~= nil then
        scene:setEmitterMap(self)
    end
end

function GameMap:addCommonTip(text)
    if self._scene ~= nil then
        self._scene:addCommonTip(text)
    end
end

function GameMap:addDamageText(text, position, sourceActor)
    assert(self._damageTextSpeedCurve ~= nil, "DamageText speed curve is not configured")
    assert(self._damageTextConfig ~= nil, "DamageText config is not configured")
    if not self:isActorVisibleOnMap(sourceActor) then
        return
    end
    local drawPosition = self:worldToMapViewPosition(position)
    damageTextParticle = damageTextParticle or require("Global.CustomParticles.DamageTextParticle")
    damageTextParticle.new(
        self._particleSystem,
        text,
        drawPosition,
        self._damageTextConfig,
        self._damageTextSpeedCurve,
        function ()
            return self:isActorVisibleOnMap(sourceActor)
        end
    )
end

function GameMap:onTick(deltaTime)
    self._shaderTime = self._shaderTime + deltaTime
    if self._camera ~= nil then
        self._camera:onTick(deltaTime)
    end
    for _, component in ipairs(self._components) do
        component:onTick(deltaTime)
    end
    if bool(self._actorsOnDestroy) then
        self:_withDeferredActorViewSync(function ()
            for _, actor in ipairs(self._actorsOnDestroy) do
                for _, actorList in pairs(self._actors) do
                    local index = table.index(actorList, actor)
                    if index ~= nil then
                        table.remove(actorList, index)
                        self._actorPixelShatterByActor[actor] = nil
                        self:_setActorEffectHidden(actor, false)
                        Actor.BlueprintEvent(actor, Actor, "onDestroy")
                    end
                end
            end
        end)
        self._actorsOnDestroy = {}
    end
    self:_updateActorPixelShatterEffects(deltaTime)
    self:_updateActors(deltaTime)
    self:_updateAudioListener()
    ---@cast self._particleSystem Engine.ParticleSystem
    self._particleSystem:onTick(deltaTime)
end

function GameMap:onLateTick(deltaTime)
    if self._camera ~= nil then
        self._camera:onLateTick(deltaTime)
    end
    for _, component in ipairs(self._components) do
        component:onLateTick(deltaTime)
    end
    self:_lateUpdateActors(deltaTime)
    ---@cast self._particleSystem Engine.ParticleSystem
    self._particleSystem:onLateTick(deltaTime)
end

function GameMap:onFixedTick(fixedDelta)
    for _, component in ipairs(self._components) do
        component:onFixedTick(fixedDelta)
    end
    self:_fixedUpdateActors(fixedDelta)
    if self._camera ~= nil then
        self._camera:onFixedTick(fixedDelta)
    end
end

function GameMap:requestRenderUpdate(callback)
    self._renderUpdates[callback] = true
end

function GameMap:cancelRenderUpdate(callback)
    self._renderUpdates[callback] = nil
end

---@param gameMap GameMap
local function flushRenderUpdates(gameMap)
    local updates = gameMap._renderUpdates
    if bool(updates) then
        gameMap._renderUpdates = {}
        for callback in pairs(updates) do
            callback(gameMap)
        end
    end
end

function GameMap:drawMapContent(target, states, applyPlayerCover)
    flushRenderUpdates(self)
    self:_prepareActorPixelShatterEffects()
    assert(self._renderer ~= nil, "GameMap renderer is unavailable")
    local layerEffects = next(self._actorPixelShatterEffects) ~= nil and self._drawLayerEffects or nil
    self._renderer:drawContent(
        target, states or sf.RenderStates.new(), bool(applyPlayerCover), self._shaderTime, self._materialRevision,
        layerEffects
    )
end

---@return boolean
function GameMap:_prepareCameraFrame()
    if self._camera ~= nil then
        self._camera:syncFollowTarget()
    end
    return true
end

function GameMap:_isBillboardActorVisible(actor, layerName)
    local layer = self._tilemap:getLayer(layerName)
    return layer ~= nil and layer.visible and self._actorPixelShatterByActor[actor] == nil
end

function GameMap:show()
    local renderCameraFrame = self:_prepareCameraFrame()
    if renderCameraFrame and self._camera ~= nil then
        self:_updateBillboards(
            GlobalCore.TimeManager.getDeltaTime():asSeconds(), self._camera, self._billboardLayerVisible
        )
    else
        self:releaseBillboards()
    end
    Graphics.setWindowMapView(self._mapViewRect)
    if renderCameraFrame then
        if self._camera ~= nil then
            flushRenderUpdates(self)
            self:_prepareActorPixelShatterEffects()
            local layerEffects = next(self._actorPixelShatterEffects) ~= nil and self._drawLayerEffects or nil
            local overlayCallback = #self._components > 0 and self._drawOverlay or nil
            assert
                (self._renderer)
                :renderFrame(self._ambientLight, self._shaderTime, true, self._materialRevision, layerEffects, overlayCallback)
        else
            self:_resetTransparentTiles()
        end
        self:refreshShader()
        if self._camera ~= nil then
            WeatherController.drawShaderOverlay(self._camera)
        end
    end
    ---@diagnostic disable-next-line: param-type-mismatch
    Graphics.draw(self._camera)
    if self._camera ~= nil then
        self:_drawOneShotParticles(self._camera)
    end
    ---@cast self._particleSystem Engine.ParticleSystem
    Graphics.draw(self._particleSystem)
    Graphics.setWindowDefaultView()
end

function GameMap:_checkDir4Between(fromPosition, toPosition, direction)
    return GameMapActors.CheckDir4Between(self, fromPosition, toPosition, direction)
end

function GameMap:getAllActors()
    return GameMapActors.GetAllActors(self)
end

function GameMap:getActorLayer(actor)
    return GameMapActors.GetActorLayer(self, actor)
end

function GameMap:getActorsByPosition(position)
    return GameMapActors.GetActorsByPosition(self, position)
end

function GameMap:getActorByLayerAndPosition(layer, position)
    return GameMapActors.GetActorByLayerAndPosition(self, layer, position)
end

function GameMap:getActorsByRange(position, radius)
    return GameMapActors.GetActorsByRange(self, position, radius)
end

function GameMap:getActorByTag(tag)
    return GameMapActors.GetActorByTag(self, tag)
end

function GameMap:getAllActorsByTag(tag)
    return GameMapActors.GetAllActorsByTag(self, tag)
end

function GameMap:removeActorsByTags(tags)
    return GameMapActors.RemoveActorsByTags(self, tags)
end

function GameMap:applyActorPositions(actorPositions)
    return GameMapActors.ApplyActorPositions(self, actorPositions)
end

function GameMap:spawnActor(actor, layer, emitCreateEvent)
    return GameMapActors.SpawnActor(self, actor, layer, emitCreateEvent)
end

function GameMap:createActor(actorClass, layer, kwargs, emitCreateEvent)
    return GameMapActors.CreateActor(self, actorClass, layer, kwargs, emitCreateEvent)
end

function GameMap:initialiseActorsAndComponents()
    return GameMapActors.InitialiseActorsAndComponents(self)
end

function GameMap:_addActorTreeToLayer(actor, layer)
    return GameMapActors.AddActorTreeToLayer(self, actor, layer)
end

function GameMap:_addActorToLayer(actor, layer)
    return GameMapActors.AddActorToLayer(self, actor, layer)
end

function GameMap:destroyActor(actor)
    return GameMapActors.DestroyActor(self, actor)
end

function GameMap:playActorPixelShatterEffect(actor)
    return GameMapActors.PlayActorPixelShatterEffect(self, actor)
end

function GameMap:preparePathTransitionQuery(actor, start, goal)
    local blockers, instanceBlockers = {}, {}
    for _, other in ipairs(self:getAllActors()) do
        if not other:getCollisionEnabled() then
            if Actor.HasBlueprintEvent(other, "onOverlap") then
                blockers[#blockers + 1] = other
            elseif other:getInstancedSpriteComponent() ~= nil and Actor.HasBlueprintEvent(other, "onInstanceOverlap") then
                instanceBlockers[#instanceBlockers + 1] = other
            end
        end
    end
    return self:_createPathTransitionQuery(actor, start, goal, blockers, instanceBlockers)
end

function GameMap:findPathResult(start, goal, actor, excludedAnchors)
    ---@cast actor Global.GameMap.PathfindingActor
    if actor.findPathResult == nil then
        return { offsets = {}, points = {}, route = {} }
    end
    return actor:findPathResult(start, goal, excludedAnchors, self)
end

function GameMap:findPath(start, goal, actor, excludedAnchors)
    return self:findPathResult(start, goal, actor, excludedAnchors).offsets
end

function GameMap:isPathfindingPassable(actor, targetPosition)
    return GameMapActors.IsPathfindingPassable(self, actor, targetPosition)
end

function GameMap:hasPathBlockingOverlapActor(actor, targetPosition)
    return GameMapActors.HasPathBlockingOverlapActor(self, actor, targetPosition)
end

function GameMap:_getDescendantActorIDs(actor)
    return GameMapActors.GetDescendantActorIDs(self, actor)
end

function GameMap:updateActorList()
    return GameMapActors.UpdateActorList(self)
end

function GameMap:_updateActorPixelShatterEffects(deltaTime)
    return GameMapActors.UpdateActorPixelShatterEffects(self, deltaTime)
end

function GameMap:getTerrainTile(layerName, position)
    return GameMapTerrain.GetTerrainTile(self, layerName, position)
end

function GameMap:getTerrainTilePositions(layerName, tileID)
    return GameMapTerrain.GetTerrainTilePositions(self, layerName, tileID)
end

function GameMap:setTerrainTile(layerName, position, tileID)
    return GameMapTerrain.SetTerrainTile(self, layerName, position, tileID)
end

function GameMap:setTerrainTiles(layerName, positions, tileID)
    return GameMapTerrain.SetTerrainTiles(self, layerName, positions, tileID)
end

function GameMap:applyTerrainDestructions(terrainDestructions)
    return GameMapTerrain.ApplyTerrainDestructions(self, terrainDestructions)
end

function GameMap:markPassabilityDirty()
    return GameMapTerrain.MarkPassabilityDirty(self)
end

function GameMap:updateActorOccupancy(actor)
    return GameMapTerrain.UpdateActorOccupancy(self, actor)
end

function GameMap:_replaceTerrainLayer(_layerName, layer, layerData, autoTileTextures, autoTileFrameCounts)
    return GameMapTerrain.ReplaceTerrainLayer(self, _layerName, layer, layerData, autoTileTextures, autoTileFrameCounts)
end

function GameMap:_rebuildPassabilityCache()
    return GameMapTerrain.RebuildPassabilityCache(self)
end

function GameMap:getFogSettings()
    return self._fogController:getSettings()
end

function GameMap:setFogSettings(settings)
    self._fogController:applyFromMapData(settings)
end

function GameMap:getRegionFogSettings(path)
    return self._fogController:getWorldRegionSettings(path)
end

function GameMap:getAmbientLight()
    return GameMapLighting.GetAmbientLight(self)
end

function GameMap:setAmbientLight(ambientLight)
    return GameMapLighting.SetAmbientLight(self, ambientLight)
end

function GameMap:refreshShader()
    return GameMapLighting.RefreshShader(self)
end

function GameMap:getPlayer()
    return GameMapPresentation.GetPlayer(self)
end

function GameMap:setPlayer(player)
    local previous = GameMapPresentation.GetPlayer(self)
    GameMapPresentation.SetPlayer(self, player)
    if not rawequal(previous, GameMapPresentation.GetPlayer(self)) then
        Engine.publish(MapEventKey.PlayerChanged, self)
    end
end

function GameMap:screenToWorldPosition(position)
    local scale = Display.getScale()
    local pixel = scale > 0 and sf.Vector2i.new(math.floor(position.x / scale), math.floor(position.y / scale))
        or position
    local view = self:getMapViewRect()
    local camera = self:getCamera()
    if camera == nil or not view:contains(pixel) then
        return nil
    end
    return camera:mapPixelToCoords(pixel - view.position)
end

function GameMap:pickInstanceAtScreenPosition(position)
    local point = self:screenToWorldPosition(position)
    if point ~= nil then
        return self:pickInstance(point)
    end
    return nil
end

function GameMap:worldToMapViewPosition(position)
    return GameMapPresentation.WorldToMapViewPosition(self, position)
end

function GameMap:worldToUIScreenPosition(position)
    return GameMapPresentation.WorldToUIScreenPosition(self, position)
end

function GameMap:worldToCanvasPosition(position)
    return GameMapPresentation.WorldToCanvasPosition(self, position)
end

function GameMap:_updateAudioListener()
    return GameMapPresentation.UpdateAudioListener(self)
end

function GameMap:_getAudioListenerDirection(direction)
    return GameMapPresentation.GetAudioListenerDirection(self, direction)
end

function GameMap:_resetTransparentTiles()
    return GameMapRendering.ResetTransparentTiles(self)
end

function GameMap:_drawActor(target, states, actor, actorAlpha)
    return GameMapRendering.DrawActor(self, target, states, actor, actorAlpha)
end

function GameMap:_setActorEffectHidden(actor, hidden)
    return GameMapRendering.SetActorEffectHidden(self, actor, hidden)
end

function GameMap:_prepareActorPixelShatterEffects()
    return GameMapRendering.PrepareActorPixelShatterEffects(self)
end

function GameMap:_drawActorPixelShatterEffects(target, layerName)
    return GameMapRendering.DrawActorPixelShatterEffects(self, target, layerName)
end

return class(GameMap, GameMapBase)
