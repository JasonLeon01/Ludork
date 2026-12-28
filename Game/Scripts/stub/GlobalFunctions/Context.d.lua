---@meta GlobalFunctions.Context

---@class GlobalFunctions.Context.RefLocal

local Context = {}

---@return GlobalFunctions.Context.RefLocal
function Context.GetRefLocal() end

---@return unknown
function Context.RequireGraphParent() end

---@return unknown
function Context.GetGraphOwner() end

---@return Source.Scenes.MapSceneBase | nil
function Context.GetActiveMapScene() end

---@return Source.Scenes.SceneMap.SceneMap
function Context.RequireSceneMap() end

---@return Source.GameInstance.GameInstance
function Context.RequireGameInstance() end

return Context
