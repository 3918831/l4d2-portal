# Task5：BSP 动态模型的接入边界（2026-12-12）

后续状态：[普通brush solid6 hull已完成限定离线实现](task5-remote-brush-implementation.zh-CN.md)，该子项构建为pe-6B1C5620；后续见[BSP点射线进度](task5-bsp-point-progress.zh-CN.md)。以下保留调查时的事实、未实现状态和原始验收合同，不能作为当前任务队列；点射线/SOLID_BSP/root及其余类型仍开放。

本轮完成源码与冻结 engine 的对应核查，尚未实现 BSP 动态适配器。上一轮[模型盒体实现](task5-model-box-progress.zh-CN.md)的 535 个源文件、构建及安装版再次核验一致。离线仍为 **pe-6B1C4A89**，游戏仍为 **pe-6B1B8CFE**；没有新增构建、部署或游戏采集。

## 源码事实与实际编译范围

参考快照仍为 `c6e36f88f0ce10ee115451060d56d3efe0b46c82`。宿主 `engine/engine_inc.vpc` 包含 `enginetrace.cpp`、`cmodel.cpp`、`cmodel_bsp.cpp`。`game/server/server_left4dead2.vpc` 包含 `server_base.vpc`，定义 `TERROR/CSTRIKE_DLL`；base 定义 `GAME_DLL` 并纳入 `doors.cpp`、`func_movelinear.cpp`、共享 `collisionproperty.cpp`。这说明相关宿主分支的编译来源，不证明任一实际游戏实体当前采用该类型。

- `engine/enginetrace.cpp:904–1050`：只有 solid6 进入 VPhysics。brush 点射线交给 BSP；hull 根据 Physics2 支持级别选择地图资源，否则使用原 VCollide。资源缺失会返回“未执行”，外层可继续 BSP 回退，不能将整个 Clip 返回的 clear 当作物理查询已执行。
- `cmodel.cpp:356–390`：原 VCollide 使用 `modelIndex-1`，Physics2 子模型使用 `modelIndex-2`，两者不能共用未经调整的索引。
- `cmodel.cpp:2291–2344`：`CM_TransformedBoxTrace` 把起点和方向转入模型空间，却复制原 extents/offset。这是宿主现有语义；对本项目“完整世界轴玩家 hull 不随门旋转”的合同，不能把该回退认作任意角度的正确 OBB 扫掠。并非声称所有原生 BSP trace 都错误。
- `cmodel_bsp.cpp:95–113,238`：地图销毁卸载各 cmodel 的 VCollide，释放 Physics2 shapes 并清空相关数据。此资源不由 studio 的 MDLCache 引用/帧锁保护。同步 Source/地图代际与资源前后核对是必要条件；前后地址相等本身不是异步寿命保证。
- `doors.cpp:258–268` 与 `collisionproperty.cpp:536–562`：门可能采用 solid6，也可能处于 SOLID_BSP 父层级；后者存在 root-aligned 语义。不能无条件把所有 brush solid/flags 改成 solid6。

两份 Portal 树的 `portal_util_shared.cpp` 都在 `CTransformedCollideable::TestCollision/TestHitboxes` 留有 AABB 变换 TODO，并原样转发原 callback。这里只借鉴几何移入查询空间的思路；该未完成转发不能替代 L4D2 custom/hitbox/root 的适配证明。

## 新增目标二进制事实

冻结 engine SHA `677bbdc3430879a3c2bf25bd3a181791f2286e540260c946425746456cd3ce2f`。使用 REA 复用原 57 条记录，仅增加 12 条针对性证据；原文件保存在 [BSP 证据目录](evidence/task5-brush-2026-12-12/brush-bsp-transformed-abi.json)。已关闭目标，69 条记录快照位于 `.superpowers/sdd/2026-12-11-portal-task5-query-entry.zh-CN/remote-brush/engine-brush-analysis-snapshot.json`。

