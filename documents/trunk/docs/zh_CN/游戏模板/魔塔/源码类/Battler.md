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

攻击方 Actor 会将自身格子中心作为 `sourcePosition` 传入。`SwordSlash` 与 `Sparks` 的战斗计时均为 `0.2` 秒，都在第 `0` 秒触发各自资源内的[音效轨道](<../../../编辑器用户指南/通用粒子.md#音效轨道>)，并将 `dmg` 标签设在第 1/15 秒：

- **骷髅（`Skeleton` / `SwordSlash`）**：深红色的 `Blade` 与 `Glow` 弧形刀光扫过目标，同时 `Refraction` 扭曲背后的地图，`SwordSlash.wav` 中的金属切击声与 `dmg` 同步。
- **玩家（`Sparks`）**：`Shockwave` 在火花背后的地图上发出一圈向外扩散的冲击波，`Burst` 中的每颗粒子自然到期时会触发 `Embers` 轨道生成一颗短暂余烬。若需静音 `SparksHit.wav`，可在 `Sparks` 中禁用 `HitSound`。调整色调与强度的示例见[单次播放参数](<../../../Lua 与蓝图脚本/全局与 Core 模块/Core Modules/GlobalCore/地图与雾效.md#gamemapbase>)。

读写单个数值属性时应使用 `getAttr`、`setAttr` 和 `addAttr`。`addAttr` 基于 Base 计算，不会把生效中的修饰效果写入基础值。这三个方法会执行原生校验：属性名未知、数值非有限数，或与生成的 `int` / `float` 类型定义不符时均会失败。其余字段可直接从 `attributes` 读取；批量写入、持久化、效果应用与变更监听则应通过 Ability System 完成。
