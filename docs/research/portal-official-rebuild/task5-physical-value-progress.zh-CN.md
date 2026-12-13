# Task5：物理凸体值几何与微小体积入口

日期：2026-12-12。接续 [root 物理与极小体积限制](task5-root-physical-progress.zh-CN.md)。**本轮完成了复制顶点凸体的准备算法、独立几何对照，以及静态/生成模型的微小体积保护；尚未完成可发布的物理 trace 或运行时值查询接入。** R01—R12、同一 Source/Owner、完整体积和普通运动约束不变。

离线构建 **pe-6B1CEA01**，SHA `1fd6752493d086dfd0100117fc0be47a445cf12e279bbe07517728ca40fcbd9d`；包位于 `.superpowers/artifacts/task5-physical-value/pe-6B1CEA01/`，见[校验清单](evidence/task5-brush-2026-12-12/verification-physical-value.json)。安装版 **pe-6B1B8CFE** 未变。没有新增游戏采集、部署、启动/注入、提交或推送。

## 源码和原生边界

L4D2 参考提交仍为 `c6e36f88f0ce10ee115451060d56d3efe0b46c82`。继续采用已核实的 engine/TERROR 调用链；Portal shared 文件是机制参考，不宣称其类已编入 L4D2。

| 依据 | 本轮用途及界限 |
| --- | --- |
| 两树 `game/shared/portal/staticcollisionpolyhedroncache.cpp:292–380` | 从碰撞模型枚举凸体、复制多面体并缓存值几何。源版临时 polyhedron 与本项目已证的独立分配/析构合同分开，不将静态缓存寿命套到动态对象。 |
| L4D2 `meshutils/convexhull.cpp:283–399,530–579`、`meshutils.vpc:25` | 初始四面体、可见面、边界环的凸包构建思路。VPC 选择的是 meshutils 库；没有把它认定为缺失的零售 VPhysics 后端。新实现不用源版浮点共面阈值丢弃薄体积。 |
| `engine/enginetrace.cpp:904–1050`、`public/cmodel.h:95–102` | 模型类型分流和 isRay 阈值。非零 extents 可以被标为 ray，与精确零体积不同。 |
| [既有凸体提取证据](task4-static-calibration-progress.zh-CN.md) | 复用 `PortalStaticNative::Extractor` 已证 slot30/55 与独立 polyhedron 析构；本轮没有新增 ABI 或 REA 会话。 |
| [上一检查点冻结后端证据](task5-root-physical-progress.zh-CN.md) | Legacy/Physics2 点分流丢体积、强制微小 hull 字段不稳定的结论保持。不能用新值几何测试代替这些原生行为事实。 |

本轮 helper 只加载冻结 VPhysics/tier0/vstdlib，确认未加载 engine/client/server。它创建一个包含三个凸体的模型，分别导出顶点，再运行值算法。**2,340 次是对已提取几何的独立值对照，不是 2,340 次原生 trace。** 最终执行释放模型 1/1、多面体 3/3；前四个失败/诊断执行也完成清理。没有实际动态实体、cache/header 或 Physics2 几何寿命新证据。

## 从失败到实现

三个导出凸体均有 8 顶点、18 边、12 三角面，但导出法线和由单个顶点计算的距离只是浮点近似。现有 `G::Make` 再将距离量化为 float 后，首次 2,340 例出现 **22 个分类差异、5 个区间差异**。只在诊断副本中移除量化，两个轴对齐体的 1,560 例通过，旋转体却无法完成准备。因此没有全局修改旧 `G::Make` 或已验证的 BSP 平面准备。

新增 `PortalPointHull` 从复制的 float32 顶点构建凸包：

- 最多 256 个输入，坐标绝对值小于 1e6；仅去除精确重复点，失败不改动已有输出。
- 快速行列式误差界加精确展开式符号判断，检查所有点位于每个最终面内、边成对连接及 Euler 关系；不使用共面 epsilon 丢弃薄体积。
- 顶点按 IEEE 位模式转换到 double，避免 DAZ 把 float 非正规数读成零。保留修正前 RED；非最近舍入模式明确拒绝，不修改线程浮点控制状态。
- 两个新增 cpp 在工程中显式使用 `/fp:strict`，避免 Release 全局 fast 设置破坏展开式运算；优化版独立测试也通过。完整工程本轮只认证 Debug x86。

`PortalConvexSweep::PreparePoints` 将上述值凸包准备成 Shape。原 `PortalConvexSweep.cpp`、`PortalGroupGeometry.cpp` 与上一检查点逐字节一致。新算法没有 native 指针、所有权、调用点或缓存接线；重建的面没有原生面号/材质身份。精确零体积查询显式使用已有 PointFaces；所有非零 extents 保持 Complete 轴族。这里仍输出几何区间，不是最终物理 trace；核中的 `.03125` BSP padding 不能未经核实当作 VPhysics 合同。

