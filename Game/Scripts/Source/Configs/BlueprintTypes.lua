local ConditionalActor = require("Source.MapActors.ConditionalActor")
local ChildActorComponent = require("Source.Components.ChildActorComponent")

---@diagnostic disable-next-line: cast-type-mismatch, imported declarations describe instance fields rather than the validated class object
---@cast ConditionalActor Class.ClassType<Engine.Actor>
---@diagnostic disable-next-line: cast-type-mismatch, imported declarations describe instance fields rather than the validated class object
---@cast ChildActorComponent Class.ClassType<Engine.Component>
return {
    conditionalActorBase = ConditionalActor,
    childActorComponentBase = ChildActorComponent
}
