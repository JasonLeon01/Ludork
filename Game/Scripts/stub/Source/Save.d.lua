---@meta Source.Save

--- Save/Load system for persisting and restoring game state.
---
--- Save data is stored as plain JSON or compressed, encrypted LDC.

local Save = {}

---@brief Save game state to the file format selected by `SAVE_AS_LDC`.
---
--- - @param filePath Path whose extension matches the configured save format.
--- - @param instance GameInstance object to serialise and save.
---@param filePath string
---@param instance Source.GameInstance.GameInstance
function Save.SaveGame(filePath, instance) end

---@brief Load game state from the file format selected by `SAVE_AS_LDC`.
---
--- - @param filePath Path whose extension matches the configured save format.
--- - @return Restored GameInstance object, or nil if the file doesn't exist.
---@param filePath string
---@return Source.GameInstance.GameInstance | nil
function Save.LoadGame(filePath) end

--- Start a complete read ordered after preceding save writes.
---@param filePath string
---@return Engine.SaveReadRequest
function Save.BeginLoadGame(filePath) end

--- Restore gameplay objects after polling completes. A missing or invalid save returns nil so the UI can accept another selection.
---@param request  Engine.SaveReadRequest
---@param filePath string
---@return Source.GameInstance.GameInstance | nil
function Save.FinishLoadGame(request, filePath) end

---@param maxSlots integer
---@return Engine.SavePreviewReader
function Save.BeginSlotScan(maxSlots) end

--- Return the latest automatic write whose outcome has not been acknowledged by the UI.
---@return Engine.SaveWriteRequest | nil
function Save.PeekAutoSave() end

--- Release this receipt after its outcome has been delivered. A newer request retains its own receipt.
---@param request Engine.SaveWriteRequest
function Save.AcknowledgeAutoSave(request) end

--- Snapshot state now and select the destination slot atomically with the write.
---@param maxSlots    integer
---@param instance    Source.GameInstance.GameInstance
---@param screenImage sf.Image | nil
---@return Engine.SaveWriteRequest
function Save.BeginAutoSave(maxSlots, instance, screenImage) end

---@brief Get the platform-specific save file path.
---
--- - @param slot Save slot number (1-based).
---   The `SAVE_AS_LDC` global selects `.ldc`; otherwise `.json` is used.
--- - @return Full path to the save file.
---@param slot integer
---@return string
function Save.GetSavePath(slot) end

---@brief Find the most recently modified existing standard save slot.
---@param maxSlots integer
---@return integer | nil
function Save.FindLatestSlot(maxSlots) end

---@brief Find the first unused standard save slot, or the oldest slot when all are full.
---@param maxSlots integer
---@return integer
function Save.FindNextEmptySlot(maxSlots) end

--- Snapshot a standard slot and return a request that becomes ready after the file is committed.
---@param slot        integer
---@param instance    Source.GameInstance.GameInstance
---@param screenImage sf.Image | nil
---@return Engine.SaveWriteRequest
function Save.BeginSaveSlot(slot, instance, screenImage) end

---@brief Write a standard save slot, attaching an optional PNG screenshot and waiting for the commit.
---@param slot        integer
---@param instance    Source.GameInstance.GameInstance
---@param screenImage sf.Image | nil
function Save.SaveSlot(slot, instance, screenImage) end

return Save
