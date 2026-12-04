local GlobalCore = require("GlobalCore")
local WorldGameMapActors = require("Global.WorldGameMap.Actors")
local WorldGeometry = require("Global.WorldGeometry")
local WorldPublishPhase = require("Enums.WorldPublishPhase")
local WorldMapConstants = require("Global.WorldMapConstants")

local RuntimeDiagnostics = GlobalCore.RuntimeDiagnostics
local WorldRegionDemand = GlobalCore.WorldRegionDemand
local WorldRegionState = GlobalCore.WorldRegionState
local STREAM_CONVERSION_NODE_BUDGET = 64

local WorldGameMapRegionPublishing = {}

---@param currentStage        string
---@param currentMilliseconds number
---@param stage               string
---@param milliseconds        number
---@return string, number
local function recordPublishStage(currentStage, currentMilliseconds, stage, milliseconds)
    if milliseconds > currentMilliseconds then
        return stage, milliseconds
    end
    return currentStage, currentMilliseconds
end

---@param builder Global.WorldGameMap.RegionBuildState
local function resetBuilderStage(builder)
    builder.lastStepMaximumStage = WorldMapConstants.IDLE_BUILD_STAGE
    builder.lastStepMaximumMilliseconds = 0.0
    builder.lastStepResumeCount = 0
end

---@param streamingState GlobalCore.WorldStreamingState
---@param region         Global.WorldGameMap.WorldRegionData
---@param forceActivate  boolean
---@return Global.WorldGameMap.RegionPublishState | nil
local function beginRegionPublishState(streamingState, region, forceActivate)
    if region.publishState ~= nil then
        if forceActivate then
            region.publishState.forceActivate = true
            streamingState:beginPublish(region.index, true)
        end
        return nil
    end
    assert(region.payload == nil, "World region is already installed: " .. region.path)
    local state = {
        forceActivate = forceActivate,
        phase = WorldPublishPhase.BUILD,
        layerNames = {},
        initialActors = {},
        layerIndex = 1,
        rootIndex = 1,
        actorIndex = 1,
        actorLayer = "",
        indexedActors = {},
        definitionRoots = {}
    }
    region.publishState = state
    streamingState:beginPublish(region.index, forceActivate)
    return state
end

---@param region Global.WorldGameMap.WorldRegionData
---@param self   WorldGameMapImplState
function WorldGameMapRegionPublishing.CancelRegionPublish(self, region)
    local state = region.publishState
    if state == nil then
        return
    end
    if state.builder ~= nil then
        state.builder.cancel()
    end
    if state.conversion ~= nil then
        asyncio.clear_file_batch_data(state.conversion)
        state.conversion = nil
    end
    local indexedRoots = {}
    for _, actor in ipairs(state.indexedActors or {}) do
        local root = self._worldActorRoots[actor]
        if root ~= nil and not indexedRoots[root] and self._worldActorRegions[root] == region then
            indexedRoots[root] = true
            self:_unindexWorldActorTree(root)
        end
    end
    for _, root in ipairs(state.definitionRoots or {}) do
        self._worldActorDefinitionRegions[root] = nil
    end
    if state.payload ~= nil then
        state.payload.actorSet = {}
        state.payload.actorRoots = {}
        state.payload.activeRoots = {}
    end
    region.publishState = nil
    if region.payload == nil then
        self._worldStreamingState:cancelPublish(region.index, false)
    end
end

---@param region        Global.WorldGameMap.WorldRegionData
---@param data          Global.GameMap.SerializedMapData
---@param forceActivate boolean
---@param priorityRect  Global.WorldGeometry.CellRect | nil
---@param self          WorldGameMapImplState
function WorldGameMapRegionPublishing.BeginRegionPublish(self, region, data, forceActivate, priorityRect)
    local state = beginRegionPublishState(self._worldStreamingState, region, forceActivate)
    if state == nil then
        return
    end
    state.builder = self._worldRegionFactory(region, data, priorityRect)
    state.phase = WorldPublishPhase.BUILD
end

