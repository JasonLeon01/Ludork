local _METADATA = {
    EnemyDamageText = {
        moduleReturn = true,
        attrs = {
            "tickable",
            "collisionEnabled",
            "requiredItemID",
            "textConfig",
            "damageTextOffset"
        },
        bases = {
            { "Engine", "Actor" }
        },
        tickable = {
            type = "bool",
            default = false
        },
        collisionEnabled = {
            type = "bool",
            default = false
        },
        requiredItemID = {
            type = { enum = "Enums.GeneralData.Item", valueType = "string" },
            default = "EnemyBook"
        },
        textConfig = {
            type = "string",
            default = "Enemy/DamageReadout"
        },
        damageTextOffset = {
            type = "sf.Vector2f",
            default = { 0.0, 0.0 }
        }
    }
}

return _METADATA
