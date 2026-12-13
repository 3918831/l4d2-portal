# Task5：同一 Owner 的物理值准备、缓存和归属

日期：2026-12-12。接续[物理值 trace 与接触边界](task5-physical-trace-progress.zh-CN.md)。已将保存的静态/生成凸体接入同一 `PortalLocalEnvironment` 的准备缓存和查询，补齐 Source 校验、持久化、退休、故障隔离及结果归属。**这是静态凸体 tiny 前置服务的进展；地形三角形、借用的动态物理模型和完整 Task5 仍未完成。** R01—R12 不变。

离线构建 **pe-6B1D04D1**，SHA `4b99c094edb2652d8ee85da98e68b6018ea9a9aa79d1dc5c00ae0a65b0bff8a5`；包 `.superpowers/artifacts/task5-physical-owner/pe-6B1D04D1/`，见[验证清单](evidence/task5-brush-2026-12-12/verification-physical-owner.json)。Debug x86 为 0 警告、0 错误。安装版 **pe-6B1B8CFE** 未变；本轮没有游戏采集、部署、启动/注入、提交、推送或新 REA 会话。

## 1. 源码依据与几何权威

参考快照仍为 `c6e36f88f0ce10ee115451060d56d3efe0b46c82`。主动复用两树 `game/shared/portal/portal_util_shared.cpp` 的无 mask 物理查询、来源属性回填、Tube 排除 startsolid，以及 `portalsimulation.cpp::RayIsInPortalHole` 的物理孔径查询；`staticcollisionpolyhedroncache.cpp` 支持在准备期复制与缓存。Portal shared 路径是机制参考，不能宣称为 L4D2 TERROR 已编入的产品类。

值缓存使用 **同一个 Owner 在 native Build 前已经持久保存的、远端变换烘焙后的 Snapshot float32 顶点**。不重新借用原生模型，不增加第二个物理 Owner 或原生模型。普通点和正常 hull 保留原生路径；非零 tiny 走全体积值查询，原 ray、offset、标志和 mask 不变。多凸体输入顺序是值身份，不是原生 BVH 或面/材质顺序。

这是一项明确适配：保存的凸体是值几何权威，native compiler 的输出允许不同。实际比较发现旋转烘焙模型顶点最大最近坐标差 `3.8146973e-6`；不能用源码结构、模型指针或一次一致样本代替编译几何对应。

## 2. 准备与生命周期

- 首次合法 tiny 查询仅标记已有凸体槽位，优先所需模型，返回不可用；查询中不构造凸包、不导出原生几何，也不创建物理模型。
- `PrepareValueNext` 每次准备一个模型；先保存候选的版本、模型、凸体及顶点计数，再复核 Source/Owner，最后发布不可变值缓存。原 Snapshot 已在 native Build 前保存。候选 Ready 日志与最终发布日志分开，候选成功不等于发布成功。
- 保存失败或凸包失败记入该槽位，退休前不反复重试。取消、版本变化、重入和异线程调用不能发布缓存。退休与原生模型共用生命周期；未知原生所有权或原生故障仍阻断同一 Owner，已准备的值不能绕过 poison。
- `ProductionEnvironment` 复用原 Source/Binding 和查询深度保护。有限观察器的 Frame 每帧最多处理一个物理值或 BSP 准备工作；准备占用该帧并重置现有冷却。完成后超过50ms停止，**不能中断正在执行的准备或磁盘提交**。
- 三角形槽位仍不支持 tiny 值查询；原生动态模型仍保留已有拒绝条件。准备数量上限并不是 CPU 时间上限。

## 3. 属性、碰撞平面和证据传播

静态路径保留完整覆盖、mask、prop filter、孔径/远端选择和来源合并规则。Hole 只负责路由，不成为碰撞胜者。统一 Guide/Prop 属性按既有合同回填；brush 只在**获选的保存凸体**中解析面，避免相邻凸体的近似平面误抢材质。

Box/Edge 支撑轴明确标为生成面，继承该凸体**第一个保存面**的属性；无法对应保存面的值 Face 也标为适配。这延续已有 BSP 值策略，不声明它是原生编译面。静止 brush overlap 仍使用既有空冲击面合同，区别于 raw physical overlap。

