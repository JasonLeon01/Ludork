local Engine = require("Engine")
local ComponentBase = require("Global.Components.ComponentBase")
local Pool = require("Global.Pool")

---@class (partial) Global.Components.PathPreviewComponent
local PathPreviewComponent = {
    _DEFAULT_FILL_COLOUR = sf.Color.new(80, 180, 255, 110),
    _DEFAULT_OUTLINE_COLOUR = sf.Color.new(120, 220, 255, 180),
    _CELL_PADDING_RATIO = 0.12,
    _MINIMUM_PADDING = 1.0,
    _OUTLINE_THICKNESS = 1.0
}

function PathPreviewComponent:init(gameMap, routeState)
    super(PathPreviewComponent, self).init(gameMap)
    ---@type PathRouteState
    self._routeState = routeState
    self._fillColour = PathPreviewComponent._DEFAULT_FILL_COLOUR:copy()
    self._outlineColour = PathPreviewComponent._DEFAULT_OUTLINE_COLOUR:copy()
    self._padding = math.max(
        PathPreviewComponent._MINIMUM_PADDING, Engine.GetCellSize() * PathPreviewComponent._CELL_PADDING_RATIO
    )
    local size = math.max(1.0, Engine.GetCellSize() - self._padding * 2.0)
    self._rectangleSize = sf.Vector2f.new(size, size)
    self._rectangle = sf.RectangleShape.new(self._rectangleSize)
    self._rectangle:setFillColor(self._fillColour)
    self._rectangle:setOutlineColor(self._outlineColour)
    self._rectangle:setOutlineThickness(PathPreviewComponent._OUTLINE_THICKNESS)
end

function PathPreviewComponent:onRender(camera)
    if not self._routeState:hasRoute() then
        return
    end
    local cellSize = Engine.GetCellSize()
    local position = Pool.Get("sf.Vector2f", sf.Vector2f)
    for x, y in self._routeState:cells() do
        position.x = x * cellSize + self._padding
        position.y = y * cellSize + self._padding
        self._rectangle:setPosition(position)
        camera:render(self._rectangle)
    end
    Pool.Put("sf.Vector2f", position)
end

return class(PathPreviewComponent, ComponentBase)
