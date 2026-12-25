---@meta Source.Scenes.SceneMap

---@class Source.Scenes.SceneMap.SceneMap: Source.Gameplay.GameplayScene
---@field new                                       fun(): Source.Scenes.SceneMap.SceneMap
---@field private _gameOverRequest                  { player: Source.MapActors.Player.Player, gameMap: GameMap } | nil
---@field private _gameClear                        { operation: Engine.AsyncOperation, task: AsyncioTask } | nil
---@field protected _maps                           Source.Mota.MapSession
---@field private _dialogue                         Source.Scenes.SceneMap.Dialogue
---@field protected _windows                        Source.Scenes.SceneMap.Windows
---@field private _tutorials                        Source.SceneComponents.Tutorial
---@field private _playerHUD                        Source.Windows.PlayerAttrHUD
---@field private _regionTitleUI                    Source.Scenes.SceneMap.RegionTitle.Controller
---@field private _mapClickMoveBlockedUntilLateTick boolean
local Scene = {}

function Scene:cancelAutoPath() end

---@return Engine.AsyncOperation
function Scene:openPlayerName() end

---@return boolean
function Scene:canSubmitScore() end

---@private
---@param resumePlay boolean Resume this run when a new dialogue takes over.
function Scene:_interruptGameClear(resumePlay) end

--- Run one settlement task for this map and share its result across concurrent callers.
---@param settle fun(scene: Source.Scenes.SceneMap.SceneMap, windows: Source.Scenes.SceneMap.Windows, dialogue: Source.Scenes.SceneMap.Dialogue)
---@return Engine.AsyncOperation
function Scene:runGameClear(settle) end

---@brief Forward per-frame updates to the game map and handle menu open trigger.
---
--- - @param deltaTime Elapsed time in seconds.
---@param deltaTime number
function Scene:onTick(deltaTime) end

---@brief Forward late-update to the game map.
---
--- - @param deltaTime Elapsed time in seconds.
---@param deltaTime number
function Scene:onLateTick(deltaTime) end

---@brief Load and generate a game map from data.
---
--- - @param mapPath Path to the map data file.
--- - @return Resolved map data file path.
---@param mapPath         string
---@param initialPosition sf.Vector2i | nil
---@return string
function Scene:loadMap(mapPath, initialPosition) end

function Scene:refreshLocale() end

---@param teleporter Source.MapActors.Teleporter.Teleporter
---@param step       integer
---@return boolean
function Scene:requestFloorStep(teleporter, step) end

---@param player Source.MapActors.Player.Player
---@param delay  number
function Scene:requestGameOver(player, delay) end

---@brief Show a dialogue message window.
---
--- - @param name Speaker name.
--- - @param message Message text.
--- - @param refActor Optional reference actor for positioning.
--- - @param localeArgs Optional raw locale values inserted after translating the message template.
--- - @return An operation completing with true when dialogue finishes.
---@param name        string
---@param message     string
---@param refActor?   Engine.Actor | nil
---@param localeArgs? table<string, any>
---@return Engine.AsyncOperation
function Scene:showMessage(name, message, refActor, localeArgs) end

--- Play a voice clip owned by this dialogue, stopping it on completion or cancellation.
---@param name          string
---@param message       string
---@param voiceFileName string
---@param refActor      Engine.Actor | nil
---@param minDistance   number | nil
---@param spatial       boolean
---@return Engine.AsyncOperation
function Scene:showVoiceMessage(name, message, voiceFileName, refActor, minDistance, spatial) end

---@brief Show a selection window with multiple options.
---
--- - @param name Window title.
--- - @param options List of option strings.
--- - @param refActor Optional reference actor for positioning.
--- - @param allowCancel Whether the player can cancel.
--- - @param localeArgs Optional raw locale values inserted after translating each text template.
--- - @return An operation completing with the selected option index, or -1 for player cancellation.
---@param name         string
---@param options      string[]
---@param refActor?    Engine.Actor | nil
---@param allowCancel? boolean
---@param localeArgs?  table<string, any>
---@return Engine.AsyncOperation
function Scene:showSelection(name, options, refActor, allowCancel, localeArgs) end

---@brief Bind the primary player, rebind UI, and load that player's stored map.
function Scene:applyPrimaryPlayer() end

---@brief Show the current-map monster handbook.
---@return boolean
function Scene:showEnemyBook() end

---@brief Show the visited-floor teleporter preview window.
--- Requires the teleporter item and at least one recorded floor in the current region.
--- A single available floor opens its telepoint list directly.
---@return boolean
function Scene:showFloorTeleporter() end

--- Open visited shops when recording is enabled, the player owns Teleport, and the scene permits a window.
---@return boolean
function Scene:showShopRecords() end

---@brief Request the in-game menu to open on the next render pass.
---@return boolean
function Scene:openMenu() end

---@brief Open the item window without the menu.
---@return boolean
function Scene:openItemUI() end

