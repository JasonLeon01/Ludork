-- @general-data-blueprint {"type":"Item","parent":"Source.MapActors.Item","memberField":"ID"}
local ConditionalActor = require("Source.MapActors.ConditionalActor")
local Data = require("Source.Data")
local Pickup = require("Source.Utils.Pickup")
local GeneralDataKey = require("Enums.GeneralDataKey")

local Item = {}

Item.ID = ""
Item.count = 1
Item.getSE = ""

function Item:init(texture, rect, tag)
    ---@cast self Source.MapActors.Item
    super(Item, self).init(texture, rect, tag)
    self.attributes = Data.CreateGeneralAttributeSet(GeneralDataKey.Item, self.ID)
end

function Item:onCollision(other)
    ---@cast self Source.MapActors.Item
    local parentCollision = super(Item, self).onCollision
    Pickup.HandleInventoryCollision(self, other, parentCollision, function (player)
        player:addItem(self.ID, self.count)
    end)
end

return class(Item, ConditionalActor)