---@param region        Global.WorldGameMap.WorldRegionData
---@param conversion    FileBatchDataConversion
---@param contentBytes  integer
---@param forceActivate boolean
---@param priorityRect  Global.WorldGeometry.CellRect | nil
---@param self          WorldGameMapImplState
function WorldGameMapRegionPublishing.BeginRegionConversion(
    self, region, conversion, contentBytes, forceActivate, priorityRect
)
    local state = beginRegionPublishState(self._worldStreamingState, region, forceActivate)
    if state == nil then
        asyncio.clear_file_batch_data(conversion)
        return
    end
    state.conversion = conversion
    state.contentBytes = contentBytes
    state.priorityRect = priorityRect
    state.phase = WorldPublishPhase.CONVERT
end

---@param state Global.WorldGameMap.RegionPublishState
---@return boolean
---@param self  WorldGameMapImplState
function WorldGameMapRegionPublishing.PrepareNextRegionRoot(self, state)
    local payload = assert(state.payload, "World region payload is not built")
    while state.layerIndex <= #state.layerNames do
        local layerName = assert(state.layerNames[state.layerIndex], "Region layer name is missing")
        ---@type Engine.Actor[]
        local roots = state.initialActors[layerName]
        local root = roots[state.rootIndex]
        if root ~= nil then
            state.rootIndex = state.rootIndex + 1
            local definitionRegion = payload.definitionRegions[root]
            if definitionRegion ~= nil then
                self._worldActorDefinitionRegions[root] = definitionRegion
                state.definitionRoots[#state.definitionRoots + 1] = root
            end
            state.actorQueue = { root }
            state.actorIndex = 1
            state.actorLayer = layerName
            state.actorRoot = root
            return true
        end
        state.layerIndex = state.layerIndex + 1
        state.rootIndex = 1
    end
    return false
end

---@param region   Global.WorldGameMap.WorldRegionData
---@param deadline number
---@return boolean
---@param self     WorldGameMapImplState
function WorldGameMapRegionPublishing.StepRegionPublish(self, region, deadline)
    local state = assert(region.publishState)
    if state.phase == WorldPublishPhase.CONVERT then
        local remainingMilliseconds = (deadline - perfCounter()) * 1000.0
        if remainingMilliseconds <= 0.0 then
            return false
        end
        local conversion = assert(state.conversion, "World region JSON conversion is unavailable")
        local completed, _, data = asyncio.step_file_batch_data(
            conversion, STREAM_CONVERSION_NODE_BUDGET, remainingMilliseconds
        )
        if not completed then
            return false
        end
        state.conversion = nil
        data = assert(data, "World region JSON root must be an object: " .. region.path)
        if self._worldTerrainFactory ~= nil then
            ---@cast data Global.WorldGameMap.WorldTerrainDocument
            state.builder = self._worldTerrainFactory(region, data.data, state.priorityRect, data.terrain)
        else
            ---@cast data Global.GameMap.SerializedMapData
            state.builder = self._worldRegionFactory(region, data, state.priorityRect)
        end
        state.priorityRect = nil
        state.phase = WorldPublishPhase.BUILD
    end
    if state.phase == WorldPublishPhase.BUILD then
        if perfCounter() >= deadline then
            return false
        end
        local builder = assert(state.builder, "World region builder is unavailable")
        builder.setResourcePriority(
            (state.forceActivate or self._worldStreamingState:getRegionDemand(region.index) == WorldRegionDemand.Active) and 1 or 0
        )
        local payload = builder.step(deadline)
        self._worldPublishSlowStage, self._worldPublishSlowStageMilliseconds = recordPublishStage(
            self._worldPublishSlowStage, self._worldPublishSlowStageMilliseconds, builder.lastStepMaximumStage,
            builder.lastStepMaximumMilliseconds
        )
        if payload == nil then
            return false
        end
        state.payload = payload
        self:_filterSuppressedRegionActors(region, payload)
        payload.actorSet = {}
        state.initialActors = copy(payload.actors)
        state.layerNames = {}
        for layerName in pairs(payload.actors) do
            state.layerNames[#state.layerNames + 1] = layerName
        end
        state.layerIndex = 1
        state.rootIndex = 1
        state.phase = WorldPublishPhase.INDEX
    end
    local payload = assert(state.payload, "World region payload is not built")
    local pending = WorldGameMapActors.GetPendingTags(self)
    while state.phase == WorldPublishPhase.INDEX and perfCounter() < deadline do
        if state.actorQueue == nil and not self:_prepareNextRegionRoot(state) then
            state.phase = WorldPublishPhase.FINALISE
            break
        end
        local actorQueue = assert(state.actorQueue, "World region Actor queue is not prepared")
        local actor = actorQueue[state.actorIndex]
        ---@cast actor Engine.Actor
        local actorStarted = perfCounter()
        if self:_indexRegionActor(payload, state.actorLayer, actor, region, assert(state.actorRoot), pending) then
            state.indexedActors[#state.indexedActors + 1] = actor
            for _, child in ipairs(actor:getChildren()) do
                actorQueue[#actorQueue + 1] = child
            end
        end
        state.actorIndex = state.actorIndex + 1
        if state.actorIndex > #actorQueue then
            state.actorQueue = nil
            state.actorRoot = nil
        end
        self._worldPublishSlowStage, self._worldPublishSlowStageMilliseconds = recordPublishStage(
            self._worldPublishSlowStage, self._worldPublishSlowStageMilliseconds, "publishInitialActorTree",
            (perfCounter() - actorStarted) * 1000.0
        )
    end
    if state.phase ~= WorldPublishPhase.FINALISE or perfCounter() >= deadline then
        return false
    end
    region.payload = payload
    region.geometryRevision = state.builder ~= nil and state.builder.geometryRevision or 0
    if state.builder ~= nil and not state.builder.completed then
        region.backgroundBuilder = state.builder
    end
    region.publishState = nil
    local installStarted = perfCounter()
    self:_completeRegionInstall(
        region,
        state.forceActivate or self._worldStreamingState:getRegionDemand(region.index) == WorldRegionDemand.Active,
        state.contentBytes
    )
    self._worldPublishSlowStage, self._worldPublishSlowStageMilliseconds = recordPublishStage(
        self._worldPublishSlowStage, self._worldPublishSlowStageMilliseconds, "installRegion",
        (perfCounter() - installStarted) * 1000.0
    )
    return true
end

---@param builder Global.WorldGameMap.RegionBuildState
---@param roots   Engine.Actor[]
---@param root    Engine.Actor
---@return integer | nil
local function findQueuedRoot(builder, roots, root)
    if roots[#roots] == root then
        return #roots
    end
    local layers = builder.queuedRootLayers or setmetatable({}, { __mode = "k" })
    builder.queuedRootLayers = layers
    local entry = layers[roots]
    if entry == nil then
        entry = { indices = setmetatable({}, { __mode = "k" }), length = 0 }
        layers[roots] = entry
    end
    for index = entry.length + 1, #roots do
        entry.indices[roots[index]] = index
    end
    entry.length = #roots
    local index = entry.indices[root]
    if index == nil and not root:isDestroyed() then
        index = table.index(roots, root)
        entry.indices[root] = index
    elseif index ~= nil and roots[index] ~= root then
        -- A root left this layer between publication steps.
        for current, listed in ipairs(roots) do
            entry.indices[listed] = current
        end
        index = entry.indices[root]
        if index ~= nil and roots[index] ~= root then
            entry.indices[root] = nil
            return nil
        end
    end
    return index
end

---@param region   Global.WorldGameMap.WorldRegionData
---@param builder  Global.WorldGameMap.RegionBuildState
---@param deadline number
---@return boolean
---@param self     WorldGameMapImplState
function WorldGameMapRegionPublishing.PumpRegionBackgroundActors(self, region, builder, deadline)
    if builder.actorPublishQueue == nil and not bool(builder.readyActorRoots) then
        return true
    end
    local payload = assert(region.payload)
    local started = perfCounter()
    local worked = builder.actorPublishQueue ~= nil
    local pending = WorldGameMapActors.GetPendingTags(self)
    while perfCounter() < deadline do
        if builder.actorPublishQueue == nil then
            local cursor = builder.readyActorRootIndex or 1
            local record = builder.readyActorRoots[cursor]
            if record == nil then
                if worked then
                    self._worldPublishSlowStage, self._worldPublishSlowStageMilliseconds = recordPublishStage(
                        self._worldPublishSlowStage, self._worldPublishSlowStageMilliseconds, "publishActorTree",
                        (perfCounter() - started) * 1000.0
                    )
                end
                return true
            end
            worked = true
            if cursor == #builder.readyActorRoots then
                for index = cursor, 1, -1 do
                    builder.readyActorRoots[index] = nil
                end
                builder.readyActorRootIndex = nil
            else
                builder.readyActorRootIndex = cursor + 1
            end
            local roots = payload.actors[record.actorLayer]
            local index = roots ~= nil and findQueuedRoot(builder, roots, record.actorRoot) or nil
            if roots ~= nil and index ~= nil
                and WorldGameMapActors.FilterPublishingRoot(self, payload, roots, record.actorRoot, index, pending) then
                local definitionRegion = payload.definitionRegions[record.actorRoot]
                if definitionRegion ~= nil then
                    self._worldActorDefinitionRegions[record.actorRoot] = definitionRegion
                end
                builder.actorPublishRoot = record.actorRoot
                builder.actorPublishLayer = record.actorLayer
                builder.actorPublishQueue = { record.actorRoot }
                builder.actorPublishIndex = 1
            end
        end
        local actorQueue = builder.actorPublishQueue
        if actorQueue ~= nil then
            local actorPublishIndex = assert(builder.actorPublishIndex)
            local actor = actorQueue[actorPublishIndex]
            ---@cast actor Engine.Actor
            if self:_indexRegionActor(
                payload, assert(builder.actorPublishLayer), actor, region, assert(builder.actorPublishRoot), pending
            ) then
                for _, child in ipairs(actor:getChildren()) do
                    actorQueue[#actorQueue + 1] = child
                end
            end
            actorPublishIndex = actorPublishIndex + 1
            builder.actorPublishIndex = actorPublishIndex
            if actorPublishIndex > #actorQueue then
                builder.actorPublishQueue = nil
                builder.actorPublishRoot = nil
                builder.actorPublishLayer = nil
            end
        end
    end
    if worked then
        self._worldPublishSlowStage, self._worldPublishSlowStageMilliseconds = recordPublishStage(
            self._worldPublishSlowStage, self._worldPublishSlowStageMilliseconds, "publishActorTree",
            (perfCounter() - started) * 1000.0
        )
    end
    return builder.actorPublishQueue == nil and not bool(builder.readyActorRoots)
end

---@param region Global.WorldGameMap.WorldRegionData
---@param self   WorldGameMapImplState
function WorldGameMapRegionPublishing.DrainRegionActors(self, region)
    local builder = region.backgroundBuilder
    if builder == nil then
        return
    end
    local started = perfCounter()
    while not builder.areActorsReady() do
        self:_pumpRegionBackgroundActors(region, builder, math.huge)
        if not builder.areActorsReady() then
            if builder.waitingForResources then
                builder.resolvePendingResources()
            end
            builder.prepareActors(math.huge)
            self._worldPublishSlowStage, self._worldPublishSlowStageMilliseconds = recordPublishStage(
                self._worldPublishSlowStage, self._worldPublishSlowStageMilliseconds, builder.lastStepMaximumStage,
                builder.lastStepMaximumMilliseconds
            )
        end
    end
    self:setSparseWorldRegionActorsReady(region.index)
    if builder.completed then
        region.backgroundBuilder = nil
    end
    self._worldPublishMilliseconds = self._worldPublishMilliseconds + (perfCounter() - started) * 1000.0
end

---@param deadline number
---@param self     WorldGameMapImplState
function WorldGameMapRegionPublishing.PumpRegionBackgroundBuilds(self, deadline)
    if perfCounter() >= deadline then
        return
    end
    local visibleRect = self._camera ~= nil and self:_getVisibleCellRect() or nil
    local urgent = {}
    local background = {}
    for _, region in ipairs(self._worldRegions) do
        local builder = region.backgroundBuilder
        if builder ~= nil and self:_isRegionDemanded(region) then
            if self._worldStreamingState:getRegionDemand(region.index) == WorldRegionDemand.Active and visibleRect
                    ~= nil and not builder.isRectReady(visibleRect) then
                urgent[#urgent + 1] = region
            end
            background[#background + 1] = region
        end
    end
    ---@type Global.WorldGameMap.WorldRegionData | nil
    local region
    ---@type Global.WorldGeometry.CellRect | nil
    local priorityRect
    if bool(urgent) then
        local index = self._worldUrgentBuildCursor % #urgent + 1
        self._worldUrgentBuildCursor = self._worldUrgentBuildCursor + 1
        region = urgent[index]
        priorityRect = assert(visibleRect)
    elseif bool(background) then
        local index = self._worldBackgroundBuildCursor % #background + 1
        self._worldBackgroundBuildCursor = self._worldBackgroundBuildCursor + 1
        region = background[index]
    else
        return
    end
    ---@cast region Global.WorldGameMap.WorldRegionData
    local builder = assert(region.backgroundBuilder)
    ---@cast builder Global.WorldGameMap.RegionBuildState
    local started = perfCounter()
    resetBuilderStage(builder)
    local actorsWereReady = builder.areActorsReady()
    local previousGeometryRevision = region.geometryRevision
    if self:_pumpRegionBackgroundActors(region, builder, deadline) and perfCounter() < deadline then
        if priorityRect ~= nil then
            local prepareStarted = perfCounter()
            builder.prepareRect(priorityRect, deadline)
            self._worldPublishSlowStage, self._worldPublishSlowStageMilliseconds = recordPublishStage(
                self._worldPublishSlowStage, self._worldPublishSlowStageMilliseconds, "prepareVisibleTileChunk",
                (perfCounter() - prepareStarted) * 1000.0
            )
        else
            builder.step(deadline)
        end
        self:_pumpRegionBackgroundActors(region, builder, deadline)
    end
    self._worldPublishSlowStage, self._worldPublishSlowStageMilliseconds = recordPublishStage(
        self._worldPublishSlowStage, self._worldPublishSlowStageMilliseconds, builder.lastStepMaximumStage,
        builder.lastStepMaximumMilliseconds
    )
    region.geometryRevision = builder.geometryRevision
    local actorsAreReady = builder.areActorsReady()
    if not actorsWereReady and actorsAreReady then
        self:setSparseWorldRegionActorsReady(region.index)
    end
    if self._worldStreamingState:getRegionState(region.index) == WorldRegionState.Active
        and (region.geometryRevision ~= previousGeometryRevision or not actorsWereReady and actorsAreReady) then
        self:_syncRegionActorActivation(region)
    end
    if priorityRect == nil and builder.completed
        and builder.actorPublishQueue == nil and not bool(builder.readyActorRoots) then
        region.backgroundBuilder = nil
    end
    self._worldPublishMilliseconds = self._worldPublishMilliseconds + (perfCounter() - started) * 1000.0
end

---@param region               Global.WorldGameMap.WorldRegionData
---@param self                 WorldGameMapImplState
---@param publishBudgetSeconds number
function WorldGameMapRegionPublishing.DrainRegionPublish(self, region, publishBudgetSeconds)
    local started = perfCounter()
    while region.publishState ~= nil do
        if region.publishState.builder ~= nil and region.publishState.builder.waitingForResources then
            region.publishState.builder.resolvePendingResources()
        end
        local deadline = region.publishState.phase == WorldPublishPhase.CONVERT and perfCounter() + publishBudgetSeconds
            or math.huge
        self:_stepRegionPublish(region, deadline)
    end
    self._worldPublishMilliseconds = self._worldPublishMilliseconds + (perfCounter() - started) * 1000.0
end

---@param deadline        number
---@param waitingBuilders table<integer, Global.WorldGameMap.RegionBuildState>
---@param self            WorldGameMapImplState
function WorldGameMapRegionPublishing.PumpRegionPublishing(self, deadline, waitingBuilders)
    local deferred = {}
    while perfCounter() < deadline do
        local regionIndex = self._worldStreamingState:takePublishItem()
        if regionIndex == nil then
            break
        end
        local region = assert(self._worldRegions[regionIndex], "Native world publish queue returned an invalid region")
        if region.publishState ~= nil then
            if self:_isRegionDemanded(region) or region.publishState.forceActivate then
                local builder = region.publishState.builder
                if builder ~= nil and waitingBuilders[region.index] == builder then
                    deferred[#deferred + 1] = region.index
                else
                    local started = perfCounter()
                    local completed = self:_stepRegionPublish(region, deadline)
                    self._worldPublishMilliseconds = self._worldPublishMilliseconds + (perfCounter() - started) * 1000.0
                    if not completed then
                        builder = region.publishState ~= nil and region.publishState.builder or nil
                        if builder ~= nil and (builder.waitingForResources or builder.waitingForGeometry) then
                            waitingBuilders[region.index] = builder
                            deferred[#deferred + 1] = region.index
                        else
                            self._worldStreamingState:deferPublish(region.index)
                        end
                    end
                end
            else
                self:_cancelRegionPublish(region)
            end
        end
    end
    for _, regionIndex in ipairs(deferred) do
        self._worldStreamingState:deferPublish(regionIndex)
    end
end

---@param region   Global.WorldGameMap.WorldRegionData
---@param data     Global.GameMap.SerializedMapData
---@param activate boolean
---@param self     WorldGameMapImplState
function WorldGameMapRegionPublishing.PublishRegion(self, region, data, activate)
    self:_beginRegionPublish(region, data, activate, self._camera ~= nil and self:_getVisibleCellRect() or nil)
    self:_drainRegionPublish(region)
end

---@param self WorldGameMapImplState
function WorldGameMapRegionPublishing.EnforceCacheBudget(self)
    for _, regionIndex in ipairs(self._worldStreamingState:getEvictionList()) do
        self:_evictRegion(
            assert(self._worldRegions[regionIndex], "Native world eviction list returned an invalid region")
        )
    end
end

---@return integer
---@param self WorldGameMapImplState
function WorldGameMapRegionPublishing.GetActiveActorCount(self)
    local actors = {}
    local count = 0
    for _, actorList in pairs(self._actors) do
        for _, actor in ipairs(actorList) do
            if not actor:isDestroyed() and not actors[actor] then
                actors[actor] = true
                count = count + 1
            end
        end
    end
    return count
end

---@return integer
---@param self WorldGameMapImplState
function WorldGameMapRegionPublishing.GetVisibleTileChunkCount(self)
    local visible = self:_getVisibleCellRect()
    local count = 0
    for _, region in ipairs(self._worldRegions) do
        if region.payload ~= nil and WorldGeometry.RectIntersects(region, visible) then
            for _, layerName in ipairs(self._worldConfig.layerOrder) do
                local layer = region.payload.tilemap:getLayer(layerName)
                if layer ~= nil and layer.visible then
                    count = count + layer:getLastVisibleChunkCount()
                end
            end
        end
    end
    return count
end

---@param self WorldGameMapImplState
function WorldGameMapRegionPublishing.RecordStreamingProfile(self)
    if not RuntimeDiagnostics.isPerformanceProfilerEnabled() then
        return
    end
    local stats = self:getStreamingStats()
    RuntimeDiagnostics.recordWorldStreamingPerformance(
        stats.queued, stats.Reading, stats.Prepared, stats.Active, stats.Dormant, stats.cacheBytes,
        self._worldPublishMilliseconds, self:_getVisibleTileChunkCount(), self:_getActiveActorCount()
    )
end

return WorldGameMapRegionPublishing
