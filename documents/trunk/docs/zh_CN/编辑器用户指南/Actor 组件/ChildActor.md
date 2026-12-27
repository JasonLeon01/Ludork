# ChildActor 组件

所有模板都提供 [`Source.Components.ChildActorComponent`](<../../Lua 与蓝图脚本/源码类/ChildActorComponent.md>)。每个组件可在宿主所在图层生成一个子 Actor。例如，可以在守卫左右两侧各放一盏同类的灯。

## 配置步骤

1. 在[组件列表](<概述.md#配置步骤>)中添加**子 Actor 组件**，将其命名为 `LeftLantern`。
2. 将 `className` 设为 Actor 类引用，例如 `Data.Blueprints.Actors.Lantern`。留空时不生成子 Actor。
3. 用 `relativePosition` 指定以局部像素为单位的偏移，例如 `[-12, 0]`，默认值为 `[0, 0]`。
4. 复制并粘贴该组件，改名为 `RightLantern`，将偏移设为 `[12, 0]`，即可配置另一盏灯。

子 Actor 的类引用不能沿父子关系形成环。魔塔中的 [`Enemy`](<../../游戏模板/魔塔/源码类/Enemy.md>) 自带 `DamageText` 组件，默认生成 [`Source.MapActors.EnemyDamageText`](<../../游戏模板/魔塔/源码类/EnemyDamageText.md>)。
