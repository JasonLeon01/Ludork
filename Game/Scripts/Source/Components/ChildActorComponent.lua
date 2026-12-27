local Engine = require("Engine")
local Data = require("Global.Data")
local ChildActors = require("Source.Utils.GameInstance.ChildActors")

local Component = Engine.Component

---@class (partial) Source.Components.ChildActorComponent
local ChildActorComponent = {}

ChildActorComponent.className = ""
ChildActorComponent.relativePosition = sf.Vector2f.new(0.0, 0.0)

function ChildActorComponent:init(values)
    if values == nil then
        values = {}
    end
    assert(Class.isInstance(values, "table"), "Child Actor values must be a table")
    local defaults = Class.type(self)
    ---@cast defaults Source.Components.ChildActorComponent
    local className = values.className
    if className == nil then
        className = defaults.className
    end
    local relativePosition = values.relativePosition
    if relativePosition == nil then
        relativePosition = defaults.relativePosition
    end
    assert(Class.isInstance(className, "string"), "Child Actor className must be a string")
    assert(Class.isInstance(relativePosition, sf.Vector2f), "Child Actor relativePosition must be a vector")
    self.className = className
    self.relativePosition = relativePosition:copy()
end

function ChildActorComponent.ChildTag(parentTag, componentName)
    if parentTag == "" then
        return ""
    end
    local segment = componentName:gsub("%%", "%%25"):gsub("/", "%%2F")
    return parentTag .. "/child/" .. segment
end

function ChildActorComponent:onAttach(owner)
    Component.onAttach(self, owner)
    local className = string.strip(self.className)
    if not bool(className) then
        return {}
    end
    ---@cast className string

    local actorMap = owner:getMap()
    if actorMap == nil then
        return {}
    end
    ---@cast actorMap GameMap

    local tag = ChildActorComponent.ChildTag(owner:getMapTag(), self.name)
    local offset = ChildActors.RestoreOffset(actorMap, owner, tag, self.relativePosition)
    if offset == nil then
        return {}
    end
    local path = Data.ResolveClassPath(className)
    local childType = assert(Data.GetClass(path), "Unknown child Actor class: " .. path)
    assert(Class.isSubclass(childType, Engine.Actor), "Child Actor must derive from Engine.Actor: " .. path)
    ---@type Engine.Actor | nil
    local ancestor = owner
    while ancestor ~= nil do
        assert(Class.type(ancestor) ~= childType, "Cyclic child Actor reference in " .. self.name .. ": " .. path)
        ancestor = ancestor:getParent()
    end
    local childActor = assert(Data.GenActorFromClassPath(path, tag), "Cannot create child Actor: " .. path)
    owner:addChild(childActor)
    childActor:setRelativePosition(offset)
    local layer = actorMap:getActorLayer(owner)
    if layer == nil then
        layer = "default"
    end
    actorMap:spawnActor(childActor, layer, false)
    return { childActor }
end

return class(ChildActorComponent, Component)
