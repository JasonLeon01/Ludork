local Pathfinding = {}

local neighbours = { { -1, 0 }, { 1, 0 }, { 0, -1 }, { 0, 1 } }

---@class MotaPathNode
---@field x        integer
---@field y        integer
---@field distance integer
---@field score    number
---@field parent   MotaPathNode | nil

---@param x integer
---@param y integer
---@return integer
local function cellKey(x, y)
    return (x << 32) | (y & 0xffffffff)
end

---@param left  MotaPathNode
---@param right MotaPathNode
---@return boolean
local function precedes(left, right)
    if left.score ~= right.score then
        return left.score < right.score
    end
    if left.x ~= right.x then
        return left.x < right.x
    end
    return left.y < right.y
end

---@param heap MotaPathNode[]
---@param node MotaPathNode
local function push(heap, node)
    local index = #heap + 1
    while index > 1 do
        local parent = index // 2
        local parentNode = assert(heap[parent])
        if not precedes(node, parentNode) then
            break
        end
        heap[index] = parentNode
        index = parent
    end
    heap[index] = node
end

---@param heap MotaPathNode[]
---@return MotaPathNode
local function pop(heap)
    local first = assert(heap[1])
    local last = table.remove(heap)
    if #heap > 0 then
        local index = 1
        while index * 2 <= #heap do
            local child = index * 2
            local childNode = assert(heap[child])
            local right = heap[child + 1]
            if right ~= nil and precedes(right, childNode) then
                child = child + 1
                childNode = right
            end
            if not precedes(childNode, last) then
                break
            end
            heap[index] = childNode
            index = child
        end
        heap[index] = last
    end
    return first
end

---@param start sf.Vector2i
---@param goal  MotaPathNode
---@return ActorPathResult
local function buildResult(start, goal)
    local result = { offsets = {}, points = {}, route = { start:copy() } } ---@type ActorPathResult
    local node = goal
    while node.parent ~= nil do
        local index = node.distance
        result.offsets[index] = sf.Vector2i.new(node.x - node.parent.x, node.y - node.parent.y)
        result.points[index] = sf.Vector2i.new(node.x, node.y)
        result.route[index + 1] = result.points[index]:copy()
        node = node.parent
    end
    return result
end

function Pathfinding.FindPathResult(actor, map, start, goal, excludedAnchors)
    if map == nil then
        return { offsets = {}, points = {}, route = {} }
    end
    local startX, startY = math.floor(start.x), math.floor(start.y)
    local goalX, goalY = math.floor(goal.x), math.floor(goal.y)
    if math.min(startX, startY, goalX, goalY) < -0x80000000 or math.max(startX, startY, goalX, goalY) > 0x7fffffff then
        return { offsets = {}, points = {}, route = {} }
    end
    local startCell, goalCell = sf.Vector2i.new(startX, startY), sf.Vector2i.new(goalX, goalY)
    local canStep = map:preparePathTransitionQuery(actor, startCell, goalCell)
    if canStep == nil then
        return { offsets = {}, points = {}, route = {} }
    end
    local size = map:getSize()
    local width, height = size.x, size.y
    local first = { x = startX, y = startY, distance = 0, score = math.abs(startX - goalX) + math.abs(startY - goalY) } ---@type MotaPathNode
    local excluded = {}
    for _, anchor in ipairs(excludedAnchors or {}) do
        excluded[cellKey(anchor.x, anchor.y)] = true
    end
    local visited = { [cellKey(first.x, first.y)] = first }
    local open = { first }
    while #open > 0 do
        local current = pop(open)
        if visited[cellKey(current.x, current.y)] == current then
            if current.x == goalX and current.y == goalY then
                return buildResult(startCell, current)
            end
            local distance = current.distance + 1
            for _, offset in ipairs(neighbours) do
                local x, y = current.x + offset[1], current.y + offset[2]
                if x >= 0 and y >= 0 and x < width and y < height and x <= 0x7fffffff and y <= 0x7fffffff then
                    local key = cellKey(x, y)
                    local previous = visited[key]
                    if not excluded[key] and (previous == nil or distance < previous.distance)
                        and canStep(current.x, current.y, x, y) then
                        local node = {
                            x = x,
                            y = y,
                            distance = distance,
                            score = distance + math.abs(x - goalX) + math.abs(y - goalY),
                            parent = current
                        }
                        visited[key] = node
                        push(open, node)
                    end
                end
            end
        end
    end
    return { offsets = {}, points = {}, route = {} }
end

return Pathfinding
