local Engine = require("Engine")
local GlobalCore = require("GlobalCore")
local GameMap = require("Global.GameMap")
local GameplayConfig = require("Source.Configs.Gameplay")
local MainConfig = require("Source.Configs.Main")

local Display = GlobalCore.Display
local ResourceFileConstants = Engine.ResourceFileConstants
local FontManager = GlobalCore.FontManager
local RuntimeProviders = Engine.RuntimeProviders

local System = {}

local systemState = {
    title = "",
    fonts = {},
    fontSize = 32,
    windowskinName = "",
    titleBackgroundFile = "/Game/Assets/System/GrassBackground.png",
    coverOpaqueAlpha = 0,
    startMap = "",
    startPlayerClassPath = "",
    startRegion = "",
    startPos = sf.Vector2u.new(0, 0),
    audioConfigValues = {},
    savedScreenImage = nil
}

---@param relativePath string
---@return string
local function blueprintRelativePathToClassPath(relativePath)
    assert(Class.isInstance(relativePath, "string"), "Start player blueprint path must be a string")
    assert(
        string.endsWith(relativePath, ResourceFileConstants.DATA_EXTENSION),
        "Start player blueprint path must end with .json"
    )
    assert(relativePath:sub(1, 1) ~= "/", "Start player blueprint path must be relative")
    assert(not relativePath:find("\\", 1, true), "Start player blueprint path must use / separators")
    assert(not relativePath:find("//", 1, true), "Start player blueprint path contains an empty segment")
    local classRelativePath = relativePath:sub(1, -6)
    assert(bool(classRelativePath), "Start player blueprint path must not be empty")
    assert(classRelativePath:sub(-1) ~= "/", "Start player blueprint path contains an empty segment")
    for segment in classRelativePath:gmatch("[^/]+") do
        assert(segment ~= "." and segment ~= "..", "Start player blueprint path contains an invalid segment")
    end
    return "Data.Blueprints." .. classRelativePath:gsub("/", ".")
end

local function loadAudioConfig()
    local data = Engine.loadData("./Data/Configs/Audio.json")
    assert(Class.isInstance(data, "table"), "Audio configuration must be an object")
    ---@cast data table<string, string | { type: string, base: string, value: string }>
    local values = {}
    for key, setting in pairs(data) do
        if Class.isInstance(setting, "table") and setting.value ~= nil then
            values[key] = setting.value
            if setting.type == "file" and setting.base == "Sounds" and bool(setting.value) then
                GlobalCore.AudioManager.requestSound(setting.value)
            end
        end
    end
    return values
end

function System.Init()
    local systemData = Engine.loadData("./Data/Configs/System.json")
    assert(Class.isInstance(systemData, "table"), "System configuration must be an object")
    ---@cast systemData Source.System.ConfigData
    systemState.title = systemData.title.value
    local size = systemData.gameSize.value
    local gameSize = sf.Vector2u.new(size[1], size[2])
    ---@cast gameSize sf.Vector2u
    systemState.fonts = {}
    for _, font in ipairs(systemData.fonts.value) do
        systemState.fonts[#systemState.fonts + 1] = FontManager.load(font)
    end
    systemState.fontSize = systemData.fontSize.value
    local iconPath = systemData.icon.value
    local cursorPath = systemData.cursor.value
    systemState.windowskinName = systemData.windowskinName.value
    systemState.titleBackgroundFile = systemData.titleBackgroundFile.value
    local coverOpaqueAlpha = systemData.coverOpaqueAlpha.value
    systemState.coverOpaqueAlpha = coverOpaqueAlpha
    systemState.startMap = systemData.startMap.value
    systemState.startPlayerClassPath = blueprintRelativePathToClassPath(systemData.startPlayerBlueprint.value)
    systemState.startRegion = systemData.startRegion and systemData.startRegion.value or ""
    assert(
        systemData.startRegion == nil or Class.isInstance(systemState.startRegion, "string") and bool(systemState.startRegion),
        "Start region must be a non-empty string"
    )
    local startPos = systemData.startPos.value
    systemState.startPos = sf.Vector2u.new(startPos[1], startPos[2])
    local configuredScale = Display.getConfiguredScale()
    local maximumScale = Display.getMaximumWindowedScale(gameSize)
    local _, effectiveScale = MainConfig.GetDisplayScaleOptions(maximumScale, configuredScale)
    if maximumScale ~= nil and effectiveScale ~= configuredScale then
        Display.setScale(effectiveScale)
    end
    Display.initializeDisplay(systemState.title, gameSize, iconPath, cursorPath)
    Engine.DefaultFont = systemState.fonts[1]
    Engine.DefaultFontSize = systemState.fontSize
    Engine.DefaultWindowskinName = systemState.windowskinName
    GameMap.DefaultCoverAlpha = coverOpaqueAlpha
    systemState.audioConfigValues = loadAudioConfig()
    GameplayConfig.Apply()
end

function System.GetConfigValue(configName, settingName)
    if configName == "Audio" then
        return systemState.audioConfigValues[settingName] or ""
    end
    return ""
end

function System.InstallRuntimeProviders()
    RuntimeProviders.installConfig(function (configName, settingName)
        local value = System.GetConfigValue(configName, settingName)
        return Class.isInstance(value, "string") and value or tostring(value)
    end)
end

function System.PlaySE(path)
    if bool(path) then
        return GlobalCore.AudioManager.playSound(path)
    end
    return nil
end

function System.GetTitle()
    return systemState.title
end

function System.GetFonts()
    return systemState.fonts
end

function System.GetFontSize()
    return systemState.fontSize
end

function System.GetWindowskinName()
    return systemState.windowskinName
end

function System.GetTitleBackgroundFile()
    return systemState.titleBackgroundFile
end

function System.SetWindowskinName(name)
    systemState.windowskinName = name
end

function System.GetStartMap()
    return systemState.startMap
end

function System.GetStartPlayerClassPath()
    return systemState.startPlayerClassPath
end

function System.GetStartRegion()
    return systemState.startRegion
end

function System.GetStartPos()
    return systemState.startPos
end

function System.GetCursorSE()
    return System.GetConfigValue("Audio", "cursorSE")
end

function System.GetDecisionSE()
    return System.GetConfigValue("Audio", "decisionSE")
end

function System.GetCancelSE()
    return System.GetConfigValue("Audio", "cancelSE")
end

function System.GetBuzzerSE()
    return System.GetConfigValue("Audio", "buzzerSE")
end

function System.GetSaveSE()
    return System.GetConfigValue("Audio", "saveSE")
end

function System.GetLoadSE()
    return System.GetConfigValue("Audio", "loadSE")
end

function System.GetTitleBGM()
    return System.GetConfigValue("Audio", "titleBGM")
end

function System.GetSavedScreenImage()
    return systemState.savedScreenImage
end

function System.SetSavedScreenImage(image)
    systemState.savedScreenImage = image
end

return System
