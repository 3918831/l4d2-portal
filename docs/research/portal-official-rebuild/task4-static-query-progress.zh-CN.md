# Task 4：静态查询、轮廓与消费者接线进度（2026-12-08）

承接[实采模型/属性分析](task4-metadata-pose-analysis.zh-CN.md)，按[本轮实现合同](task4-static-query-contract.zh-CN.md)继续。没有再次采集游戏、部署 DLL、启动/注入、提交或推送。**本轮实现了可执行的静态查询组合链，Task 4 整体仍未完成。**

## 源码依据与适配

仍使用新树 `c6e36f88f0ce10ee115451060d56d3efe0b46c82`。新树 `game/shared/portal/portal_util_shared.cpp:570–788`、旧树同函数用于查询组织；两个 `portalsimulation.cpp` / `PortalSimulation.cpp` 的 `CreatePolyhedrons` 用于墙/洞/tube 分工。新树尺寸来自 placement，旧树较多固定常量；本轮改为显式凸轮廓及独立深度参数，不把实测 24 点替换成矩形。两树的 tube depth=1、offset=0.01、thickness=0.1 作为测试参数来源，不视为已经通过游戏尺寸校准。

L4D 宿主 `engine/enginetrace.cpp:1383` 提供重叠合并合同；`enginetrace.cpp:1104–1123`、`cmodel.cpp:1061` 提供非对称 hull 的 `start + offset` miss 端点。`game/shared/gamemovement.cpp:894,4295` 与既有[冻结消费者证据](c02-consumer-readonly-candidate.zh-CN.md)共同确定 Position/Ground。未新增游戏 ABI、地址或 vtable 猜测，也没有重开 REA。

## 实现边界

| 模块 | 本轮行为 | 尚不代表 |
| --- | --- | --- |
| `PortalStaticQuery` | 逐来源选择 brush/prop/displacement backend 结果；各自 contents/表面；类型/mask/prop filter；startsolid/allsolid 合并；两侧完整扫掠 AABB 覆盖与版本检查 | 已取得所有几何类型的生产 backend、原生 trace 指针或实际 movement 接管 |
| `PortalStaticQueryOwner` | scene 与模型快照一致性检查、准备前共同保存、远端模型变换而保持原 hull；回调中退役后禁止返回旧结果 | 挂载资源或校准证书；C04 玩家代理 |
| `PortalLocalEnvironment` | 同一 owner 扩展至逐对象模型；动态保留/释放清单、线程/代次/poison 规则延续 | 绕过历史失败或另开 adapter 重试 |
| `PortalQueryConsumers` | Ground 四象限与早退、第三次 double 0.7、restore 低 byte；Position 两次 mask、entity 判据、句柄 0；回调失效则不返回有效结果 | 游戏 ABI 包装已调用、counter/ground handle 写入或原函数对照通过 |
| `PortalProfileGeometry` | 24 边洞体、薄边框、墙外凸分片及前方世界几何；保留 brush/source/cut/边号；不缩成矩形 | 完整静态库存收集、实际 floor/renderer 同步发布 |

`CompleteStatic` 只表示**调用者提供的完整静态快照合同**满足。纯值测试的 displacement backend 返回由测试构造；原生 owner 当前仍只创建 convex 模型。**非空 displacement 三角形尚未接到该 owner，不能用棱柱厚度猜补，也不能把空库存或模拟返回当作已完成。**

均匀表面可直接归属；多表面需要可核实的 source-face resolver，获选表面不明/边角歧义时 unavailable。真实 brush 的逐面属性生产和 resolver 尚待接线。结果中的 surface 名称是拥有的字符串，`trace.surface=0`；绑定使用当前域/map 参数，尚未物化用于游戏消费者的真实指针。

## 24 点构造失败的定位与修正

初次测试停在 `hole-planes-to-topology`，尚未进入 native。旧 `PortalGroupGeometry::Make` 在检查交点是否属于凸体**之前**，先用坐标预算拒绝交点。实测轮廓中不相邻、近乎平行的边经 float 量化后，会在数百万到数亿单位外相交；这些交点均违反其他 11 个边平面，与真正的有限洞体无关。

