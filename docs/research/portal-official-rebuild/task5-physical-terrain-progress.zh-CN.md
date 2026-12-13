# Task5：同一 Owner 的非空地形 tiny 查询

日期：2026-12-12。接续[物理值缓存与归属](task5-physical-owner-progress.zh-CN.md)。已补齐保存的非空地形三角形的完整体积值查询，并接入现有 Source/Owner、准备持久化、退休和结果归属。**静态自有模型的这项缺口已补齐；借用的动态物理模型、完整 Task5 和运行时验收仍开放。** R01—R12 不变。

离线构建 **pe-6B1D0EAA**，SHA `ca546702886bf719cd44615d1c637e4153f2c5f3dc5b4100143717319f99a6fe`，包 `.superpowers/artifacts/task5-physical-terrain/pe-6B1D0EAA/`，见[验证清单](evidence/task5-brush-2026-12-12/verification-physical-terrain.json)。Debug x86 为0警告、0错误。安装版 **pe-6B1B8CFE** 未变；无新游戏采集、部署、启动/注入、提交、推送或 REA 会话。

## 1. 源码、调用分支和适配选择

参考快照仍为 `c6e36f88f0ce10ee115451060d56d3efe0b46c82`。

- 活跃宿主路径：`engine/engine.vpc:11` 引入 `engine_inc.vpc`，其中245/254行列入 `cmodel_disp.cpp` 和 `public/dispcoll_common.cpp`。`CDispCollTree::SweepAABBTriIntersect`（1334行）先检查运动朝向，再组合盒轴、九个边叉乘轴和三角形面；这是宿主 displacement 查询，不是任意 VPhysics polysoup 的背面规则。
- `engine/enginetrace.cpp:643–750` 将 displacement 顶点交给 polysoup，再转换为碰撞模型。源码的顶点入盒选取与本项目已验证的三角形 SAT 收集合同有差别；本轮不替换收集器、不新增 ABI。
- L4D2 树 `game/shared/portal/portal_util_shared.cpp:616–617` 的 `UTIL_Portal_TraceRay` 查询 displacement 后拒绝 startsolid；同文件945–947行的 `UTIL_Portal_TraceEntity` 接受 startsolid。必须区分调用者。较早 Portal SDK 树没有同名的独立 `Displacements.pCollideable` 路径。这些 Portal 文件是机制参考，不能当作 TERROR 已编入的产品路径。
- 冻结 VPhysics 的正反绕序平面模型，在本次上穿/下穿样本中均发生命中。新值服务采用已保存三角形的双面闭集；不把宿主单面条件直接套到物理 polysoup。保留既有 Task4 静态重叠适配，而不是静默改成通用 Portal ray 分支的 startsolid 丢弃规则。

值几何权威是**同一 Owner 在 native Build 前已保存的、变换烘焙后的三角形坐标，转换一次为 float32**。不增加厚度，不从 native compiler 反推原三角形/面顺序，也不声明原生编译结果与保存输入逐位相同。

## 2. 完整体积、数值边界与查询代价

`PortalConvexSweep::PrepareTriangle` 保留零厚度三角形及全部三个真实边。三角形即使查询精确点，也必须使用完整分离轴；凸体点查询的 `PointFaces` 优化不能用于无限平面之外的三角形边界。所有非零 extents 保留，原 ray、offset、mask、isRay/swept 均不改写。

新增两类实际 RED 并已修正：

1. 盒角恰好接触斜边时，浮点投影相消曾制造微小正间隙。当前在舍入误差边界内切换到扩展算术投影；阈值只选择计算方法，不扩大几何容差。独立 Fraction oracle 确认保存案例的闭区间为 `17/40..23/40`。
2. 零厚度三角形的相同进出时刻曾舍入到相邻 double，造成10例点接触漏碰撞。当前比较投影比值的扩展算术交叉积；10例均另有无容差 Fraction 证明。不以 epsilon 扩大时间区间。

扩展运算用于已生成轴的投影及比值比较；独立几何对照仍单独保留，不把“精确算术”扩大为任意原生编译几何或任意数值域的证明。原有凸体分支和 `.03125` 物理回退量保持。

`PortalPhysicalTraceValue` 为1–65,535个保存三角形建立不可变 BVH，叶子最多8个。宽阶段将节点包围盒保守变换到公共空间，每步向外舍入；窄阶段保持完整体积和原容差。候选恢复到输入顺序后合并，保持相同时刻及初始重叠的顺序规则。输入三角形索引不是原生 BVH/材质索引。

1,024个稀疏三角形的9个独立阳性检查，每次窄阶段少于32个三角形、节点检查少于64个；远处 clear 只检查根节点。另有81个旋转/边界案例与同一窄阶段核比较，证明该组裁剪没有丢候选，**不是81个独立几何 oracle**。最坏情况下仍会遍历全部三角形；数量上限、一帧一个模型及完成后50ms停止均不构成硬时间上限。

## 3. Owner、表面与证据记录

首次 tiny 查询只将已有凸体/三角形槽位排队。现有帧准备工作每次处理一个模型，在命令作用域外计算，保存候选三角形/顶点数量和版本后再发布。失效、取消、退休、重入、异线程及原生 poison 沿用同一 Owner 合同；准备失败在退休前不重试，不增加第二套原生模型。正常点/正常 hull 仍走原生路由。

