local Engine = require("Engine")
local appName = assert(arg[3], "Application name is required")
Engine.setAppName(appName)

local GlobalCore = require("GlobalCore")
local GlobalFunctions = require("GlobalFunctions")
local cjson = require("cjson")

---@class RandomMap.Blueprint
---@field reference string
---@field enemy     boolean
---@field item      boolean
---@field door      boolean
---@field stair     boolean

---@class RandomMap.Request
---@field mode       string
---@field savePath   string
---@field playerKey  string
---@field hp         integer
---@field attack     integer
---@field defense    integer
---@field blueprints RandomMap.Blueprint[]

---@class RandomMap.Definition: Class.ClassType<any>
---@field ID?             string
---@field count?          integer
---@field needKeyID?      string
---@field needKeyCount?   integer
---@field stairDirection? string
---@field scriptPath?     string
---@field ATTR_key?       string
---@field plus?           integer
---@field HP_plus?        integer

local colours = { KEY_Y = "Yellow", KEY_B = "Blue", KEY_R = "Red" }
local gems = { ATK = "AttackGem", DEF = "DefenseGem" }

---@param config Source.System.ConfigData
---@return string, integer, integer
local function startCell(config)
    local MapPath = require("Global.Utils.MapPath")
    local MapDataParser = require("Source.SceneComponents.MapBuilder.MapDataParser")
    local path = MapPath.Normalise(config.startMap.value)
    local x, y = config.startPos.value[1], config.startPos.value[2]
    if not MapDataParser.IsWorldManifest(path) then
        return MapPath.WithoutExtension(path), x, y
    end
    local WorldGeometry = require("Global.WorldGeometry")
    local world = Engine.loadData(MapDataParser.GetDataPath(path))
    assert(Class.isInstance(world, "table"), "World manifest must be an object")
    ---@cast world table
    MapDataParser.NormaliseWorld(world, path)
    ---@cast world Global.WorldGameMap.WorldMapData
    local position = sf.Vector2i.new(x, y)
    ---@cast position sf.Vector2i
    for _, region in ipairs(world.regions) do
        if WorldGeometry.RectContainsPosition(region, position) then
            return MapPath.WithoutExtension(region.path), x - region.x, y - region.y
        end
    end
    error("The start position is outside all placed child maps")
end

