# Task5：物理值结果、接触边界与非零体积

> 本页保留 pe-6B1CF819 的历史检查点；当前执行入口见[同一 Owner 的物理值缓存](task5-physical-owner-progress.zh-CN.md)。

日期：2026-12-12。接续[凸体值几何](task5-physical-value-progress.zh-CN.md)。本轮新增 `PortalPhysicalTraceValue`，把准备好的凸体并集转换为完整的几何 trace 值；修正贴面、盒角和 DAZ/FTZ 下的输入退化。**它仍是离线值组件，没有接入 Owner、动态模型缓存或运动消费者。** R01—R12 不变，静态 tiny 查询仍明确不可用，完整 Task5 继续开放。

离线构建 **pe-6B1CF819**，SHA `33dbcefd3d9187bd615e23a891e5548ad70806cb00d66520cc0f8dadcf5ff1d7`，包 `.superpowers/artifacts/task5-physical-trace/pe-6B1CF819/`；见[验证清单](evidence/task5-brush-2026-12-12/verification-physical-trace.json)。Debug x86 为 0 警告、0 错误，安装版 **pe-6B1B8CFE** 未变。没有游戏采集、部署、启动/注入、提交、推送或新 REA 会话。

## 1. 依据与实现范围

参考快照仍为 `c6e36f88f0ce10ee115451060d56d3efe0b46c82`，沿用已核实的 TERROR/engine 分流和 VPhysics 边界；Portal shared 文件是机制参考，不把它认作已经编入 L4D2 的产品类。

| 依据 | 可得出的结论 |
| --- | --- |
| 两树 `game/shared/portal/portal_util_shared.cpp` 的 world/Tube/wall/remote 查询、属性回填和合并 | 原机制调用无 mask 的物理 `TraceBox`，随后按来源回填属性；Tube 不采纳 startsolid。原生结果、最终实体/材质归属、过滤是不同责任。 |
| 两树 `game/shared/portal/portalsimulation.cpp::RayIsInPortalHole` | 孔径判定也消费物理 trace 的 DidHit，不能只补动态 tiny 而忽略静态前置查询。 |
| `staticcollisionpolyhedroncache.cpp` 的凸体复制与缓存 | 支持准备期缓存值几何的思路；不证明动态模型可一直借用或逐凸体属性已经恢复。 |
| 已冻结的 Legacy `a9530` 与现有 GroupNative slot37 | 原始结果 fraction/left、起终点、法线与 `distance=dot(normal,end)` 的外层合同；距离包含 ray offset，不是几何支持面距离。复用已有证据，没有新猜 ABI。 |
| 本轮冻结 VPhysics helper | 观察 raw overlap、多个凸体、普通接触回退和短/长 ray 差异；不是实际游戏实体、缓存寿命或 Physics2 认证。 |

新组件接收 1—512 个凸体的 float32 顶点，在准备期生成不可变 Shape。查询保留完整非零 extents，仅精确零体积选择 PointFaces；并集取最早接触，同时间保留输入顺序，起点重叠优先。失败不修改旧 Model 或输出。计数上限不是准备或查询的耗时保证。

本轮明确的值合同是：初始重叠返回 fraction0、startsolid/allsolid1、left0、零法线；即使路径随后离开也如此，这是所测 raw physical 行为，不能解释成全程被包围。普通接触使用单位支持法线与现有 `.03125` 回退，起终点保留 offset，距离按返回法线和终点计算。非零 fraction 若舍入为1，使用前一个 float，保留已确认接触的分类。

**这是一项明确的值适配，不是零售 GJK 的逐位复刻。** `contents=1` 只表示无 mask 的统一实体内容占位合同；surface、实体指针和原生面号未生成。`piece` 是输入凸体顺序，`feature` 是值几何特征，不是原生编译 BVH/面/材质身份。逐凸体 contents、真实材质、动态形状更新和实际 Physics2 仍须完成。

## 2. 修复与反向验证

- 旧轴归一化先算倒数再乘，在精确轴向上可能偏离 ±1 一个 double ULP，导致贴面被判在外。现改为逐分量除以长度，不增加 epsilon。原 RED 与修正前核保留，原有 BSP 对照通过回归。
- 三角剖分内部对角线不是凸体棱边，加入它们会产生多余斜轴，使八个盒角的接触出现数值误判。凸包仍保留闭合三角网的全部边，新增 featureEdges 仅排除**精确共面**的内部边；真实非共面棱全部保留。84 个排列的特征边集合由原 Fraction 定向数据独立检查。恢复全部对角线的 mutant 在盒角测试失败；删除所有棱边的 mutant 在独立 4D 证实的旋转 miss 上失败。
- DAZ/FTZ 会把普通 float 转换中的最小非零输入读成零。新 `PortalFloatValue` 为几何核和凸包提供精确输入转换，并为 trace 输出提供含 ties-to-even 的非正规数舍入；不改变浮点控制模式。修正前一个位于面外的最小非零点被误判为命中，RED 已保存。现在点保持 miss，具有非零宽度的盒体正确 hit，端点位模式保留；非最近舍入模式明确拒绝且保留输出。
- 另存了大 delta 的端点接触 RED：几何命中因 fraction 舍入成1而丢失。修正使用最接近1且小于1的 float，没有扩大几何容差。它是值结果量化规则，不宣称原生采用同样规则。

