---@meta Source.Utils.WebAnimationCache

---@class Source.Utils.WebAnimationCache
---@field private _path      string
---@field private _previous  table<string, string>
---@field private _confirmed table<string, string>
---@field new                fun(root: string): Source.Utils.WebAnimationCache
local WebAnimationCache = {}

---@param root string
function WebAnimationCache:init(root) end

---@param sourcePath  string
---@param frameAssets Source.Utils.AnimationCache.FrameAsset[]
---@return string
function WebAnimationCache.Fingerprint(sourcePath, frameAssets) end

---@param key         string
---@param path        string
---@param fingerprint string
---@return boolean
function WebAnimationCache:matches(key, path, fingerprint) end

function WebAnimationCache:invalidate() end

---@param key         string
---@param sourcePath  string
---@param fingerprint string
---@return Engine.AnimationSourceData
function WebAnimationCache.LoadSource(key, sourcePath, fingerprint) end

---@param key         string
---@param path        string
---@param data        table<string, Engine.RuntimeDataValue>
---@param fingerprint string
function WebAnimationCache:store(key, path, data, fingerprint) end

function WebAnimationCache:commit() end

return WebAnimationCache
