# Source.Battler

`Battler` 是 `Enemy` 与 `Player` 的 Lua 玩法基类。各具体子类会依据通用数据构造生成的 Attribute Set，并持有用于管理属性、能力、效果与标签的 Ability System Component。

**元数据来源**：`Scripts/Source/Battler_meta.lua`

## 运行时状态

| 字段 | 类型 | 默认值 | 说明 |
|---|---|---|---|
| `attributes` | `GlobalCore.AttributeSet` | — | 运行时生成的 Attribute Set；具体子类会将其类型收窄为 Enemy 或 Player。 |
| `_abilitySystemComponent` | `GlobalCore.AbilitySystemComponent` | — | 属性、能力、效果与标签的私有持有者。 |

## 运行时 API

实例方法省略隐式接收者 `self`（`Source.Battler`）。

| 方法 | 参数 | 返回值 | 说明 |
|---|---|---|---|
| `init` | `attributes: GlobalCore.AttributeSet` | — | 接收一个 Attribute Set，并创建对应的 Ability System Component。 |
| `getAbilitySystemComponent` | — | `GlobalCore.AbilitySystemComponent` | 返回当前的 Ability System Component。 |
| `getAttr` | `name: string`, `base?: bool = false` | `number` | 返回数值属性的当前值（Current）；`base` 为 `true` 时返回基础值（Base）。 |
| `setAttr` | `name: string`, `value: number` | — | 通过 Ability System 设置数值属性的基础值，并重新计算当前值。 |
| `addAttr` | `name: string`, `delta: number` | — | 为数值属性的基础值增加 `delta`；传入负数表示减少。 |
| `playAttackAnimationAt` | `scene: Source.Scenes.MapSceneBase`, `targetPosition: sf.Vector2f` | `animation: GlobalCore.Animation?`, `duration: number`, `damageTime: number` | 在目标格中心同时播放 `animationKey` 对应的帧动画和 `particleKey` 对应的粒子特效。依次返回帧动画对象（无帧动画时为 `nil`）、攻击时长和伤害飘字延迟，后两项以秒为单位。两个键均为空时返回 `nil, 0, 0`。 |

`duration` 取帧动画视觉时长与[粒子发射时长](<../../../Lua 与蓝图脚本/全局与 Core 模块/Core Modules/GlobalCore/地图与雾效.md#gamemapbase>)中的较大值。`damageTime` 取两种特效在 `[0, duration]` 内最早的 `dmg` 标签时间。范围内没有匹配标签时返回 `0`。例如，`Wizard` 的粒子特效 `WaterRing` 在 `0.26` 秒时触发飘字，早于帧动画 `waterspread` 约 `0.367` 秒处的标签。

当 `particleKey` 为 `"Sparks"` 时，还会在目标格中心播放 `Audio.sparksHitSE` 指定的打击音（默认为 `SparksHit.wav`，留空则静音）。默认 `Sparks` 发射时长为 `0.2` 秒；音效和剩余粒子均不会延长等待时间。

`Burst` 中每颗粒子自然到期时，会触发 `Embers` 轨道产生一颗短暂的余烬。`dmg` 标签位于第 1/15 秒。调整色调和强度的示例见[单次播放参数](<../../../Lua 与蓝图脚本/全局与 Core 模块/Core Modules/GlobalCore/地图与雾效.md#gamemapbase>)。

读写单个数值属性时应使用 `getAttr`、`setAttr` 和 `addAttr`。`addAttr` 基于 Base 计算，不会把生效中的修饰效果写入基础值。这三个方法会执行原生校验：属性名未知、数值非有限数，或与生成的 `int` / `float` 类型定义不符时均会失败。其余字段可直接从 `attributes` 读取；批量写入、持久化、效果应用与变更监听则应通过 Ability System 完成。