`PortalConvexSweep.cpp` 和新 trace cpp 在工程中显式 `/fp:strict`，原 PointHull/PointSweep 的 strict 设置保留。新增共用转换不修改 SDK ABI、原始 native ray 或线程控制模式；整个工程本轮只认证 Debug x86，单元另外验证 `/O2 /fp:strict`。

## 3. 原生观察必须与值正确性分开

### 轴对齐与凸体并集

四个模型分别覆盖单体、分离、相接和重叠的两个盒体。6 种 extents、接近/退出/静止/擦边以及仅诊断用的强制 hull 标志，共 **2,816 次原生查询**；模型4/4、多面体7/7释放，原 ray 不变。最终所有值结果通过独立 Fraction slab oracle，比较的分类、fraction、法线、起终点、距离和内容字段无差异。此批中输入顶点与导出顶点的值结果也一致；这不能外推到任意原生编译几何。

相对原生有 **136 个分类/重叠差异**，均保留：38 个 canonical tiny 点分流、4 个手工零体积 hull 诊断、12 个精确终点接触却被原生报为初始重叠、62 个初始边界距不超过1e-6的观察，以及20个其余近终点/擦边/近起点差异。这里的1e-6仅用于整理记录，**不是产品或 oracle 的新增容差**；没有把这些差异计为相等，也没有复制错误的起点重叠来迎合 native。

### 旋转、斜向与短/长 ray

四组姿态、点/tiny/普通盒体及径向、穿透、静止、擦边路径，共 **720 次原生查询**，独立 4D oracle 的几何分类与初始重叠全部通过。模型1/1、多面体1/1释放。

原生仍有11个分类差异：9个是 tiny 边角命中被点路径漏掉；另外2个是同一旋转姿态/路径，点和 tiny 的长 ray 都返回 clear，但短 ray 命中。case606/607、661/662只改变 delta 长度，起点和模型姿态相同。日志还出现一次无法定位到具体 case 的求解未收敛提示，**尚未证明它与这两个 miss 的因果关系**。这些现成输入足以继续研究缩短 ray，不需要用户重复采集，也不能把短 ray 的结果直接线性换算成原始完整 ray 的正确结果。

455 个排除 tiny 后、两边都有效命中的样本，最大 fraction 差 `1.1920929e-7`、法线分量差 `1.4901161e-7`、距离差 `3.0517578e-5`、终点差 `2.2888184e-5`；沿返回法线测得回退约 `0.03123823—0.03126868`。这支持所测普通接触的 `.03125` 值策略，不认证所有 GJK margin/radius、编译模型、混合材质或边界行为。

最终代码重新执行这两批，原始记录与前一有效版逐记录一致；这些是回归，不能累加成更多独立覆盖。初版、归一化诊断、特征边修正、最终回归的 raw/输入/源码/exe 均保留。

## 4. 验证结果

| 检查 | 本轮最终结果 |
| --- | --- |
| 物理值 trace | 17 组，普通与优化构建均通过；含并集、重叠、失败事务、贴面/盒角、真实棱边、DAZ/FTZ、舍入和端点分类；两项几何 mutant 均失败。 |
| 顶点凸包与 sweep | 12 组/84 个 Fraction 认证排列、5 组 sweep 通过；256 顶点上限、薄体积与既有精确符号检查保留。 |
| 导出几何回归 | 2,340 个独立**值**对照，2,016 hit/324 miss，88 个非零体积见证，0 分类/区间/单位法线差异；不是2,340次 native trace。模型1/1、多面体3/3。 |
| 原几何核 | 19 组/744 个 4D 对照、4 个必须保留棱边的 miss；没有调整旧 oracle 默认容差。 |
| BSP | Query31、Cached10组；367 个原生对照通过（204 leaf/102 tree/13 composition/48 rotated point），helper 自有 globals 恢复确认，tiny 的3项既有观察仍单列。 |
| 构建及资源 | Debug x86 0 警告/0 错误；standalone 的既有 C4324 对齐提示保留。冻结模块及安装 DLL 不变，所有有效 helper 完成自己的资源清理。 |

当前代码没有撤掉 `Environment::VolumeUnavailable`。整条 tiny Provider 仍会先遇到 `incomplete-static/hole-query`；已有直接 BSP tiny 能力保留，不能据此宣布完整查询完成。Source/Owner、原生资源寿命、C04与运动路径均未被本组件测试替代。

## 5. 下一步

1. 在同一 Owner 的准备阶段接入自有孔径/生成凸体的值缓存，明确保存几何与原生编译几何的对应、内容与表面回填；持久化原始模型/矩阵和准备记录。准备放在 trace 外，失效、退休、poison 和帧预算继续共用；三角地形不能冒充闭合凸体完成。
2. 再接动态模型的准备缓存、每凸体属性、形状换代和失效；指针相等不是形状不变的证明，Legacy 提取不认证 Physics2。完成这些前不移除 native tiny 保护，不发布不完整结果。
3. 继续 actual custom/hitbox/其他阻挡类型、client 出口/PVS 完整性；复用本轮短/长 ray 输入检查实际消费者，再推进 C04、参与者选择与唯一跨面提交。

完整 Task5、Task4实际消费者、历史准备失败和正常穿越/R08均保持开放。当前无需进游戏；需要运行时验证时再给出已归档的候选与具体步骤。
