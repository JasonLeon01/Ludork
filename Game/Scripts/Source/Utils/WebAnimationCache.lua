local Engine = require("Engine")
local AnimationCache = require("Source.Utils.AnimationCache")

---@class Source.Utils.WebAnimationCache
local WebAnimationCache = {}

function WebAnimationCache:init(root)
    self._path = os.path.join(root, "AnimationInputs.json")
    self._previous = {}
    self._confirmed = {}
    if os.path.isfile(self._path) then
        local readable, record = pcall(Engine.loadData, self._path)
        if readable and Class.isInstance(record, "table") then
            ---@cast record table
            for key, value in pairs(record) do
                if Class.isInstance(key, "string") and Class.isInstance(value, "string") then
                    self._previous[key] = value
                end
            end
        end
    end
end

function WebAnimationCache.Fingerprint(sourcePath, frameAssets)
    local paths = {}
    for _, asset in ipairs(frameAssets) do
        paths[#paths + 1] = asset.path
    end
    return Engine.getAnimationCacheFingerprint(sourcePath, paths)
end

function WebAnimationCache:matches(key, path, fingerprint)
    if self._previous[key] == fingerprint and os.path.isfile(path) then
        self._confirmed[key] = fingerprint
        return true
    end
    return false
end

function WebAnimationCache:invalidate()
    for key in pairs(self._previous) do
        if self._confirmed[key] == nil then
            Engine.SaveWriteRequest.write(self._path, self._confirmed)
            return
        end
    end
end

function WebAnimationCache.LoadSource(key, sourcePath, fingerprint)
    local source = Engine.loadData(sourcePath)
    assert(Class.isInstance(source, "table") and source.type == "animation", "Invalid animation source: " .. key)
    ---@cast source Engine.AnimationSourceData
    local assets = AnimationCache.GetFrameAssets(source, key)
    assert(WebAnimationCache.Fingerprint(sourcePath, assets) == fingerprint, "Animation inputs changed: " .. key)
    return source
end

function WebAnimationCache:store(key, path, data, fingerprint)
    Engine.SaveWriteRequest.write(path, data)
    self._confirmed[key] = fingerprint
end

function WebAnimationCache:commit()
    Engine.SaveWriteRequest.write(self._path, self._confirmed)
end

return class(WebAnimationCache)
