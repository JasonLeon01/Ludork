---@meta Source.Components.ChildActorComponent
---@class Source.Components.ChildActorComponent: Engine.Component
---@field className        string
---@field relativePosition sf.Vector2f
---@field new              fun(values?: { className?: string, relativePosition?: sf.Vector2f }): Source.Components.ChildActorComponent
local ChildActorComponent = {}

---@param values { className?: string, relativePosition?: sf.Vector2f } | nil
function ChildActorComponent:init(values) end

--- Build the same child tag for live Actors and static previews. An untagged owner leaves its child untagged.
---@param parentTag     string
---@param componentName string
---@return string
function ChildActorComponent.ChildTag(parentTag, componentName) end

---
---@brief Spawn and attach the configured child actor.
---
--- - @param owner Actor that owns this component.
--- - @return The spawned child actor, or an empty list.
---
---@param owner Engine.Actor
---@return Engine.Actor[]
function ChildActorComponent:onAttach(owner) end

return ChildActorComponent