修正为先丢弃凸体外的交点，再检查保留顶点的坐标预算。没有放宽内部顶点、有限性、闭合性或非零 contents 的要求；额外超大旋转盒测试仍被拒绝。此问题有确定的纯值输入和分阶段日志，**不能归因为或宣称修复历史原生准备失败**。旧矩形分组算法、旧属性策略和捕获文件未改写。

24 点墙洞、24 个边框凸体以及任意 roll 的构造通过；441 个截面点检查墙剩余部分等于原墙扣除实测凸轮廓，矩形内但轮廓外的角点仍阻挡。

## 验证结果

| 验证 | 结果 |
| --- | --- |
| 静态查询值合同 | 17 组通过（初始空实现 RED 已保存） |
| 模型 owner 与查询接线 | 15 组通过，包括新增模型、部分失败、深复制、线程和回调退役 |
| Ground/Position 值合同 | 10 组通过（RED→GREEN） |
| 轮廓几何 | 4 组、441 个墙截面比较通过（RED→GREEN，保留中间诊断） |
| 既有分组、准备失败、24 点映射 | 回归通过，映射仍为 12 组 |
| 旧精确输入原生回放 | 1,056 查询、可比 DWORD 无差异、24/24 模型释放，未校准发布仍被拒绝 |
| 完整构建 | Debug x86 Rebuild exit 0，5 个既有 convar C4355；最终 DLL/launcher 均有隔离输出 |

独立 x86 组合回放使用同一实采 SHA `7aca1273ac323099d9974382ac3c1ac56dd235e9eaad4f1d27b6a73572e0cd9d` 的 12 个 prop 凸体和同 capture 的 contents=1/surfaceProps=17。增加合成承载墙、实测轮廓洞体及合成旋转门户，所有生成几何和 scene 在 native Build 前写盘、flush/commit。只加载已核验 `vphysics/tier0/vstdlib`，不加载 engine/client/server。

- **577** 次查询协调层调用，合计 **1,961** 次原生模型查询。
- 121 个 Ground 值消费者用例中 **18** 个朝上表面命中；12 个 Position 用例全部重叠并正确返回合成句柄 0。
- 121 个合成旋转出口查询中 **9** 个获选 prop 命中、112 个未命中；命中保留 surface 17、contents 1、hitbox 16 与 world 绑定。
- 实测轮廓的中心通道/边角阻挡通过；两个代次由**同一个 owner**准备/退役，共 **6/6** 模型释放。

这里的库存完整性、承载墙属性、门户姿态和 world token 是**显式测试夹具**；prop 的几何与属性来自实采。新 Ground/Position **值实现**已执行，游戏原生 Ground/Position 函数没有执行，也没有原游戏 trace oracle。不能据此关闭实际消费者阳性、运行孔径、旧准备失败或 C04。

回放小结果见[组合结果](evidence/task4-static-query-2026-12-08/native-results.jsonl)；命令、二进制、原始输入及日志身份见[核验记录](evidence/task4-static-query-2026-12-08/verification.json)。完整日志和构建位于 `.superpowers/verification/task4-static-query-2026-12-08/`。最初一次原生回放因命令参数使用正斜杠触发模块路径字符串检查，在创建模型前停止；路径改成实际 Windows 路径后通过，没有 native poison 或重试故障构造。

## 后续执行入口

2026-12-08 后续已实现 brush reader/逐面绑定/owner 归属；以[最新生产进度](task4-static-production-progress.zh-CN.md)为当前入口。下列第一项的 live scene 组装与非空 displacement 仍待完成，不能将 reader 的离线测试误算为真实地图属性采集。

1. 在现有查询/owner/轮廓代码上补生产快照：真实 brush 逐面表面与生成面来源、完整非空 displacement backend、实际静态收集范围。不要再从五组矩形或泛化 source/REA 扫描开始。
2. 将已经验证的 `PortalModelAperture → PortalGeometryCalibration` 接到挂载身份及当前 map/pair，供 renderer/floor 读取同一个发布版本。当前 profile 测试不构成挂载身份证明。
3. 以上依赖明确后，再做带当前域 world/handle/surface 物化的有界只读游戏候选，比较实际 Ground/Position 与新查询。此时才给用户开始/操作/停止命令；本轮没有新的游戏操作要求。

R01–R12、普通预测修正、signed-fall/眼位连续性及两条旧分支保持原约定。Task 4 及后续任务仍未勾选，旧广泛采集队列继续暂停。
