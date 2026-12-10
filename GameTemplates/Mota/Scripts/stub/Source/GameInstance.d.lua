---@meta Source.GameInstance

--- A two-element array containing the normalised map path and raw map-placement tag.
---@alias Source.GameInstance.ShopRecord [string, string]

---@class Source.GameInstance.TelepointRecord
---@field position sf.Vector2u
---@field tag      string      Raw map-placement tag or locale source, resolved only for display.

---@class Source.GameInstance.SavedTelepointRecord
---@field position integer[]
---@field tag      string

---@class Source.GameInstance.SaveData: Source.MapGameInstance.SaveData
---@field obtainedItems      table<string, boolean>
---@field telepoints         table<string, Source.GameInstance.SavedTelepointRecord[]>
---@field shops              Source.GameInstance.ShopRecord[] | nil                                       Ordered visited shops, missing in older v1 saves.
---@field triggeredTutorials string[] | nil                                                               Ordered tutorial keys, missing in older v1 saves.

---@class Source.GameInstance.GameInstance: Source.MapGameInstance
---@field EnableShopRecord            boolean                                                                                                                                                                                                           Defaults to true. Disabling stops new records and the shop-list shortcut without clearing saved records.
---@field _cachedTelepoints           table<string, Source.GameInstance.TelepointRecord[]>
---@field _shops                      Source.GameInstance.ShopRecord[]
---@field _triggeredTutorials         list<string>
---@field recordTelepoint             fun(self: Source.GameInstance.GameInstance, mapPath: string, position: sf.Vector2u, tag: string)
local GameInstance = {}

---@param includeScreenshot? boolean
---@return Source.GameInstance.SaveData
function GameInstance:asDict(includeScreenshot) end

---@brief Get an independent, ordered list of maps with recorded telepoints.
---@return string[]
function GameInstance:getVisitedMapPaths() end

---@brief Record a telepoint for persistence.
---
--- Repeated coordinates keep the first recorded position and raw tag unchanged.
---
--- - @param mapPath The map path where the telepoint is located.
--- - @param position The telepoint position after applying the stair offset.
--- - @param tag Raw map-placement tag or locale source. An empty tag uses a numbered display name.
---@param mapPath  string
---@param position sf.Vector2u
---@param tag      string
function GameInstance:recordTelepoint(mapPath, position, tag) end

---@param mapKey string
---@return Source.GameInstance.TelepointRecord[]
function GameInstance:getTelepointsForMap(mapKey) end

---@brief Get telepoint records for a map.
---
--- - @param mapPath The map path.
--- - @return An ordered list of positions and raw tags.
---@param mapPath string
---@return Source.GameInstance.TelepointRecord[]
function GameInstance:getTelepoints(mapPath) end

---@brief Get an independent copy of visited shops in first-visit order.
---@return Source.GameInstance.ShopRecord[]
function GameInstance:getShops() end

---@brief Record a shop once by normalised map path and stable map-placement tag.
---@param mapPath string
---@param mapTag  string Non-empty raw map-placement tag; it is not localised in saves.
--- Publishes ShopRecordsChanged when a record is added.
---@return boolean added False when recording is disabled or the pair already exists.
function GameInstance:recordShop(mapPath, mapTag) end

---@brief Remove a recorded shop by normalised map path and stable map-placement tag.
--- Removal remains available while EnableShopRecord is false. A later visit can record the shop again.
---@param mapPath string
---@param mapTag  string
--- Publishes ShopRecordsChanged when a record is removed.
---@return boolean removed False when the pair does not exist.
function GameInstance:removeShop(mapPath, mapTag) end

---@brief Check whether an item or equip has been obtained before.
---
--- - @param itemID The item ID.
--- - @return True if the item or equip has already been obtained.
---@param itemID string
---@return boolean
function GameInstance:getCachedNewItem(itemID) end

---@brief Mark an item or equip as obtained before.
---
--- - @param itemID The item ID.
---@param itemID string
function GameInstance:setCachedNewItem(itemID) end

---@brief Check whether a tutorial has started in this game instance.
---@param key string
---@return boolean
function GameInstance:hasTriggeredTutorial(key) end

---@brief Append a tutorial once in display-start order, without writing a save slot.
---@param key string Non-empty tutorial configuration key.
function GameInstance:recordTriggeredTutorial(key) end

return GameInstance
