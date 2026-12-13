# Task5 BSP 树与完整盒体值查询

日期：2026-12-12。前置：[完整凸体核](task5-convex-sweep-progress.zh-CN.md)、[子模型快照](task5-bsp-model-snapshot-progress.zh-CN.md)。当前执行 [Task5 子计划 Task8](../../superpowers/plans/2026-12-11-portal-task5-query-entry.zh-CN.md)，范围和 R01–R12 不变。

`PortalBrushModelQuery` 已实现 BSP 树/叶/brush 的完整盒体值查询和结果合并；31 组行为测试及 367 组冻结原生一致性对照通过。它还没有接入同 Owner 的准备缓存、原生归属与实际调用，**不代表完整 BSP/root 运行路径或 Task5 完成**。游戏安装版不变，当前无需采集。

## 实现与源码对应

参考 SHA 仍为 `c6e36f88f0ce10ee115451060d56d3efe0b46c82`。复用已有 engine VPC/分支与两份 Portal 包装调查、冻结 ABI 和 72 条 REA 快照。本轮沿 `engine/cmodel.cpp` 的 BoxLeafnums、RecursiveHullCheck、TraceToBrushList、TestInLeaf、ClipBoxToBrush、IntersectRayWithBoxBrush、ComputeTraceEndpoints 实现适配，另查 `utils/vbsp/map.cpp::AddBrushBevels` 的材质继承规则。没有新增 native 地址、SDK 布局或 REA 会话。

- `Prepare` 将同一模型快照编译为私有不可变树/叶/brush 值；校验完整性、原索引、循环、不可达额外库存、所有引用、contents 与来源/材质，复制字符串。真实面拓扑仅准备一次，查询不再构造平面三元组；失败保留旧 Model。
- `Query` 将树平面与凸体置于共同查询空间，保留原世界轴盒体及 offset。swept 按源码近侧优先、fraction 剪枝；unswept 按源码“先进入后侧、前侧放 FIFO”的次序列叶，仅叶搜索使用 extents+1。按原 brush 次序去重，不能用凸体区间排序求并集替代。
- 保留 general brush 向内离开与 compressed box 向外离开、起点重叠、全程 solid、point 链接、零 fraction 提前结束、mask 全位、swept-only opaque/nodraw、unswept 叶 solid fallback 与原端点重建。
- **只有三个 extents 都严格为零才使用 point 语义。** 任一非零体积（包括原 ray flag 判为点的极小盒体）保留完整轴和 hull 合并；原 ray 不改写。此前已观测的宿主 tiny 分派差异继续明确保留。
- 输出为值 trace、复制 surface、分别记录 contentsBrush/contactBrush 与几何 Feature。surface/entity 原生指针为零；后续必须在原 filter/完整身份/同 Source/Owner 范围中取得实际归属。准备和查询各有计数上限，不能据此承诺时间上限。

## 面与材质的适配边界

真实面按保存的 source labels 匹配材质。旋转盒体所需的新轴没有原生面身份，本实现明确采用“继承第一个保存面的已知材质”的生成面规则，并标记 `generatedSurface`、保留 BoxAxis/EdgeAxis 类型。这借鉴 AddBrushBevels 的 texinfo 继承方式，是**适配设计**，不声称重现未知地图编译器的 side0 重排，也不冒充原 native bevel 的面归属。19 个生成轴命中控制验证该规则的确定性；实际材质/碰撞响应的影响仍须在集成中核对。

返回的 normal/distance/type/signbits 属于共同空间的新平面。与原生对照时不把原模型空间 planeMeta 或测试用实体归属当作相等字段。源 brush 的原始 bevel/所有面 flags 继续用于过滤；没有把新生成材质反过来篡改 mask 语义。

## 旋转点查询的实际 RED 与修正

最初 Query 对零体积点也使用完整盒体附加轴。精确几何区间仍正确，但旋转边角处不同轴的 0.03125 容差会改变进入 fraction 和法线。原生独立预变换面控制 **48/48 失败**，例如第 1 例 native fraction `0.499243736`，原实现 `0.499461919`，法线来自错误的 EdgeAxis。

保留原输入、代码、exe、模块哈希和失败日志后，按 `CM_ClipBoxToBrush<IS_POINT>` 不测 bevel 的规则新增 `PortalConvexSweep::Axes::PointFaces`。该模式只接受严格零 extents；任何非零体积及默认 Complete 模式仍使用全部轴。Query 对真正的点选真实面模式，不能按原 point flag 将微小盒体降维。修正后同一 48 例全部通过，19 组几何核测试和 744 组独立四维对照不回归。

