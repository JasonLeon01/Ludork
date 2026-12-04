---@meta

---@brief Integrated save/load UI: tabs, slot list, and detail panel.
---
--- Owner-agnostic coordinator. Hosts pass callbacks for close and load events
--- instead of being referenced directly, so the same UI can serve the in-game
--- menu, the title screen, or any other entry point.
---@class Source.Windows.WindowSaveLoad.Controller: Internal.UIBase.UiController
---@field host            Source.Windows.WindowSaveLoad
---@field _mode           Enums.SaveLoadMode
---@field _tabWindow      Source.Windows.WindowSaveTabs | nil
---@field ui              Internal.UI.WindowSaveLoad
---@field _slotWindow     Source.Windows.WindowSaveSlot | nil
---@field _detailWindow   Source.Windows.WindowSaveDetail | nil
---@field _slotPosition   sf.Vector2f | nil
---@field _detailPosition sf.Vector2f | nil
---@field _showFrameFirst boolean
---@field _openClock      sf.Clock
---@field _openedBefore   boolean
---@field _scan           Engine.SavePreviewReader | nil
---@field _loadRead       Engine.SaveReadRequest | nil
---@field _loadPath       string
---@field _openReady      boolean
---@field _saveWrite      Engine.SaveWriteRequest | nil
local Controller = {}

---@brief Construct the save/load UI coordinator and child windows.
---
--- - @param loadOnly When True, tabs are omitted and the slot list remains in load mode.
--- - @param getSaveSource Callable returning the GameInstance to persist when saving.
--- - @param onClose Callback invoked after the UI closes, with the close reason.
--- - @param onLoaded Callback invoked after a successful load with the loaded GameInstance and its confirmation sound, if any.
---@param loadOnly      boolean | nil
---@param getSaveSource function | nil
---@param onClose       fun(reason: Enums.SaveLoadCloseReason) | nil
---@param onLoaded      fun(instance: Source.GameInstance.GameInstance, cue: sf.Sound | nil) | nil
function Controller:init(loadOnly, getSaveSource, onClose, onLoaded) end

---@brief Get the load/save tab window.
---
--- - @return The tab window instance, or nil when running in load-only mode.
---@return Source.Windows.WindowSaveTabs | nil
function Controller:getTabWindow() end

---@brief Get the save slot list window.
---
--- - @return The slot list window instance.
---@return Source.Windows.WindowSaveSlot
function Controller:getSlotWindow() end

---@brief Get the save detail panel window.
---
--- - @return The detail panel instance.
---@return Source.Windows.WindowSaveDetail
function Controller:getDetailWindow() end

---@brief Get the visibility of the save/load UI.
---
--- - @return Whether the slot list is visible (treated as the canonical state).
---@return boolean
function Controller:getVisible() end

---@brief Set the visibility of all save/load child windows.
---
--- - @param visible Whether to show or hide the windows.
---@param visible boolean
function Controller:setVisible(visible) end

---@brief Open the save/load UI with the slot list focused.
---
--- Defaults to Load. Pass `"save"` to open the Save tab when tabs are present.
--- Selects the latest existing save after the background slot scan, or the first slot when none exists.
---@param transitionProfile Enums.WindowTransitionProfile | nil
---@param initialMode       Enums.SaveLoadMode | nil
---@param dockPosition      sf.Vector2f | nil
function Controller:open(transitionProfile, initialMode, dockPosition) end

---@brief Close the save/load UI and deactivate all child windows.
---@param onHidden function | nil
function Controller:close(onHidden) end

---@brief Close the save/load UI via cancel and notify the host.
function Controller:closeByCancel() end

---@brief Delegate Q/E and LB/RB navigation to the tab view when present.
---@return boolean
function Controller:handleTabNavigationInput() end

---@brief Apply a zero-based tab selection without changing slot cursor or scroll state.
---@param index integer
function Controller:onTabSelected(index) end

---@brief Notify the coordinator that the slot list cursor index may have changed.
---
--- - @param index The current zero-based slot index, or ``nil`` if no selection.
---@param index integer | nil
function Controller:notifySlotIndexMaybeChanged(index) end

---@brief Handle slot confirmation for saving or loading.
---
--- - @param slot Zero-based slot index selected by the player.
---@param slot integer
function Controller:onSlotConfirm(slot) end

--- Whether the current save or load must finish before switching menu panels.
---@return boolean
function Controller:hasPendingOperation() end

--- Poll the initial scan, write and read requests while the window is open.
---@param deltaTime number
function Controller:onTick(deltaTime) end

---@brief Release tab callbacks, UI subscriptions, and host callbacks.
function Controller:dispose() end
