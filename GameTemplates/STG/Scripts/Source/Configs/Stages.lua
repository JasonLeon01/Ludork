local Enemy = require("Enums.GeneralData.Enemy")

---@class Source.Stg.Gun
---@field bonus? string
---@field lanes  { offset: number, angle: number } []

---@type Source.Stg.Gun
local single = { lanes = { { offset = 0, angle = 0 } } }

---@type Source.Stg.Gun
local twin = {
    bonus = "/Game/Assets/Particles/Twin.png",
    lanes = { { offset = -9, angle = 0 }, { offset = 9, angle = 0 } },
}

---@type Source.Stg.Gun
local fan = {
    bonus = "/Game/Assets/Particles/Fan.png",
    lanes = { { offset = -6, angle = -14 }, { offset = 0, angle = 0 }, { offset = 6, angle = 14 } },
}

---@class Source.Stg.Spawn
---@field enemy Enums.GeneralData.Enemy
---@field x     number
---@field y     number
---@field drop? Source.Stg.Gun

---@class Source.Stg.Line
---@field speaker string
---@field text    string

---@class Source.Stg.Stage
---@field waves    Source.Stg.Spawn[][]
---@field intro    Source.Stg.Line[]
---@field outro    Source.Stg.Line[]
---@field nextMap? string

-- One screen per formation, bottom to top. The final formation contains one boss.
---@type table<string, Source.Stg.Stage>
local maps = {
    ["Map_01.json"] = {
        waves = {
            {
                { enemy = Enemy.Scout, x = 170, y = 104 },
                { enemy = Enemy.Scout, x = 320, y = 156, drop = twin },
                { enemy = Enemy.Scout, x = 470, y = 104 },
            },
            {
                { enemy = Enemy.Ember, x = 144, y = 138 },
                { enemy = Enemy.Scout, x = 256, y = 88, drop = fan },
                { enemy = Enemy.Scout, x = 384, y = 88 },
                { enemy = Enemy.Ember, x = 496, y = 138 },
            },
            { { enemy = Enemy.Keeper, x = 320, y = 116 } },
        },
        intro = {
            { speaker = "STG_KEEPER", text = "STG_GATE" },
            { speaker = "STG_PILOT", text = "STG_KEY" },
        },
        outro = {
            { speaker = "STG_KEEPER", text = "STG_OPEN" },
            { speaker = "STG_PILOT", text = "STG_FLIGHT" },
        },
        nextMap = "Map_02.json",
    },
    ["Map_02.json"] = {
        waves = {
            {
                { enemy = Enemy.Ember, x = 152, y = 114 },
                { enemy = Enemy.Seer, x = 320, y = 162, drop = fan },
                { enemy = Enemy.Ember, x = 488, y = 114 },
            },
            {
                { enemy = Enemy.Seer, x = 128, y = 92 },
                { enemy = Enemy.Ember, x = 226, y = 154 },
                { enemy = Enemy.Scout, x = 320, y = 104, drop = twin },
                { enemy = Enemy.Ember, x = 414, y = 154 },
                { enemy = Enemy.Seer, x = 512, y = 92 },
            },
            { { enemy = Enemy.Sovereign, x = 320, y = 116 } },
        },
        intro = {
            { speaker = "STG_SOVEREIGN", text = "STG_CROWN" },
            { speaker = "STG_PILOT", text = "STG_SUN" },
        },
        outro = {
            { speaker = "STG_SOVEREIGN", text = "STG_RELEASE" },
            { speaker = "STG_PILOT", text = "STG_MORNING" },
        },
    },
}

return { maps = maps, single = single, powerSeconds = 60, lives = 6 }