失败版本的 helper 与 Query/kernel cpp 为原件；其中间 kernel header 按基线和已记录的 ValidInput 补丁重建，文件名明确标记 reconstructed，不把它称为独立采集原件。失败 exe、日志、输入和库哈希均保留原件。

## 验证范围

| 检查 | 结果与范围 |
| --- | --- |
| 新值查询行为 | 31 组通过，覆盖顺序/去重、近远树剪枝、unswept FIFO/solid 叶、box/general 差异、全 mask/opaque、tiny、offset、姿态、生成材质、非法/不完整输入、预算及输出保持 |
| 几何核 | 19 组通过；744 独立四维对照仍为 106 hit/638 miss，4 个需要边叉轴才能正确排除的例子保留 |
| 原生单叶 | 204 对照通过；148 hit（52 起点重叠）、56 miss、96 撞击材质核对；最大 fraction 差 5.96046448e-8、left 差 0、位置差 3.81469727e-6 |
| 原生树 | 102 对照通过；实际测试 BSP 的前后叶各含不同 brush/contents，包含 sweep/unswept、点/完整盒体和 offset |
| 原生合并/过滤/solid 叶 | 13 个上轮解析控制改为直接比较产品 Query，全部通过 |
| 原生旋转点 | 48 个独立预变换面控制从 48 失败变为 0 失败；3 姿态 × 8 边角 × 2 offset，交点时间微错开以排除浮点完全平局 |
| tiny 原生观察 | 单列 3 例：swept general 仍与完整体积有意不同；unswept general 与 compressed box 两例一致，不将差异计为通过 |
| 构建 | Debug x86 0 错误/0 警告；独立 `/W4` native/test 编译有既有 C4324 对齐填充警告 |

最终 helper 共 370 次 Clip，其中 367 个一致性对照、3 个 tiny 观察。共同字段比较包括 fraction/left、起止位置、startsolid/allsolid、contents、法线/距离、复制材质/props/flags/disp；排除上述 planeMeta 与测试实体指针。除单叶最大值外，其余只声明在测试阈值内通过，不套用单叶误差最大值。

helper 只加载冻结库、使用自有 BSP 表，最后恢复并逐字节核对。旋转点对照故意将 native 表中的原面独立烘焙，与先前准备的模型值作几何控制，这不证明实时地图缓存失效或借用寿命。没有游戏进程、产品物理模型分配、实际消费者回填或 C04 证据。

## 检查点与下一步

离线 **pe-6B1C7415**，SHA `a40433d417dbc1d2c86961a229659ebc5938b7de6a57c63f7ba84568ec71e9c0`，包 `.superpowers/artifacts/task5-bsp-query/pe-6B1C7415/`；[机器核验](evidence/task5-brush-2026-12-12/verification-bsp-query.json)记录 568 源文件、5 个既有文件变化和 6 个新增源/测试文件。过程 `.superpowers/sdd/2026-12-11-portal-task5-query-entry.zh-CN/bsp-query/` 保留全部 RED/GREEN、三次原生运行、原源码/构建身份及 inline 自查，无代理审查。

下一步是在同一 Source/Owner/map 下实现模型值准备缓存、失效与成本控制，复用已证 outer Clip 的自己持有的 callback 完成原生元数据/身份归属，再处理完整 BSP/root hull、tiny 的实际路由。不得逐 trace Capture，不新建物理模型 Owner，不把只读快照当并发卸载锁。

root BBox、实际 custom/hitbox/其他阻挡类型、client 出口/PVS、缩短 ray、实际消费者、C04、参与者选择和唯一跨面提交保持完整范围。Task5 整体、Task4 实际消费者、旧准备失败及正常穿越/R08 均开放。安装版仍 **pe-6B1B8CFE**、SHA `37befde5a9adb7f118aa871e4e0623fef88a828b7cbbd3ccf863497ad430c055`；没有部署、启动/注入、commit/push 或新游戏步骤。

2026-12-12缓存/归属续作：[同Owner准备缓存与原生外层接线](task5-bsp-owner-progress.zh-CN.md)已完成非root solid1 hull/tiny的离线接线；原生实体由外层调用归属，生成面标记随最终命中保留。地图载荷不变是寿命前提，未认证并发卸载或实际游戏寿命。root/其他类型/实际消费者/C04及完整Task5仍开放。
