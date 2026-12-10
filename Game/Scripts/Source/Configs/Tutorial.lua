---@class Source.Configs.Tutorial.Entry
---@field rect sf.IntRect Fixed rectangle in logical game-screen coordinates.
---@field text string     Unresolved locale source, formatted when the tutorial is displayed.

---@type table<string, Source.Configs.Tutorial.Entry>
local Tutorial = {
    Map01Menu = {
        rect = sf.IntRect.new(16, 16, 32, 32),
        text = "{TUTORIAL_MAP01_MENU}",
    },
    Map01Stairs = {
        rect = sf.IntRect.new(352, 32, 32, 32),
        text = "{TUTORIAL_MAP01_STAIRS}",
    },
    Map01Enemy = {
        rect = sf.IntRect.new(288, 64, 32, 32),
        text = "{TUTORIAL_MAP01_ENEMY}",
    },
    Map01Door = {
        rect = sf.IntRect.new(384, 64, 32, 32),
        text = "{TUTORIAL_MAP01_DOOR}",
    },
    Map01KeyDoor = {
        rect = sf.IntRect.new(512, 256, 32, 32),
        text = "{TUTORIAL_MAP01_KEY_DOOR}",
    },
    Map01Key = {
        rect = sf.IntRect.new(192, 288, 32, 32),
        text = "{TUTORIAL_MAP01_KEY}",
    },
    Map01Potion = {
        rect = sf.IntRect.new(256, 384, 32, 32),
        text = "{TUTORIAL_MAP01_POTION}",
    },
    Map01Gem = {
        rect = sf.IntRect.new(192, 384, 32, 32),
        text = "{TUTORIAL_MAP01_GEM}",
    },
    Map01Equipment = {
        rect = sf.IntRect.new(192, 352, 32, 32),
        text = "{TUTORIAL_MAP01_EQUIPMENT}",
    },
    Map01Recovery = {
        rect = sf.IntRect.new(512, 160, 32, 32),
        text = "{TUTORIAL_MAP01_RECOVERY}",
    },
    Map01EnemyBook = {
        rect = sf.IntRect.new(256, 352, 32, 32),
        text = "{TUTORIAL_MAP01_ENEMY_BOOK}",
    },
    Map01FloorTeleporter = {
        rect = sf.IntRect.new(288, 352, 32, 32),
        text = "{TUTORIAL_MAP01_FLOOR_TELEPORTER}",
    },
    Map01ObstacleTool = {
        rect = sf.IntRect.new(512, 352, 32, 32),
        text = "{TUTORIAL_MAP01_OBSTACLE_TOOL}",
    },
    Map01Flight = {
        rect = sf.IntRect.new(544, 384, 32, 32),
        text = "{TUTORIAL_MAP01_FLIGHT}",
    },
    Map01AttributeShop = {
        rect = sf.IntRect.new(352, 352, 32, 32),
        text = "{TUTORIAL_MAP01_ATTRIBUTE_SHOP}",
    },
    Map01Dialogue = {
        rect = sf.IntRect.new(480, 64, 32, 32),
        text = "{TUTORIAL_MAP01_DIALOGUE}",
    },
    Map01PlayerName = {
        rect = sf.IntRect.new(384, 384, 32, 32),
        text = "{TUTORIAL_MAP01_PLAYER_NAME}",
    },
    Map01Documentation = {
        rect = sf.IntRect.new(576, 128, 32, 32),
        text = "{TUTORIAL_MAP01_DOCUMENTATION}",
    },
    Map01Particles = {
        rect = sf.IntRect.new(192, 128, 32, 32),
        text = "{TUTORIAL_MAP01_PARTICLES}",
    },
}

return Tutorial