地形保持原批次 contents、表面和解码后的 displacement flags。原 ray.isRay 继续决定来源的 ray/hull flags；几何求交保留完整非零体积，不能借改标志绕过来源过滤。值碰撞平面使用实际获选支撑轴及距离；生成盒轴/边轴有明确标记，公共空间 planeMeta 不冒充原生 metadata 对应。静止 tiny 地形重叠沿用空冲击面、left0、disp0 的既有值适配；Tube 的初始重叠排除不变。

日志新增 `saved-triangles`、三角形数量和 `physicalTriangles`。分析器检查输入先于准备、候选先于发布、版本/帧顺序、几何种类及获选索引；旧凸体日志仍兼容。静态获选身份继续随动态合并传播，动态获选时清除静态身份。新增17组分析器测试通过，不因此授予实际运动权限。

## 4. 离线结果与原生差异

| 检查 | 结果与边界 |
| --- | --- |
| 三角形几何核 | 7组、1,608个独立重心坐标可行性对照通过；含微小体积、两面、平行/静止、变换及 DAZ/FTZ；优化构建通过 |
| 三角形值 trace | 5组，含并集顺序、原 offset、重叠、事务失败、BVH；优化构建通过 |
| 地形 Owner | 3组，材质/flags/mask、静止重叠、输入身份、排队准备与退休；优化构建通过 |
| 反向控制 | 仅删除三角形边轴的 mutant 在真实行为断言失败，未把编译错误算作成功控制 |
| 现有回归 | PhysicalTrace17、ConvexSweep19/744、PhysicalOwner14、Local17、Displacement15、Static20、Dynamic30、Production17、Provider67、Policy12通过 |
| 构建/浮点 | Debug x86 0警告/0错误；Displacement 属性回填显式 strict FP，相关值核继续 strict FP |

冻结模块观察包含初次1,512条和扩展5,040条；前者是后者的子集，不能相加为独立覆盖。扩展输入全量重放到新值实现：**5,040条命中/初始重叠独立判定0失败，1,688次命中、1,220次初始重叠**。普通重心坐标 oracle 可行性阈值为 `1e-10`；上述11个 RED 再以 Fraction 独立认证。

| extents 类别 | 输入数 | 值命中/重叠 | 原生命中/重叠 | 分类或重叠标志差异 |
| --- | ---: | ---: | ---: | ---: |
| 精确点 | 1,680 | 246 / 90 | 186 / 72 | 86 |
| 微小非零盒体 | 1,680 | 498 / 330 | 186 / 72 | 368 |
| 正常盒体 | 1,680 | 944 / 800 | 944 / 800 | 0 |

454条差异中372条为值命中/原生 clear，82条为双方命中但重叠标志不同，没有原生单独命中。它们不是454条等价通过。点与 tiny 原生计数相同支持保留已有点分流风险判断；边界接触与重叠合同也有差别，不能把全部差异归为一个原因。334条双方非重叠命中的最大 fraction差约 `2.40505e-5`，法线分量差 `0.242536`、距离差 `4.70203`、终点差约 `0.000961304`；**接触特征/字段不逐项等价，不能作为原生消费者已验收的证据。** 两次观察各有一条未定位到 case 的 solver 提示，不作因果结论。

另一个真实 Owner helper 使用4个原生三角网格模型，包含保存前变换烘焙和三种查询姿态：**312条 tiny 的独立命中判定0失败，18条原生分类/重叠差异单列；624对普通点/正常 hull 的 Owner 路由与直接原生调用逐字节一致**。624对是路由检查，不是独立几何证明。原 ray 全部保持，模型4/4释放，无 solver 提示。四个小模型准备含记录提交为1062/1010/641/541µs，不认证复杂地图耗时或游戏流畅性。

原始输入、native helper、首次失败源码/exe、修正后重放、Fraction oracle、mutant 和构建日志全部保留。首个 Owner 测试缺头文件的编译错误，以及优化脚本首次调用的路径错误，与产品几何 RED 分开保存。没有重复旧游戏采集或旧封存 finalizer。

## 5. 下一项及完成边界

1. 静态自有 Snapshot 的凸体及非空地形 tiny 值服务已接通；准备未发布前仍明确不可用。完整动态 Provider 的 tiny 查询不能据此判为完成。
2. 下一项是借用的动态物理模型：同 Source/Owner 下复制和准备、逐凸体 contents/material、稳定身份/寿命、失效及原始输入持久化。不能把自有 Snapshot 的寿命外推给动态对象，也不能把 Legacy 控制样本外推到实际 Physics2。
3. 继续 actual custom/hitbox/其他阻挡类型、客户端出口/PVS 完整性、缩短 ray 和实际消费者，再推进 C04、参与者选择和唯一穿越提交。接触特征与原生消费者的对应仍须明确验收。

Task4 实际消费者、历史准备失败、完整 Task5、正式穿越与 R08 保持开放。当前无需用户进游戏；候选具备定向验证条件后再提供身份和操作步骤。


后续检查点：[动态物理 contents 前置服务](task5-physical-contents-progress.zh-CN.md)补齐逐凸体值过滤并明确动态资源寿命/真实gameData缺口；本页地形证据保持为 pe-6B1D0EAA 历史记录。完整动态tiny与Task5仍开放。