---@param request RandomMap.Request
---@param config  Source.System.ConfigData
local function referencePlayers(request, config)
    local Player = require("Source.MapActors.Player")
    local players = list():toTable()
    ---@type Source.MapActors.Player.Player | nil
    local selected

    ---@param player Source.MapActors.Player.Player
    local function describe(player)
        players[#players + 1] = {
            key = player.ID,
            name = player:getDisplayName(),
            hp = player:getAttr("HP"),
            attack = player:getAttr("ATK"),
            defense = player:getAttr("DEF"),
        }
    end

    if request.mode == "save" then
        local save = Engine.loadData(request.savePath)
        assert(Class.isInstance(save, "table"), "Save data must be an object")
        ---@cast save Source.GameInstance.SaveData
        assert(save.version == 1, "Unsupported save version")
        assert(Class.isInstance(save.playerKeys, "table") and #save.playerKeys > 0, "Save has no players")
        assert(Class.isInstance(save.players, "table"), "Save players must be an object")
        local selectedKey = bool(request.playerKey) and request.playerKey or save.playerKeys[1]
        local seen = {}
        for _, key in ipairs(save.playerKeys) do
            assert(Class.isInstance(key, "string") and bool(key) and not seen[key], "Invalid or duplicate player key")
            seen[key] = true
            local data = save.players[key]
            assert(Class.isInstance(data, "table"), "Missing saved player data: " .. key)
            local player = Player.FromDict(data)
            assert(player.ID == key, "Saved player ID does not match its key: " .. key)
            describe(player)
            if key == selectedKey then
                selected = player
            end
        end
        for key in pairs(save.players) do
            assert(seen[key], "Unlisted player in the save: " .. key)
        end
    else
        assert(request.mode == "initial" or request.mode == "manual", "Unknown player mode")
        local path = config.startPlayerBlueprint.value
        assert(path:match("^.+%.json$") and not path:find("..", 1, true), "Invalid start player Blueprint path")
        local classPath = "Data.Blueprints." .. path:sub(1, -6):gsub("/", ".")
        selected = Player.InitPlayer(classPath, request.mode == "initial")
        if request.mode == "manual" then
            assert(request.hp > 0 and request.attack >= 0 and request.defense >= 0, "Invalid reference attributes")
            if request.hp > selected:getAttr("MAXHP") then
                selected:setAttr("MAXHP", request.hp)
            end
            selected:getAbilitySystemComponent():setNumericAttributeBases({
                HP = request.hp,
                ATK = request.attack,
                DEF = request.defense,
            })
        end
        describe(selected)
    end
    assert(selected ~= nil, "The selected player is missing from the save")
    return selected, players
end

local function evaluate()
    local requestPath = assert(arg[1], "Request path is required")
    local request = Engine.loadData(requestPath)
    assert(Class.isInstance(request, "table"), "Evaluation request must be an object")
    ---@cast request RandomMap.Request
    local config = Engine.loadData("./Data/Configs/System.json")
    assert(Class.isInstance(config, "table"), "System settings must be an object")
    ---@cast config Source.System.ConfigData
    local GlobalData = require("Global.Data")
    local Data = require("Source.Data")
    local System = require("Source.System")
    local Locale = require("Source.Locale.Core")
    local Enemy = require("Source.MapActors.Enemy")
    local Item = require("Source.MapActors.Item")
    local DoorBase = require("Source.MapActors.DoorBase")
    local Teleporter = require("Source.MapActors.Teleporter")
    local MotaBattleAbility = require("Source.Gameplay.MotaBattleAbility")
    local BattleResultCode = require("Enums.BattleResultCode")
    local StairDirection = require("Enums.StairDirection")

    GlobalFunctions.NodeGraph.initLatent()
    Data.InitializeRuntime()
    System.InstallRuntimeProviders()
    GlobalData.LoadGeneralData()
    GlobalData.LoadCommonFunctions()
    GlobalData.LoadCurves()
    GlobalData.LoadTextConfigs()
    Locale.Init()

    local startMapKey, startX, startY = startCell(config)
    local player, players = referencePlayers(request, config)
    local candidates = list():toTable()
    ---@param reference string
    ---@param role      string
    ---@param value?    number
    local function add(reference, role, value)
        candidates[#candidates + 1] = { reference = reference, role = role, value = value or 0 }
    end
    for _, entry in ipairs(request.blueprints) do
        local reference = entry.reference
        local definition = assert(GlobalData.GetClass(reference), "Missing Actor Blueprint: " .. reference)
        ---@cast definition RandomMap.Definition
        if entry.enemy and Class.isSubclass(definition, Enemy) then
            local enemy = assert(GlobalData.GenActorFromClassPath(reference, "RANDOM_MAP_PREVIEW"))
            assert(Class.isInstance(enemy, Enemy), "Invalid enemy Blueprint: " .. reference)
            ---@cast enemy Source.MapActors.Enemy
            local result = MotaBattleAbility
                .new()
                :calculate(enemy:getAbilitySystemComponent(), GlobalCore.GameplayEventData.new(nil, player))
            local damage = result.data.damage
            assert(math.isFinite(damage) and damage >= 0, "Invalid battle damage: " .. reference)
            assert(
                result.code == BattleResultCode.WIN or result.code == BattleResultCode.CANNOT_DAMAGE
                    or result.code == BattleResultCode.LETHAL_COUNTER_DAMAGE, "Unknown battle result: " .. reference
            )
            add(reference, result.code == BattleResultCode.WIN and "Enemy" or "Blocker", damage)
        elseif entry.door and Class.isSubclass(definition, DoorBase) then
            local colour = colours[definition.needKeyID or ""]
            if colour and definition.needKeyCount == 1 then
                add(reference, colour .. "Door")
            end
        elseif entry.stair and Class.isSubclass(definition, Teleporter) then
            if definition.stairDirection == StairDirection.Up then
                add(reference, "Upstairs")
            elseif definition.stairDirection == StairDirection.Down then
                add(reference, "Downstairs")
            end
        elseif entry.item and Class.isSubclass(definition, Item) then
            local id = definition.ID or ""
            local colour = colours[id]
            if colour and definition.count == 1 then
                Data.GetGeneralItemData(id)
                add(reference, colour .. "Key")
            end
        elseif entry.item and definition.scriptPath == "Consumables/Gem.lua" then
            local role = gems[definition.ATTR_key or ""]
            if role and (definition.plus or 0) > 0 then
                add(reference, role, definition.plus)
            end
        elseif entry.item and definition.scriptPath == "Consumables/Bottle.lua" and (definition.HP_plus or 0) > 0 then
            add(reference, "Healing", definition.HP_plus)
        end
    end
    return {
        success = true,
        selectedPlayerKey = player.ID,
        players = players,
        startMapKey = startMapKey,
        startX = startX,
        startY = startY,
        candidates = candidates,
    }
end

local success, result = xpcall(evaluate, debug.traceback)
local response = success and result or { success = false, error = tostring(result) }
local output = assert(io.open(assert(arg[2], "Result path is required"), "wb"))
assert(output:write(cjson.encode(response)))
assert(output:close())
