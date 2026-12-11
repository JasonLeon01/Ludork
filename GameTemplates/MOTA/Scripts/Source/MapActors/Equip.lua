-- @general-data-blueprint {"type":"Equip","parent":"Source.MapActors.Equip","memberField":"ID"}
local ConditionalActor = require("Source.MapActors.ConditionalActor")
local Data = require("Source.Data")
local Pickup = require("Source.Utils.Pickup")
local GeneralDataKey = require("Enums.GeneralDataKey")

local Equip = {}

Equip.ID = "FILL_IT_BY_YOURSELF"
Equip.getSE = ""

function Equip:init(texture, rect, tag)
    ---@cast self Source.MapActors.Equip
    super(Equip, self).init(texture, rect, tag)
    self.attributes = Data.CreateGeneralAttributeSet(GeneralDataKey.Equip, self.ID)
end

function Equip:onCollision(other)
    ---@cast self Source.MapActors.Equip
    local parentCollision = super(Equip, self).onCollision
    Pickup.HandleInventoryCollision(self, other, parentCollision, function (player)
        player:addEquip(self.ID)
    end)
end

return class(Equip, ConditionalActor)
