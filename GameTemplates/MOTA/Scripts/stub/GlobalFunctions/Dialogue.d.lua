---@meta GlobalFunctions.Dialogue

---@brief Show a dialogue message on the current map scene by actor tag.
---@param name         string
---@param message      string
---@param refActorTag? string
---@return Engine.AsyncOperation
function Dialogue.ShowMessageByTag(name, message, refActorTag) end

---@brief Show a dialogue message on the current map scene positioned by a direct actor reference.
---@param name    string
---@param message string
---@param actor?  Engine.Actor
---@return Engine.AsyncOperation
function Dialogue.ShowMessage(name, message, actor) end

---@brief Play a non-spatial voice clip and show a dialogue message on the current map scene by actor tag.
---
--- The operation stops its Voice handle on completion, replacement, or scene cancellation.
---@param name          string
---@param message       string
---@param voiceFileName string
---@param refActorTag?  string
---@return Engine.AsyncOperation
function Dialogue.ShowVoiceMessageByTag(name, message, voiceFileName, refActorTag) end

---@brief Play a spatial voice clip relative to an actor and show a dialogue message on the current map scene.
---
--- The operation stops its Voice handle on completion, replacement, or scene cancellation.
---@param name          string
---@param message       string
---@param voiceFileName string
---@param refActor?     Engine.Actor
---@param minDistance?  number
---@return Engine.AsyncOperation
function Dialogue.ShowVoiceMessage(name, message, voiceFileName, refActor, minDistance) end

---@brief Show a selection window on the current map scene.
---@param name?        string
---@param options?     string[]
---@param refActorTag? string
---@param allowCancel? boolean
---@return Engine.AsyncOperation
function Dialogue.ShowSelection(name, options, refActorTag, allowCancel) end

---@brief Show a selection window on the current map scene positioned by a direct actor reference.
---@param name?        string
---@param options?     string[]
---@param refActor?    Engine.Actor | nil
---@param allowCancel? boolean
---@return Engine.AsyncOperation
function Dialogue.ShowRefSelection(name, options, refActor, allowCancel) end

return Dialogue