---@brief Open the equipment window without the menu.
---@return boolean
function Scene:openEquipUI() end

---@brief Quick-save to the next empty standard slot after the next render pass.
---@return boolean
function Scene:quickSave() end

---@brief Quick-load the most recently modified standard save.
---@return boolean
function Scene:quickLoad() end

---@brief Open the map-bound shop and wait until it closes.
---
--- - @param buyItemIDs Item IDs available for purchase.
--- - @param canSell Whether selling is available.
--- - @return An operation completing with true when the shop closes.
---@param buyItemIDs string[]
---@param canSell    boolean
---@param actor?     Engine.Actor Shop placement to record after opening.
---@return Engine.AsyncOperation
function Scene:openShop(buyItemIDs, canSell, actor) end

---@brief Open the map-bound attribute shop and wait until it closes.
---
--- - @param actor The actor whose avatar is shown.
--- - @param shopName Locale key for the shop name.
--- - @param shopDescription Locale key for the shop description.
--- - @param abilities Mapping of player attribute names to purchased increments.
--- - @param priceRef Mutable reference containing a shared price or ordered price list.
--- - @param priceIncrement Amount added to the price after each purchase.
--- - @param moneyName Player info component attribute used as currency.
--- - @return An operation completing with true when the shop closes.
---@param actor           Engine.Actor
---@param shopName        string
---@param shopDescription string
---@param abilities       table<string, integer>
---@param priceRef        GlobalFunctions.Utils.NodeReference<integer | integer[]>
---@param priceIncrement  integer
---@param moneyName       string
---@return Engine.AsyncOperation
function Scene:openAttrShop(actor, shopName, shopDescription, abilities, priceRef, priceIncrement, moneyName) end

---@param targetMap             string
---@param targetPosition        sf.Vector2i
---@param moveEnabled           boolean
---@param findNearest           boolean
---@param record                boolean
---@param targetStairDirection? Enums.StairDirection
---@return boolean
function Scene:requestTeleporterTransfer(
    targetMap, targetPosition, moveEnabled, findNearest, record, targetStairDirection
) end

---@brief Teleport the player to the centre-symmetric tile on the current map when passable.
---
--- - @return True when the teleport succeeds.
---@return boolean
function Scene:tryCenterSymmetricTeleport() end

---@brief Teleport the player to the same coordinates on an adjacent region floor when passable.
---
--- - @param step Region-list offset; +1 goes upstairs and -1 goes downstairs.
--- - @return True when the teleport succeeds.
---@param step integer
---@return boolean
function Scene:tryAdjacentFloorSamePos(step) end

---@param mapKey string
---@return string
function Scene:resolveRegionMapPath(mapKey) end

---@return boolean
function Scene:isTutorialBlocking() end

---@return boolean
function Scene:isDialogueBlocking() end

---@private
function Scene:_cancelInteractions() end

---@private
---@return boolean
function Scene:_isMapClickMoveBlocked() end

---@private
---@param mapInputEnabled boolean
function Scene:_updateVirtualJoystickMovement(mapInputEnabled) end

---@param name       string
---@param message    string
---@param refActor   Engine.Actor | nil
---@param localeArgs table<string, any> | nil
---@param localVars  table<string, any>
---@return Engine.AsyncOperation
function Scene:showMessageWithContext(name, message, refActor, localeArgs, localVars) end

---@param name          string
---@param message       string
---@param voiceFileName string
---@param refActor      Engine.Actor | nil
---@param minDistance   number | nil
---@param spatial       boolean
---@param localVars     table<string, any>
---@return Engine.AsyncOperation
function Scene:showVoiceMessageWithContext(name, message, voiceFileName, refActor, minDistance, spatial, localVars) end

---@param name        string
---@param options     string[]
---@param refActor    Engine.Actor | nil
---@param allowCancel boolean | nil
---@param localeArgs  table<string, any> | nil
---@param localVars   table<string, any>
---@return Engine.AsyncOperation
function Scene:showSelectionWithContext(name, options, refActor, allowCancel, localeArgs, localVars) end

---@param mapKey              string
---@param telepoint           sf.Vector2u
---@param previewSize         integer
---@param previewScale        number
---@param showTelepointMarker boolean
---@return sf.Texture
function Scene:buildFloorMapPreview(mapKey, telepoint, previewSize, previewScale, showTelepointMarker) end

---@param mapKey string
---@return string, integer, integer
function Scene:getFloorMapPreviewRevision(mapKey) end

function Scene:clearFloorMapPreviewCache() end

---@param mapFile string
---@return string | nil
function Scene.FindRegionForMap(mapFile) end

---@param mapPath string
---@return string
function Scene.NormaliseRegionMapName(mapPath) end

---@param region string
function Scene.ShowRegionTitle(region) end

---@return boolean
function Scene.IsMenuOpenTriggered() end

function Scene.ConsumeMapClickMoveInput() end

return Scene
