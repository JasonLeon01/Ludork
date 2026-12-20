local Engine = require("Engine")
local H5Mota = require("Global.H5Mota")
local Context = require("GlobalFunctions.Context")
local Locale = require("Source.Locale.Core")

---@type fun(key: string): string
local LOC = Locale.GetContent
local GameClear = {}

---@param ending string
---@param score  integer
local function boardLabel(ending, score)
    return string.format("%s    %d", LOC(ending), score)
end

---@class Source.GameClear.Interaction
---@field message? Engine.AsyncOperation
---@field input?   Engine.AsyncOperation
---@field request? Engine.AsyncOperation

---@async
---@param dialogue Source.Scenes.SceneMap.Dialogue
---@param active   Source.GameClear.Interaction
---@param endings  string[]
---@param scores   integer[]
---@return integer | nil
local function chooseBoard(dialogue, active, endings, scores)
    local count = #endings
    local pageSize = count <= 3 and 3 or 2
    local pages = math.ceil(count / pageSize)
    local page = 1
    while true do
        local first = (page - 1) * pageSize + 1
        local last = math.min(first + pageSize - 1, count)
        active.message = dialogue:showResolvedSelection(function ()
            local title = LOC("H5MOTA_CHOOSE")
            local items = {}
            for i = first, last do
                items[#items + 1] = boardLabel(assert(endings[i]), assert(scores[i]))
            end
            if pages > 1 then
                title = string.format("%s  (%d/%d)", title, page, pages)
                items[#items + 1] = LOC("H5MOTA_NEXT")
            end
            items[#items + 1] = LOC("H5MOTA_SKIP")
            return title, items
        end)
        local choice = asyncio.await(active.message)
        local skip = last - first + 1 + (pages > 1 and 1 or 0)
        if choice < 0 or choice == skip then
            return nil
        end
        if first + choice <= last then
            return first + choice
        end
        page = page % pages + 1
    end
end

---@async
---@param scene    Source.Scenes.SceneMap.SceneMap
---@param windows  Source.Scenes.SceneMap.Windows
---@param dialogue Source.Scenes.SceneMap.Dialogue
local function settle(scene, windows, dialogue)
    scene:getGameInstance():endPlayTime()
    local boards = require("Source.Configs.H5MotaBoards")

    local endings = table.orderedStringKeys(boards)
    if #endings == 0 then
        return
    end
    local scores = {}
    for index, ending in ipairs(endings) do
        scores[index] = boards[ending](scene)
    end
    ---@type Global.H5Mota.Score
    local fields = {
        username = "",
        ending = "",
        hp = 0,
        lv = scene:getPlayer().attributes.LEVEL,
        atk = scene:getPlayer().attributes.ATK,
        def = scene:getPlayer().attributes.DEF,
        money = scene:getPlayer().attributes.GOLD,
        experience = scene:getPlayer().attributes.EXP,
    }
    ---@type Source.GameClear.Interaction
    local active <close> = setmetatable({}, {
        __close = function (interaction)
            if interaction.message ~= nil then
                dialogue:cancel(interaction.message)
            end
            if interaction.input ~= nil and interaction.input:getStatus() == Engine.AsyncOperation.PENDING then
                windows:dismissH5MotaName()
            end
            if interaction.request ~= nil and interaction.request:getStatus() == Engine.AsyncOperation.PENDING then
                interaction.request:cancel()
            end
        end,
    })
    local index = chooseBoard(dialogue, active, endings, scores)
    if index == nil or not scene:canSubmitScore() then
        return
    end
    active.input = windows:openH5MotaName()
    local username = asyncio.await(active.input)
    if not Class.isInstance(username, "string") or not scene:canSubmitScore() then
        return
    end
    local send = username == "" and "H5MOTA_SEND_ANONYMOUS" or "H5MOTA_SEND"
    fields.username = username
    fields.ending = assert(endings[index])
    fields.hp = assert(scores[index])
    active.message = dialogue:showResolvedSelection(function ()
        return boardLabel(fields.ending, fields.hp), { LOC(send), LOC("H5MOTA_SKIP") }
    end)
    if asyncio.await(active.message) ~= 0 or not scene:canSubmitScore() then
        return
    end
    active.message = dialogue:showMessage("", "H5MOTA_SENDING", nil, nil, {}, true)
    active.request = H5Mota.SubmitScore(fields)
    local result = asyncio.await(active.request)
    if scene:canSubmitScore() then
        local message = result == "success" and "H5MOTA_SUCCESS" or result == "unknown" and "H5MOTA_UNKNOWN"
            or "H5MOTA_FAILED"
        active.message = dialogue:showMessage("", message, nil, nil, {})
        asyncio.await(active.message)
    end
end

function GameClear.Run()
    if not H5Mota.IsEnabled() then
        local operation = Engine.AsyncOperation.new()
        operation:complete(true)
        return operation
    end
    return Context.RequireSceneMap():runGameClear(settle)
end

return GameClear
