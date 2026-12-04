local Engine = require("Engine")
local Path = require("Global.Utils.Path")

local BlueprintFiles = {
    SPEC = {
        category = "blueprints",
        root = "./Data/Blueprints",
        suffix = Engine.ResourceFileConstants.DATA_EXTENSION,
        recursive = true,
        required = false
    }
}

function BlueprintFiles.Collect(files, item)
    local relative = Path.NormaliseSeparators((os.path.splitext(item.relativePath)))
    local classPath = "Data.Blueprints." .. relative:gsub("/", ".")
    files[classPath] = assert(item.content)
    return classPath
end

function BlueprintFiles.Publish(state, files)
    local paths = {}
    for classPath in pairs(files) do
        paths[#paths + 1] = classPath
    end
    table.sort(paths)
    local index = {}
    local leafMatches = {}
    for _, classPath in ipairs(paths) do
        index[classPath:gsub("%.", "_")] = classPath
        local leaf = classPath:match("([^%.]+)$")
        local matches = leafMatches[leaf]
        if matches == nil then
            matches = {}
            leafMatches[leaf] = matches
        end
        matches[#matches + 1] = classPath
    end
    for leaf, matches in pairs(leafMatches) do
        if #matches == 1 then
            index[leaf] = matches[1]
        end
    end
    state.blueprintClassPaths = paths
    state.blueprintClassPathIndex = index
    state.blueprintClassData = files
    return paths
end

return BlueprintFiles
