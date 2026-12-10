local Engine = require("Engine")

---@param name      string
---@param root      string
---@param recursive boolean
---@return FileBatchSpec
local function category(name, root, recursive)
    return {
        category = name,
        root = root,
        suffix = Engine.ResourceFileConstants.DATA_EXTENSION,
        recursive = recursive,
        required = false,
        parseData = true,
    }
end

return {
    commonFunctions = category("commonFunctions", "./Data/CommonFunctions", true),
    tilesets = category("tilesets", "./Data/Tilesets", false),
    autoTiles = category("autoTiles", "./Data/AutoTiles", true),
    general = category("general", "./Data/General", false),
    curves = category("curves", "./Data/Curves", true),
    textConfigs = category("textConfigs", "./Data/TextConfigs", true),
}
