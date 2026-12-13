---@meta Source.MapActors.LeaderboardKeeper

--- Offers the current HP score and top scores when server integration is enabled.
---@class Source.MapActors.LeaderboardKeeper: Source.MapActors.ConditionalActor
---@field private _dialogue      Engine.AsyncOperation | nil
---@field private _cancelRequest (fun()) | nil
---@field new                    fun(texture?: sf.Texture, rect?: sf.IntRect, tag?: string): Source.MapActors.LeaderboardKeeper
local LeaderboardKeeper = {}

---@param other Engine.Actor[]
function LeaderboardKeeper:onCollision(other) end

---@param deltaTime number
function LeaderboardKeeper:onTick(deltaTime) end

---@private
function LeaderboardKeeper:_finishInteraction() end

function LeaderboardKeeper:onDestroy() end

function LeaderboardKeeper:onWorldSleep() end

return LeaderboardKeeper
