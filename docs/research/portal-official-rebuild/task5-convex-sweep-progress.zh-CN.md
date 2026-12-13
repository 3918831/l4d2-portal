# Task5 完整凸体扫掠核与 BSP 合并语义

日期：2026-12-12。前置：[BSP 子模型快照](task5-bsp-model-snapshot-progress.zh-CN.md)；当前队列：[Task5 子计划 Task8](../../superpowers/plans/2026-12-11-portal-task5-query-entry.zh-CN.md)。目标和 R01–R12 不变。

本单元实现任意刚体姿态下，完整世界轴盒体与凸体的扫掠/占位几何核，并取得下一层 BSP 合并的原生控制证据。**几何区间不是最终 trace；完整 BSP/root 查询、同 Owner 接入及 Task5 尚未完成。** 没有新的游戏要求。

## 源码与目标边界

参考版本仍为 `c6e36f88f0ce10ee115451060d56d3efe0b46c82`。沿用前次 engine VPC、分支和 Portal 两树的调查，不重新扫描或反汇编已证接口。本轮定向阅读：

| 路径 | 本轮需要保留的规则 |
| --- | --- |
| `engine/cmodel.cpp:790`，`IntersectRayWithBoxBrush` | compressed box 先检查精确区间，再加 0.03125；进入提前，离开向外推；读取 VectorAligned |
| `engine/cmodel.cpp:1121`，`CM_ClipBoxToBrush` | general brush 进入提前，离开向内推；进入必须严格早于离开；point 分支还有前一 brush 的 leftsolid 链接 |
| `engine/cmodel.cpp:1495`，brush list | 保留原遍历次序、contents/mask 全位、重复访问控制；仅 opaque 命中且指定 ignore-nodraw 时检查原面 flags |
| `engine/cmodel.cpp:1720,1773,1958,2112` | unswept 使用完整 extents；遍历/叶 solid、起终点和 fractionleftsolid 有独立语义 |
| `engine/cmodel_private.h:123` | cboxbrush_t 的 mins/maxs 是 VectorAligned，原生 SIMD 要求 16 字节对齐 |
| `public/bspflags.h` | OPAQUE=0x80、IGNORE_NODRAW_OPAQUE=0x2000、SURF_NODRAW=0x80 |

复用冻结 engine 的 outer Clip/BSP 边界和已闭合 72 条 REA 快照。本轮没有新增 ABI、REA 会话、SDK 布局或产品 native 调用。新 helper 只在自己的隔离进程加载冻结库，用测试自有地图表；不访问运行中的游戏。

## 新接口与实现边界

`PortalConvexSweep::Prepare` 从真实非 bevel 面准备私有、不可变 Shape；复用已有 Make 的有界拓扑，保留 double 顶点/边/真实面来源。`Sweep` 不再运行平面三元组拓扑构造。全部分离轴包括真实面法线、查询盒三个轴及物理边与查询轴的叉积；所有非零轴归一化，只删除完全重复轴，不用小叉积阈值丢掉近乎平行的方向。

输入保留完整 center/delta/extents/offset，验证有限值、刚体姿态、ray 分类和轴预算。极小非零 extents 始终保持体积；offset 不移动几何中心，只由将来的 trace 层用于端点。失败不覆盖原输出，准备失败不破坏旧 Shape。

输出分开记录：精确 enter/leave、向外的 paddedEnter/paddedLeave、general brush 向内的 brushLeave、start/endInside、接触轴类别/来源/支撑平面。brushLeave 在近边界可以为负，不能直接当作最终 fractionleftsolid。生成轴明确标为 BoxAxis/EdgeAxis，**没有伪造为原面，也未自动指定材质**。精确不相交而向外 padded 区间相交的情形已覆盖；上层须按原 brush 表示选择规则。

这些都是纯值结果。没有 native 实体归属、mask 合并、树遍历、最终 trace、缓存或运行调用点。Sweep 仍有每次查询的轴构建/分配；计数预算不是时间保证，接入时须审计缓存、失效与实际耗时。

## 验证

