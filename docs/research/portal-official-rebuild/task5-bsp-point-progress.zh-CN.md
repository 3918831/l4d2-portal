# Task5：BSP 点射线、偏移坐标与层级标记（2026-12-12）

在[普通 brush hull](task5-remote-brush-implementation.zh-CN.md)之后，已离线接入 brush-model solid1/6 的**零体积点射线**，包括带 root-aligned 标记的 brush 点射线。完整 BSP hull、root BBox/hull、原 custom/hitbox 等类型继续开放；不将这个子项当作完整 Task5。

## 源码、目标与实现

复用[已冻结的 BSP 调查](task5-remote-brush-progress.zh-CN.md)、69条闭合 engine 快照和既有地图/表面布局，没有重开 REA。源码快照仍为 `c6e36f88f0ce10ee115451060d56d3efe0b46c82`，实际 engine VPC 路径不变。

- `enginetrace.cpp:1054–1061,1201–1296`：brush 点射线走 BSP，非 studio 的 mask 不触发 studio hitbox 特例。root 标记设置的 world-axis 指针未被 BSP 变换体消费；这只说明该 BSP 点路径，不适用于 root BBox。
- `cmodel.cpp:56–108,2233–2344`：trace pool、未加载地图的 clear、点/盒体分派及端点重建是不同责任。BSP 变换只旋转命中 normal，保留原模型空间 plane distance/type/signbits。
- `collisionproperty.cpp:468–480,536–562`：root 矩阵和 SOLID_BSP 层级的用途仍保留；不强改原实体 solid 或 flags。
- 两份 Portal 树里未完成的 transformed custom/hitbox 转发仍不能作为实现证明。

`PortalBrushResource::Backend::Bsp` 单独检查 modelIndex-1、完整 cmodel、7种既有 BSP 表、headnode 正/负索引及 surface 表。node validated count 为 canonical+6，surface 为 count+1；空的可选几何表合法，但 numnodes=0 不作为成功查询。地图资源前后重复读取仍是同步借用检查，不是卸载锁或全树内容校验。

同一个 `PortalDynamicNative` 栈代理通过已证 `engine+1777c0` 调用 BSP：4个栈参数、AL bool、ret10h；保留外层原 Clip 的初始化/归属以及原完整 ray/mask。零体积点不要求 VPhysics 接口、VCollide 或 MDLCache。代理设置自己的 custom-ray flag，去掉该路径无用的 root flag，不写原实体。solid1 盒体和原 custom callback 仍拒绝。

源码的 `m_IsRay` 允许 extent²<1e-6 的极小非零盒体；其 unswept BSP 分支仍消费 extents。这类输入明确返回 `remote-brush-point-extents-unsupported`，等待完整 BSP hull 实现，不能冒充零体积点通过。该缺口仍属于原目标，未删除。

## 非零偏移差异与修正

首次真实引擎对照共1,344组，零偏移差异0、非零偏移几何差异432，字段差异168；失败源码、可执行文件、输入库身份及日志均保留。独立值测试也复现该差异。

源/目标 BSP 实际计算 `R⁻¹(start + offset − origin) − offset`；ray 的 start 已是几何中心。仅在自己的点查询代理中，将 origin 调整为 `t + offset − R·offset`，使原生计算回到 `R⁻¹(start − t)`。原 ray 字节、完整 delta、offset、mask 和返回的原点端点约定保持。该补偿是本项目的查询适配，不修改宿主全局算法。

原生返回的 plane distance/type/signbits 继续遵守宿主模型空间约定。与独立预变换几何比较时，normal/端点/fraction 直接比较；distance 转到共同空间后比较，同时检查864次原模型 plane 字段。没有声称原始 plane metadata 与世界空间预变换模型逐字节相同。

## 验证

| 检查 | 结果与范围 |
|---|---|
| 地图资源 | 24组，含空可选表、正/负 headnode、count/delta、表面范围和前后变化 |
| BSP 适配 | 16组，含完整参数、solid1/6、root 点分支、miss、资源缺失、异常/guard、偏移与微小非零盒体拒绝 |
| 同步提供者 | 63组，包含完整身份、serial变化、同Owner restart、无物理资源的真实接线及BSP hull仍拒绝 |
| 相关回归 | 普通brush hull20、原生包装24、无模型物理17通过；未改动studio/缓存/值算法沿用先前证据 |
| 最终 BSP 原生对照 | **1,344变换/1,344独立预变换**；1,056命中含288重叠、288 miss；几何/字段失败0 |
| BSP专项 | 672次真实引擎 root 控制、60次两种 brush contents 的完整 trace mask 对照；无需 VCollide；helper 的地图全局恢复并核对 |
| 最大浮点差 | fraction 4.769e-7，端点0.00003052，normal 1.193e-7，left 2.385e-7，共同空间 plane distance 0.00002432 |
| 原 hull 原生回归 | 468/468，405命中含144重叠、63 miss，分类/字段失败0、13/13模型释放；mask扩展至12例，包含HITBOX位 |
| Debug x86 | 最终0错误、0警告；独立测试保留既有C4324对齐提示 |

点对照直接变换原 BSP planes，经过原始实体姿态及门变换两步，不使用生产 Compose/Euler 提取生成对照。覆盖正反向、旋转/roll、静止、起点重叠、穿出、擦边、非零offset和单独contents筛选。地图、实体与归属仍是 helper 内受控夹具，不是实际游戏地图寿命、客户端PVS或真实调用覆盖。

原 hull 的12例仍使用先前受控 VPhysics 几何，不能与新增 BSP 点路径的混合contents证据混为一谈；真正 Physics2 几何和实际混合contents hull仍待验。最后新增的非零point extent拒绝仅影响该未支持分支；最终点原生helper已重编译重跑，原hull回归输入均不进入此分支。

所有初始编译失败、RED及中间构建保留。提供者初次编译揭示了新header引入Windows max宏的冲突，已将BSP布局依赖收回cpp；随后缺BSP endpoint的行为RED按预期失败并修正。HITBOX mask 的旧拒绝通过旧实现与新断言的隔离对照复现；该对照是补充的基线复现，不称为先于实现的TDD。早期点helper源码在后续增加恢复检查后按确切改动重建了一份，标为 reconstructed，不伪称有当时采集的源码哈希；原可执行文件及库哈希未改。

## 检查点与后续

离线 **pe-6B1C5EDB**，SHA `590488f72b0dc3b9e202903e02546683d9c55771181520ae1c9c84f246dbf2f7`；包 `.superpowers/artifacts/task5-bsp-point/pe-6B1C5EDB/`。[机器核验](evidence/task5-brush-2026-12-12/verification-bsp-point.json)保存550个源文件、10项原源变更、5个新增文件及旧证据/文档快照。游戏仍为 **pe-6B1B8CFE**，SHA `37befde5a9adb7f118aa871e4e0623fef88a828b7cbbd3ccf863497ad430c055`。

下一步完成 SOLID_BSP/root 的完整 hull、极小非零 point-flagged box，以及实际 custom/hitbox/其他阻挡类型，再继续客户端出口/PVS、缩短ray、实际消费者、C04、参与者选择和唯一提交。Task4实际消费者、历史准备失败、普通穿越/R08仍开放。此轮没有部署、启动/注入、commit/push；无新游戏步骤，旧暂停采集队列保持。

2026-12-12后续：[完整BSP几何前置](task5-bsp-model-snapshot-progress.zh-CN.md)已实现只读子模型快照；点路径及本页原生证据保持。完整hull/层级查询仍未完成，不将新快照计作新点回放或游戏验证。
