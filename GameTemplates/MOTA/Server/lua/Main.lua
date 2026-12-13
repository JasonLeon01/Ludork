local Net = require("Framework.Net")
local LeaderboardType = require("Common.Enums.LeaderboardType")
local NetModule = require("Common.Enums.NetModule")
local Guest = require("Guest")
local Leaderboard = require("Leaderboard")

Net.RegisterModule(NetModule.GUEST, Guest)
Net.RegisterModule(NetModule.LEADERBOARD, Leaderboard.New(LeaderboardType.MOTA))