1. **17 组行为测试，744 组独立几何对照。** 独立 oracle 将原半空间与移动 AABB 写为 x/y/z/t 四维线性可行域，枚举约束交点求时间区间，不复制产品 SAT 轴。包括立方体、四面体、切角体、任意姿态、非等边盒体、静止、切触、非零 offset、零/微小体积及近乎平行姿态。106 次相交、638 次不相交；最大进入/离开差分别为 `3.88578059e-16` / `1.22124533e-15`。这是这些夹具的数值证据，不是所有退化输入的数学证明。
2. **4 个必须使用边叉轴才能排除的相交假象。** 删除该轴族的工作区 mutant 在第 5 个区间对照即失败；保留精确输入、日志和 mutant。首次 mutant 验证脚本误以为必先出现第 19 个分类失败，实际更早出现区间失败，脚本自身断言也一并保留。
3. **204 组轴对齐原生 BSP 对照。** general/box 两表示 × 17 路径 × 3 组 extents × 2 组 offset；148 次命中（含 52 次起点重叠）、56 次 miss，96 次撞击面材质核对，0 已比较字段失败（fraction/left、起止位置、startsolid/allsolid、contents，以及撞击法线/距离/材质）；未在本单元认证 planeMeta 或实际实体归属。最大 fraction 差 `5.96046448e-8`、left 差 0、位置差 `3.81469727e-6`。native 比较使用源码解释的测试 trace 汇总，不是产品 BSP 汇总实现；任意旋转 full hull 的独立证据来自上一项几何 oracle。
4. **3 个 tiny 输入控制。** 相同微小体积在 swept general brush 被宿主按点处理，出现一次有意记录的差异；unswept general 与 swept compressed box 保持体积。后两者一致，不把第一个差异计为通过或悄悄清零 extents。
5. **13 个独立原生合并/mask/叶控制。** 见下一节；最终 helper 共调用 220 次 Clip。自有 BSP 表绑定恢复并逐字节核对成功；没有产品物理模型分配。
6. **Debug x86 构建通过，0 错误/0 警告。** 独立 native helper 的 `/W4` 保留既有 Request/Guarded 对齐填充 C4324，不能把所有工具输出都称为零警告。相邻已通过测试未无故重跑，旧证据继续保留。

本轮 RED 保留：缺接口、空实现、最初将 general brush 的向内 exit 错当 paddedLeave、去掉边轴的 mutant，以及原生 helper 的两次拒绝。后两次在第 103 例、首次 compressed box 路径触发 native fault：旧字节数组地址模 16 为 8。只把测试 buffer 改为 alignas(16)（模 16 为 0）后全部通过；没有放松适配器 fault/guard 或修改游戏代码。原测试源码、exe、模块哈希和失败日志均归档。

## BSP 下一层已核实的行为

- 两个分离 brush：先从 A 内离开，再撞 B，startsolid、fraction、left 和最终 contents 各保留其来源。
- 两个重叠 brush：point 的 leftsolid 链接受原叶 brush 顺序影响。倒序可能留下不同 left，不能把所有区间排序求并集来冒充原合同。非零 hull 又没有相同的 point 链接。
- 仅 OPAQUE 相关且 mask 指定 IGNORE_NODRAW_OPAQUE 时，swept 路径跳过含 NODRAW 面的 brush；mask 同时包含其他匹配 contents 时不会跳过。unswept 路径没有这条过滤；高位 contents 原样保留。
- 无 brush、mask=0 的 unswept 查询，在仅接触 solid 叶时仍得到 allsolid/startsolid。若同时接触非 solid 叶则不同，故只遍历凸体列表会漏掉行为。

以上是测试自有输入的冻结库观测，不是实际游戏消费者、地图寿命或客户端库存证据。下一单元在 immutable Snapshot 上实现有界树遍历、原 leaf/brush 次序与去重、按表示的区间合并、面归属/生成轴材质策略及端点；保留 tiny 体积，并明确它与宿主 point 优化的差异。随后接同一 Source/Owner 的准备缓存与 root hull 适配，不能逐 trace Capture 或另建模型 Owner。

## 离线检查点

**pe-6B1C6DBE**，SHA `75139b04829505254b4c1b69159f65d2da5bd237e0c1f09ab5972c30f6d00cb0`，包 `.superpowers/artifacts/task5-convex-sweep/pe-6B1C6DBE/`。[机器核验](evidence/task5-brush-2026-12-12/verification-convex-sweep.json)记录 562 源文件（原 555 中只有两个项目清单变化，新增 7 个源/测试文件）及旧证据保全。过程位于 `.superpowers/sdd/2026-12-11-portal-task5-query-entry.zh-CN/bsp-convex/`，inline 自查，无代理审查。

游戏安装仍为 **pe-6B1B8CFE**、SHA `37befde5a9adb7f118aa871e4e0623fef88a828b7cbbd3ccf863497ad430c055`。未部署、启动/注入、commit/push，也未要求新采集。完整 BSP/root hull、root BBox、实际 custom/hitbox/其他类型、client 出口/PVS、缩短 ray、实际消费者、C04、参与者选择和唯一跨面提交继续开放；完整 Task5、Task4 实际消费者、旧准备失败及正常穿越/R08 均未关闭。


## 后续：BSP值查询与点轴修正

[2026-12-12 BSP树/brush Query](task5-bsp-query-progress.zh-CN.md)已实现31组/367原生对照的离线子单元，pe-6B1C7415。零体积点若沿用完整盒体附加轴，会改变旋转边角的容差/法线；保留48例RED后新增仅限严格零extents的PointFaces，全部转绿。默认完整几何核和任何非零体积不缩减，19组/744独立对照通过。下一步是同Owner缓存/失效及实际归属，不重复旧几何调查；完整Task5仍开放。