新增旋转案例暴露了属性回填中的问题：旧保存面法线会替换实际 float32 顶点凸包的法线。已保存失败 test/exe/metadata 源文件，修正后材质只确定归属，结果保留值凸包的接触法线和支持面距离。没有扩大几何容差。原生 `ResolveTrace` 的既有路径保持原逻辑。

静态胜者的 `physicalValue`、生成面、model/piece/feature 身份和查询计数随动态合并传播；动态实体获选后不会错误继承静态身份。观察日志区分保存输入、准备候选、最终发布和结果；分析器拒绝缺失/迟到/换代输入、无候选发布、越界凸体以及准备与采样同帧。旧格式仍兼容，分析结果不自动授予 native correspondence 或 movement 验证。

## 4. 离线证据

| 检查 | 结果与边界 |
| --- | --- |
| Owner/集成测试 | 14组，普通与 `/O2 /fp:strict` 均通过；含取消、持久化失败、退休、线程、poison、Source 撤销、静态 prop 归属、生成轴和旋转法线 |
| 动态合并 | 30组，含静态值胜出、动态替换和失败计数保留 |
| 回归 | Local17、Metadata24、Static20、ProductionEnvironment17、ParticipantQuery9、Provider67、EnvironmentBrush4、Policy12通过 |
| 日志分析 | 15组通过，覆盖准备顺序、失败、帧占用和旧格式 |
| 独立构建依赖回归 | 地形15、ProductionSnapshot7、BSP Snapshot33、Cache11、Cached BSP10、DynamicVolume12通过 |
| 构建 | Debug x86 0警告/0错误；LocalEnvironment 和 BrushMetadata 显式 strict FP，相关独立构建命令补齐依赖 |

冻结 VPhysics 的新 helper 使用真实 Owner 建模与释放：**473 个 tiny 缓存查询**，其中357个由独立4D几何/初始重叠 oracle 对照，0失败；其余116个旋转烘焙查询只与导出几何的同算法值结果比较，不能算独立几何证明。**946 对普通点/正常 hull 的 Owner 查询与直接原生调用逐字段/字节一致**，这证明路由保持，不能当作独立几何 oracle。所有原 ray 不变，模型4/4、多面体6/6释放。

5个原生分类差异单独保存：3个轴向擦边由值体积命中而原生 miss；2个旋转穿透长 ray 原生 miss。后两例复现了前一阶段同类现象，不在本轮归咎于缓存。日志含一次未定位到具体 case 的原生求解未收敛提示，尚无因果证明。

保存顶点与原生导出顶点的值分类无差异，但不是逐字段相同：旋转烘焙例的最大 fraction差 `2.9802322e-8`、法线差 `1.4901161e-7`、距离/终点差 `1.5258789e-5`。原始输入、导出、准备、query JSONL 及分析数据均封存，不把这些小差异记成逐位相等。

本机4个小模型的单次准备（包含记录提交）最大2610µs。这仅是离线观测，不是复杂地图耗时上限，也不是游戏卡顿已经解决的证据。辅助程序首次编译的路径/引号错误另行保留；与产品几何失败区分。

## 5. 下一步与未完成项

1. 补齐非空地形三角形 tiny 查询，使完整静态前置服务不再被该缺口阻断；保持既有地形 flags、单面/重叠和表面合同。
2. 为借用的动态物理模型建立同 Source/Owner 的稳定复制、逐凸体 contents/material、准备缓存、失效及原始输入保存。静态自有 Snapshot 的寿命不能外推到动态缓存；实际 Physics2 仍须单独认证。
3. 继续实际 custom/hitbox/其他阻挡类型、客户端出口/PVS 完整性、缩短 ray 与实际消费者，再推进 C04、参与者选择和唯一穿越提交。

Task4 实际消费者、历史模型准备失败、完整 Task5、普通穿越与 R08 仍开放。当前无新增游戏验证要求。旧证据、包与所有失败保持原样；禁止重跑已封存的固定 finalizer。


后续检查点：[非空地形 tiny 查询](task5-physical-terrain-progress.zh-CN.md)已补齐本报告第5节第1项。以上文字与计数保留为 pe-6B1D04D1 历史记录；当前接续动态物理模型的属性、缓存、寿命和输入持久化，完整Task5仍开放。
