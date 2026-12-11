---@meta GlobalFunctions.Mota

---@brief Open the current-map monster handbook.
function Mota.OpenMonsterBook() end

---@brief Open the visited-floor teleporter preview window.
function Mota.OpenFloorTeleporter() end

---@brief Get the current mota region.
---
--- - @return The current region, or an empty string when unavailable.
---@return string
function Mota.GetCurrentRegion() end

---@brief Set the current mota region.
---
--- - @param region The region name to set.
---@param region string
function Mota.SetCurrentRegion(region) end

---@brief Teleport the player to the centre-symmetric tile on the current map.
---
--- The Failed execution branch displays the localised ``FLY_FAIL`` common tip.
---
--- - @return 0 on success, 1 on failure.
---@return integer
function Mota.CenterSymmetricTeleport() end

---@brief Teleport the player to the same coordinates on the floor above.
---
--- The Failed execution branch displays the localised ``FLY_FAIL`` common tip.
---
--- - @return 0 on success, 1 on failure.
---@return integer
function Mota.GoUpstairsSamePos() end

---@brief Teleport the player to the same coordinates on the floor below.
---
--- The Failed execution branch displays the localised ``FLY_FAIL`` common tip.
---
--- - @return 0 on success, 1 on failure.
---@return integer
function Mota.GoDownstairsSamePos() end

---@brief Record a telepoint in the current game instance.
---
--- - @param mapPath The map path where the telepoint is located.
--- - @param x Telepoint tile column.
--- - @param y Telepoint tile row.
--- - @param tag Raw map-placement tag or locale source, defaulting to an empty string for a numbered display name.
---@param mapPath string
---@param x       integer
---@param y       integer
---@param tag     string
function Mota.RecordTelepoint(mapPath, x, y, tag) end

---@brief Open the primary player name window. Completion occurs after confirmation or cancellation closes the window.
---@return Engine.AsyncOperation
function Mota.OpenPlayerName() end

---@brief Open the map-bound shop.
---
--- - @param items Item IDs available for purchase.
--- - @param canSell Whether selling is available.
--- - @param actor The shop placement to record; omitted Blueprint calls use their graph owner.
--- - @return An operation completing with true when the shop closes.
---@param items?   string[]
---@param canSell? boolean
---@param actor?   Engine.Actor
---@return Engine.AsyncOperation
function Mota.OpenShop(items, canSell, actor) end

---@brief Open an attribute shop on the current map scene.
---
--- - @param actor The actor whose avatar is shown.
--- - @param shopName Locale key for the shop name.
--- - @param shopDescription Locale key for the shop description.
--- - @param abilities Mapping of player attribute names to purchased increments.
--- - @param price Shared price, ordered price list, or game variable name containing either.
--- - @param priceIncrement Amount added to the price after each purchase.
--- - @param moneyName Player info component attribute used as currency.
--- - @return An operation completing with true when the shop closes.
---@param actor?           Engine.Actor | nil
---@param shopName?        string
---@param shopDescription? string
---@param abilities?       table<string, integer>
---@param price?           integer | integer[]
---@param priceIncrement?  integer
---@param moneyName?       string
---@return Engine.AsyncOperation
function Mota.OpenAttrShop(actor, shopName, shopDescription, abilities, price, priceIncrement, moneyName) end

---@brief Open an attribute shop on the current map scene.
---
--- - @param actorTag Tag of the actor whose avatar is shown.
--- - @param shopName Locale key for the shop name.
--- - @param shopDescription Locale key for the shop description.
--- - @param abilities Mapping of player attribute names to purchased increments.
--- - @param price Shared price, ordered price list, or game variable name containing either.
--- - @param priceIncrement Amount added to the price after each purchase.
--- - @param moneyName Player info component attribute used as currency.
--- - @return An operation completing with true when the shop closes.
---@param actorTag?        string
---@param shopName?        string
---@param shopDescription? string
---@param abilities?       table<string, integer>
---@param price?           integer | integer[]
---@param priceIncrement?  integer
---@param moneyName?       string
---@return Engine.AsyncOperation
function Mota.OpenAttrShopByTag(actorTag, shopName, shopDescription, abilities, price, priceIncrement, moneyName) end

--- Request a configured tutorial; await the returned operation for confirmation.
--- Pending duplicate keys share an operation; otherwise recorded keys finish immediately.
--- Unknown keys raise an error.
---@param key string
---@return Engine.AsyncOperation
function Mota.ShowTutorial(key) end

---@brief Switch to the game over scene.
function Mota.GameOver() end

return Mota
