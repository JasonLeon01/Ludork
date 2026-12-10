local Context
local function loadContext()
    if Context == nil then
        Context = require("GlobalFunctions.Context")
    end
    return Context
end

local Dialogue = {}

---@param nodeFunction function
---@return table<string, any>
local function captureDialogueLocalVars(nodeFunction)
    local SceneDialogue = require("Source.Scenes.SceneMap.Dialogue")

    return SceneDialogue.CaptureLocalVars(nodeFunction)
end

---@param scene       Source.Scenes.SceneMap.SceneMap
---@param refActorTag string
---@return Engine.Actor | nil
local function getActorByTag(scene, refActorTag)
    if not bool(refActorTag) then
        return nil
    end
    return scene:getGameMap():getActorByTag(refActorTag)
end

function Dialogue.ShowMessageByTag(name, message, refActorTag)
    refActorTag = refActorTag == nil and "" or refActorTag
    local scene = loadContext().RequireSceneMap()
    return scene:showMessageWithContext(
        name, message, getActorByTag(scene, refActorTag), nil, captureDialogueLocalVars(Dialogue.ShowMessageByTag)
    )
end

function Dialogue.ShowMessage(name, message, actor)
    return loadContext()
        .RequireSceneMap()
        :showMessageWithContext(name, message, actor, nil, captureDialogueLocalVars(Dialogue.ShowMessage))
end

function Dialogue.ShowVoiceMessageByTag(name, message, voiceFileName, refActorTag)
    refActorTag = refActorTag == nil and "" or refActorTag
    local scene = loadContext().RequireSceneMap()
    return scene:showVoiceMessageWithContext(
        name, message, voiceFileName, getActorByTag(scene, refActorTag), nil, false,
        captureDialogueLocalVars(Dialogue.ShowVoiceMessageByTag)
    )
end

function Dialogue.ShowVoiceMessage(name, message, voiceFileName, refActor, minDistance)
    minDistance = minDistance == nil and 64.0 or minDistance
    local scene = loadContext().RequireSceneMap()
    return scene:showVoiceMessageWithContext(
        name, message, voiceFileName, refActor, minDistance, true, captureDialogueLocalVars(Dialogue.ShowVoiceMessage)
    )
end

function Dialogue.ShowSelection(name, options, refActorTag, allowCancel)
    name = name == nil and "" or name
    options = options or {}
    refActorTag = refActorTag == nil and "" or refActorTag
    if allowCancel == nil then
        allowCancel = true
    end
    local scene = loadContext().RequireSceneMap()
    return scene:showSelectionWithContext(
        name, options, getActorByTag(scene, refActorTag), allowCancel, nil,
        captureDialogueLocalVars(Dialogue.ShowSelection)
    )
end

function Dialogue.ShowRefSelection(name, options, refActor, allowCancel)
    name = name == nil and "" or name
    options = options or {}
    if allowCancel == nil then
        allowCancel = true
    end
    return loadContext()
        .RequireSceneMap()
        :showSelectionWithContext(name, options, refActor, allowCancel, nil, captureDialogueLocalVars(
            Dialogue.ShowRefSelection
        ))
end

return Dialogue
