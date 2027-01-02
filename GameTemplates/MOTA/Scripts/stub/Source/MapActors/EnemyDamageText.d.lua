---@meta Source.MapActors.EnemyDamageText

---@brief Text-only child actor showing enemy damage against the player.
---
--- `EnemyDamageHintLevel` defaults to `Enums.DamageHintLevel.BATTLE`. `NONE` hides expected-damage hints,
--- `BATTLE` shows enemy battle readouts, and `MAP` additionally shows movement-danger cell totals.
--- The configured `requiredItemID` remains a prerequisite at every visible level. Actual damage
--- particles shown after HP loss are not hints and are not suppressed by this setting.
--- Tick is disabled by default. Subclasses that implement Tick events must enable it explicitly.
---@class Source.MapActors.EnemyDamageText: Engine.Actor
---@field EnemyDamageHintLevel                Enums.DamageHintLevel
---@field requiredItemID                      string
---@field textConfig                          string
---@field damageTextOffset                    sf.Vector2f                            Assign a complete vector to change the offset. A zero vector restores the attachment position.
---@field _text                               Engine.PlainText?
---@field _textRenderStates                   sf.RenderStates?
---@field _textDisplayScale                   number | nil
---@field _overlayTexture                     sf.Texture?
---@field _overlayTextureWidth                integer
---@field _overlayTextureHeight               integer
---@field _currentDamageText                  string
---@field _currentCriticalText                string
---@field _currentDamageColorR                integer | nil
---@field _currentDamageColorG                integer | nil
---@field _currentDamageColorB                integer | nil
---@field _currentDamageColorA                integer | nil
---@field _currentOverlayWidth                integer | nil
---@field _currentOverlayHeight               integer | nil
---@field _currentBattlers                    table<integer, Source.Battler.Battler>
---@field _currentParentRevision              integer | nil
---@field _currentPlayerRevision              integer | nil
---@field _attachmentPosition                 sf.Vector2f | nil
---@field _appliedPosition                    sf.Vector2f | nil
---@field _currentOffsetX                     number
---@field _currentOffsetY                     number
---@field _overlayVisible                     boolean
---@field _renderDirty                        boolean
---@field _fillColor                          sf.Color
---@field private _TEXT_TEXTURE_PADDING       integer
---@field private _LOW_DAMAGE_HP_DIVISOR      integer
---@field private _MODERATE_DAMAGE_HP_DIVISOR integer
---@field private _HIGH_DAMAGE_HP_NUMERATOR   integer
---@field private _HIGH_DAMAGE_HP_DENOMINATOR integer
local EnemyDamageText = {}

--- Change the shared hint level and refresh active readouts when it changes.
---@param level Enums.DamageHintLevel
function EnemyDamageText.SetEnemyDamageHintLevel(level) end

---@brief Construct an enemy damage text actor.
---@param texture sf.Texture | nil
---@param rect    sf.IntRect | nil
---@param tag     string | nil
function EnemyDamageText:init(texture, rect, tag) end

--- Prepare a visible readout immediately, or defer it until its layer is shown.
function EnemyDamageText:onCreate() end

---@param elapsedSeconds number
function EnemyDamageText:onWorldWake(elapsedSeconds) end

--- Suspend change notifications until the region wakes.
function EnemyDamageText:onWorldSleep() end

--- Release the readout's change notifications.
function EnemyDamageText:onDestroy() end

--- Refresh visibility and changed predictions for a pending update.
function EnemyDamageText:_refreshOverlay() end

---@brief Resolve the shared colour used for an expected damage value.
---@param damage   integer | nil
---@param playerHP integer
---@return sf.Color
function EnemyDamageText.GetDamageColor(damage, playerHP) end

return EnemyDamageText
