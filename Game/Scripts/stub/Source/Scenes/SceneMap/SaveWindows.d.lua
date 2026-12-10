---@meta Source.Scenes.SceneMap.SaveWindows

---@class Source.Scenes.SceneMap.SaveWindows
---@field new                            fun(scene: Source.Scenes.MapSceneBase, saveGroup?: GlobalCore.FocusGroup): Source.Scenes.SceneMap.SaveWindows
---@field protected _scene               Source.Scenes.MapSceneBase
---@field protected _windowSaveLoad      Internal.UIBase.LazyWindow<Source.Windows.WindowSaveLoad>
---@field protected _pendingSaveLoadOpen Enums.SaveLoadMode | nil
---@field protected _saveLoadMovement    { player: Source.MapActors.Player.Player, enabled: boolean } | nil
local Windows = {}

---@param scene      Source.Scenes.MapSceneBase
---@param saveGroup? GlobalCore.FocusGroup
function Windows:init(scene, saveGroup) end

function Windows.CaptureScreenSnapshot() end

---@return boolean
function Windows:canOpenMenu() end

--- Capture the rendered map before committing pending menu, save-window or quick-save requests.
function Windows:afterRender() end

---@param reason Enums.SaveLoadCloseReason
function Windows:onSaveLoadClose(reason) end

--- Discard scene-local feedback and requests that have not yet captured a frame.
function Windows:cancelPendingRequests() end

--- Bind existing player-dependent windows to the host's current player without creating unused windows.
function Windows:rebindPlayer() end

--- Cancel sessions, release existing windows and discard unused factories.
function Windows:dispose() end

---@param mode Enums.SaveLoadMode
---@return boolean
function Windows:openSaveLoadUI(mode) end

---@return boolean
function Windows:openSaveUI() end

---@return boolean
function Windows:openLoadUI() end

return Windows
