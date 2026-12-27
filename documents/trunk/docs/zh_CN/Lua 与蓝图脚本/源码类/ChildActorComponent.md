# Source.Components.ChildActorComponent

所有模板都包含该 Lua 组件。每个具名组件在宿主的图层上生成一个子 Actor，详见 [ChildActor 配置](<../../编辑器用户指南/Actor 组件/ChildActor.md#配置步骤>)。

**元数据来源**：`Scripts/Source/Components/ChildActorComponent_meta.lua`

## ChildActorComponent

**继承**：`Engine.Component`

### 属性

| 字段 | 类型 | 默认值 | 说明 |
|---|---|---|---|
| `className` | `string` | `""` | 需要实例化的子 Actor 类名。 |
| `relativePosition` | `sf.Vector2f` | `sf.Vector2f(0, 0)` | 相对于所属 Actor 的位置偏移。 |

### 生成和标识

构造参数 `values` 可以省略，传入时必须是表。缺少的成员使用实际组件类的默认值，包括派生类定义的默认值。

引擎在宿主的 `onCreate` 之后调用 `onAttach(owner)`。组件此时读取 `className` 与 `relativePosition`，成功后返回只包含所生成子 Actor 的数组。未生成时返回空数组。类名留空会跳过生成。引用非 Actor 类或沿父子关系引用祖先类会报错。

此后修改这两个字段不会替换或移动已生成的子 Actor。需要移动时，在该子 Actor 上调用 `child:setRelativePosition(position)`。

`ChildActorComponent.ChildTag(parentTag, componentName)` 返回游戏和楼层预览共用的地图标签。它依次拼接父 Actor 的地图标签、`/child/` 和组件名，将组件名中的 `%` 转义为 `%25`，`/` 转义为 `%2F`。例如 `Guard` 上的 `LeftLantern` 生成 `Guard/child/LeftLantern`。

父 Actor 没有地图标签时，各个子 Actor 也不带标签。它们仍是独立的对象，但不会保存各自的位置或销毁记录。组件改名后，后续生成的标签随之变化，旧标签下的记录不再匹配。手动挂到玩家身上的普通 Actor 可以保留自己的地图标签。例如标签为 `Pet` 的对象，其子项 `Pet/child/Aura` 仍按地图记录恢复位置与销毁状态。

玩家的子项按玩家 ID 和组件路径区分。地图格坐标与随身子项相对偏移的保存规则见[子 Actor 持久化](<../默认玩法/运行时数据、配置与存档.md#子-actor-持久化>)。
