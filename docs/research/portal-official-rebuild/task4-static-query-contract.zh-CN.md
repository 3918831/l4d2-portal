# Task 4：完整静态查询接线合同（2026-12-08）

承接[最新实采](task4-metadata-pose-analysis.zh-CN.md)与[实现合同](source-guided-contracts.zh-CN.md)，本轮不重做已取得的属性/骨骼观察。目标仍为完整静态查询与校准发布，以下实现步骤不预先代表 Task 4 通过。

## 源码与适配决定

固定新树 `c6e36f88f0ce10ee115451060d56d3efe0b46c82`。Portal 的 `client_portal_base.vpc:157` / `server_portal_base.vpc:305` 选择 `portal_util_shared.cpp`；不是 L4D2 自动存在的查询入口。其 `UTIL_Portal_TraceRay:570–788` 与旧树同函数交叉核对：世界、tube、挖洞墙、hole 内的远端世界，然后逐 prop 过滤/查询/附加属性。新树加入本地 displacement；旧树此处没有同等分支。新树该函数未覆盖远端 displacement，不能把这个缺口继承成我们的豁免。

旧 `PortalGroupGeometry` 是保留的实验路径，固定矩形尺寸；`PortalGroupPolicy` 将 brush group 属性统一为承载墙，和两份 Portal 源码的简化一致。新路径需要独立保存被查对象及表面来源，不能将 24 点塞入仍按矩形切割的模型，也不能把真实 prop/displacement 属性丢回墙面属性。

新查询层使用宿主 `engine/enginetrace.cpp:1383` 的重叠合并原则，保留 startsolid/fractionleftsolid；仅合成 tube 避免 startsolid 把玩家困住。真实静态障碍的占位不能仅因 fraction=1 而忽略。miss 端点遵循宿主 `enginetrace.cpp:1104–1123`、`cmodel.cpp:1061` 的 `start + offset`；旧 Portal fallback 的减号与不对称 hull 的宿主约定不一致，旧回放路径保留不动。

L4D2 活跃 `gamemovement.cpp:894` 的 Position 用第二次 PlayerSolidMask 与 entity 决定返回 handle，**没有 startsolid 前置条件**；这与两份 Portal movement 的额外条件不同，既有冻结 REA 已确认。Ground 的四象限、第一次/第二次传入阈值、第三次 double 0.7、第四次公共尾部及低 byte restore，继续按[消费者证据](c02-consumer-readonly-candidate.zh-CN.md)实现，不能用简化脚底射线替换。

2026-12-12宿主适配修正：`EntitiesOnly` 按IEngineTrace实际定义同时排除world和静态prop，仅保留Hole路由查询。两份Portal工具的独立prop循环与宿主有此差异；原先测试接受的prop调用已保存为历史，新增断言先RED再GREEN。见[实际过滤接入](task5-dynamic-provider-progress.zh-CN.md)。

## 代码与接口

1. `PortalStaticQuery.h/.cpp`：不可变 scene 描述（map/pair、两侧校准 frame/profile、类型覆盖与收集区域、逐对象模型标识/contents/表面）+ 当前域 world 绑定 + 原始完整 Ray/mask/filter 模式 → 有来源的静态结果。backend 只提供当前版本检查、指定模型完整 hull trace 和 prop filter；不接收保存的游戏指针。远端模型在入口空间被查询，原 Ray 的 extents/offset 不缩小或改成中心线。缺类型、越收集区、旧版本、过滤/模型调用失败或获选表面未知均 unavailable。complete-static 仍不含 Task 5 动态实体和 movement 接管。
2. 复用原生 owner 的失败封存/poison/release 合同，把逐对象模型纳入同一次准备/退役；不得通过创建新 adapter 绕过原生故障。
3. `PortalQueryConsumers` 以查询回调执行可重放的 Ground/Position 值合同，支持提前退出、第二 mask、合法 handle 0、restore；缺依赖不能伪造成 clear 或 INVALID_HANDLE。游戏 ABI 包装与真实 handle 的取得继续由已证边界接线。
4. 按实际凸轮廓产生墙外/洞内/薄 tube 几何，保留源面和生成面标签；完整 displacement 用实际三角形，不猜厚度。统一 producer 输出校准 frame/profile，renderer/floor 后续读取同一版本。

## 本轮验证目标

先 RED 再 GREEN：本地 prop/远端 prop/远端 displacement 最终获选、非获选对象不得覆盖元数据、mask 和 trace-type/prop filter、重叠与 allsolid、tube 不困住、旧 map/pair 与中途失效、缺类型/收集范围/表面/后端调用、非对称 hull 的端点、远端旋转仍使用全 hull。然后用已测 native adapter 和保全 prop 运行组合回放，分别记录真实 native geometry、合成属性/绑定与消费者值算法。实际游戏消费者和原游戏 oracle 不由离线组合测试自动认证。

## 2026-12-09：实采驱动的宿主结果合同

新增静止Brush空表面/left1与唯一源平面字段适配，保留原生fraction/endpoints及完整hull。此处CompleteStatic表示完成当前受限场景查询，不自动认证有限polysoup与全BSP深层Stab等价。当前真实36/48、修正后离线48/48；44可比original trace一致、4门洞差异。有限terrain-oracle另计，不扩大coverage或发布movement。[实采分析](task4-production-runtime-analysis.zh-CN.md)。

## 2026-12-09：实采地形适配与消费边界

两轮基础查询在游戏各48/48完成。地形原始对照支持 packed flags 解码、唯一源支持平面 distance、静止已知非零hull空表面/disp0/left0；原生fraction/end/normal与point skin保留，未知/歧义仍拒绝。两种面下点均被原游戏和新路径判clear，原Stab miss的scratch plane/material不能误算为漏碰撞；深hull命中下层brush，不能当作terrain深体积阳性。

实采输入最终18/18语义对照，精确可比字段仅6/18；显式point/hull数值容差与clear-miss字段规则见[分析](task4-terrain-calibration-analysis.zh-CN.md)及replay harness。3 Ground值、12 Position值（6重叠/6clear）执行已接线值consumer；world token合成，不能称作游戏native消费。共享near-plane proxy使用同一24点publication，视觉扩张1.1不扩大物理孔径。最新游戏确认由[具体候选](task4-shared-render-candidate.zh-CN.md)承担，Task4和C04保持开放。