新顶点路径首次对照还出现三处差异：两个精确点的额外轴数值问题使用既有 PointFaces 后消失；第三处是独立 4D oracle 的旧 `2e-8` 可行性容差误判。对 case767 的 20 个半空间进行精确 Fraction 消元，3,304 组非奇异顶点候选中没有可行顶点；旧 oracle 接受的两个候选分别违反约束 `1.735955539e-8`、`1.884276418e-8`。此后仅新实验使用更严格的 `1e-10` 可行性阈值；原 oracle 默认值、`1e-7` 区间比较阈值和产品几何容差不变。失败数据和精确计算均保留。

## 静态/生成模型审计

`PortalStaticQueryOwner::Backend::Trace` → `Environment::QueryModelAt` → `PortalGroupNative::Adapter::Query` 也使用相同 VPhysics 点分流。旧状态下，微小非零盒体会到达 native 并可能被当作点；新增测试先保留了这一 RED。

现在 `PortalPhysicalVolume::NeedsValues` 供动态入口和自有静态/生成模型共用。`QueryModelAt` 在调用原生前返回 `VolumeUnavailable`，保留原 ray、输出、Ready 状态和所有权；不伪造 clear/hit，不将正常不支持状态变成 native fault。精确点和普通 hull 仍可查询；手工改 isRay、DAZ 下非正规 extents 均不能绕过。

整条 Provider 对微小查询现返回 `incomplete-static`，其中静态原因是 `hole-query`，没有执行 native 模型查询或动态 clip。这也意味着：**已有远端 BSP tiny 值算法仍保留并通过直接回归，但完整 Provider 的 tiny 请求须先补齐静态孔径/环境查询，不能单凭动态部分通过就声称整体完成。** 无效 isRay/hull 标志组合仍先被上层拒绝。原始 Adapter 和有限 GroupProbe 保持为原生诊断入口，不能把它们的结果直接认作完整产品查询。

## 验证

| 检查 | 结果 |
| --- | --- |
| 凸包拓扑 | 12 组，6 个形状的 84 个排列由 17,634 个 Fraction 定向符号独立认证；另有 256 顶点/508 面/762 边上限样本、重复/内部点、失败事务、DAZ 和舍入模式。去掉精确符号的单变量 mutant 失败。 |
| 点集 sweep | 5 组，包括近面非零体积、精确点、准备失败保留、旋转点回归及 oracle case767。两套测试的 `/O2 /fp:strict` 检查通过。 |
| 导出几何独立对照 | 3 个凸体 × 12 组姿态 × 5 种 extents × 13 条路径，共 2,340 例；2,016 hit/324 miss，0 分类/区间/单位法线差异。88 例明确区分非零体积与中心点。独立 oracle 使用穷举有理数支持面，不读取产品构建的凸包。 |
| 数值误差 | 最终最大 enter 差 `3.885780586e-16`、leave 差 `2.538712796e-9`，单位法线误差 `6.661338148e-16`，独立支持距离差 `2.842170943e-14`；只认证所测形状和尺度，不声称整个 sweep 是精确算术。 |
| 保护与集成 | 共用体积判定 8 组，LocalEnvironment 17、ProductionEnvironment 17、动态体积 12、Provider 67；无效/不可用不写原输入、不触发错误清理，普通查询可继续。 |
| 既有几何 | 几何核 19 组/744 个 4D 对照，BSP 查询 31、BSP cached adapter 10 组通过。此前原生对照完整保留，没有重复运行来凑本轮计数。 |
| 构建 | Debug x86 0 警告/0 错误；standalone `/W4` 的既有 C4324 对齐提示保留。 |

测试夹具问题单独封存：C++17 临时 oracle 向量的 range-for 寿命、在活动 ticket 中重新 Bind Gate、优化构建输出路径未加引号，以及 Provider 原先预期到达动态保护、现在实际先遇到静态保护。没有通过削弱产品校验解决这些问题。最初空实现 RED 的源码仅按工具记录重建并标明来源，原 RED exe/log 仍保留。

## 接续工作

1. 完成物理值结果语义：逐凸体 contents、实际材质、native margin/radius、多个凸体合并、startsolid/allsolid/fractionleftsolid 和最终 plane/归属。当前精确支持面不是原生编译面的对应证明；Legacy 几何提取不证明 Physics2 可用。
2. 优先补齐同一 Owner 的静态孔径/生成模型 tiny 值查询，再接动态借用模型的准备缓存与失效。输入点、每凸体属性和准备结果须持久化；指针相等不是动态形状不变证据。准备不进入逐次 movement trace；256 顶点/字节限制不是耗时上限。
3. 继续 actual custom/hitbox/其他阻挡类型、client 出口/PVS 完整性、缩短 ray 与实际消费者，再推进 C04、参与者选择和唯一跨面提交。候选前补齐动态模型/矩阵输入与准备分析，出现明确运行态问题后才请求新采集。

完整 Task5、Task4 实际消费者、C04、历史准备失败和正常穿越/R08 仍开放。本轮无需进游戏，不重启旧采集。


2026-12-12后续：[物理值结果与接触边界](task5-physical-trace-progress.zh-CN.md)补齐纯值trace并修正归一化/特征边/DAZ输入；本文“ConvexSweep.cpp未变”等表述属于本检查点历史。Owner接入、属性、动态缓存和完整Task5仍开放，继续入口以上述后续报告为准。