| 对应路径 | 冻结事实与意义 |
|---|---|
| 原 VCollide 查询 RVA `14de20` → `14dcb0` | brush type=1，index 减1。全局 canonical count=`688464`、array=`688468`、validated count=`68846c`；cmodel stride=`38`，VCollide 位于 `+28`。索引等于 canonical count 仍可能进入后续 fatal 检查，适配器必须自行严格界定范围。 |
| BSP clip RVA `1777c0` → `14c090` → `150690` | collideable slot6：ECX=this、无栈参数、EAX=modelIndex；cmodel headnode=`+24`。BSP clip 返回 AL=1、ret10h，不能据此证明 hull 形状符合我们的合同。 |
| 变换 trace RVA `150690` | `1506c5–1506ed` 原样复制 ray 的三项 extents；`150871–15090a` 只变换起点/方向并重用 offset。证实源码所述分支存在于当前目标，不是凭旧树推断。 |
| Physics2 查询 RVA `14c350` → `14bf40` | index 减2后与 `688618` 比较；数组对象=`68861c`，pointer/count 位于其 `+0/+4`，stride=`44`。与原 VCollide 的 0x38 布局不同。 |
| 既有 VPhysics 分派 `178d70` | brush hull 支持级别>=4才选 Physics2；原分支检查 low15 solidCount、使用 solids[0]，Physics2 检查 `+2` shapeCount。保留原 `CBrushConvexInfo` 按 brush index 读取 contents；模型资源缺失与已执行后的 miss 必须分开。 |

引用返回/flags/model、原逐凸体 contents、完整物理调用 ABI 均复用既有[分派记录](task5-remote-box-progress.zh-CN.md)，没有重新映射实体继承树。上述是静态二进制事实，不是实际地图资源/Physics2 开关或游戏生命周期观察。

SDK 分类为“新增限定资源读取边界，适配待实现”。既有 `PortalBsp::kCollisionModelRequiredBytes=40` 仅保证读取原来需要的 headnode 等字段，不能借此读到 0x38 大小记录中的物理区；它不是本轮发现的旧 SDK 错误，不全量改头文件。

## 下一实施单元与验收

先支持**普通 brush-model solid6 的 hull**，沿用原物理后端、原 ray/hull/mask、原 brush contents 与同域实体归属；这一子集完成不关闭 BSP/其余类型任务。

1. 为当前地图建立有界资源读取：模型索引、两种数组范围、selected cmodel/VCollide、brush contents 表、原物理接口与地图代际。调用前后复核；不保留跨命令原生指针，不建立第二个 owner。
2. 取得“原物理路径确实执行”的正向凭据。优先研究通过已证 bool 内部边界在调用期完成，而不让资源缺失悄然进入不符合 full-hull 合同的 BSP 回退；具体包装仍需 RED/GREEN 和原生对照后才能上线。仅计数 Origin/Angles getter 并不足以分辨两条后端。
3. RED 覆盖 index 的 -1/-2 边界、等于 count、两个 count 不一致、空/坏 solids、Physics2 资源缺失、选择切换、地图/shape/serial 改变、异常和同 Owner poison；失败保持调用者输出。不能只测命中。
4. 用独立预变换几何对照非对称玩家 hull，覆盖 pitch/roll、静止重叠、grazing、mask 排除和多 brush contents；核对完整 trace 字段、原生资源持有与清理。受控资源/归属仍须明确标注，不替代游戏证据。
5. 点射线、SOLID_BSP/root 层级及实际 custom/hitbox/其他 solid 后续分别处理，不用默认盒体或强改 solid 吞掉缺口。之后继续客户端出口完整性/PVS、缩短 ray、实际消费者、C04、参与者选择和唯一提交。

当前没有新游戏步骤。原暂停队列、已有失败、采集和候选包全部保留；旧封存 finalizer 不在改变后的文档上重跑。研究检查点由 [机器核验](evidence/task5-brush-2026-12-12/verification-research.json)记录，完整 Task5 仍开放。
