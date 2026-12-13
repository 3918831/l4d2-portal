# Task 4：生产实采、静止占位与碰撞平面对照（2026-12-09）

用户完成 **pe-6B195EAB** 后，先归档原始文件并核对复制前后 SHA，再分析。此次完整执行了静态生产链；运行时结果是 **36/48 完成、12/48 明确拒绝**，不能将流程完成写成全部查询通过。依据源码和本次原始游戏 trace 修正后，隔离原生回放为 **48/48 完成**。下一步是[地形原始对照与实际放门校准](task4-terrain-calibration-candidate.zh-CN.md)，Task 4、C04 和历史准备故障保持开放。

## 实采身份与已经成立的结论

- 原始 JSONL：`PortalProduction_20261209_142423_20488_1.jsonl`，3,709,579 bytes，SHA `8f09d4b91172152347a091e274fe76ac326eca96ef6393acefa4eeb6ddcf3942`。
- traversal：504,310 bytes，SHA `40609eabdfbf8d490982d4e9ba69d44013c681e50191ec10414ba4095daee418`。
- 两份文件在 `.superpowers/artifacts/task4-production-surface-capture-2026-12-09/raw/`；[归档回执](evidence/task4-production-surface-capture-2026-12-09/archive.json)记录原路径、长度与散列。旧 C5/DC3 和失败输入未覆盖。
- 地图 `maps/c2m1_highway.bsp`，map generation 5 / pair 1；蓝门 `(893.90625,3679.46875,-913.96875)`，橙门 `(1063.1875,3679.46875,-913.96875)`，均 `(0,-90,0)`。
- 四个 mounted 资源和两色 draw checksum/bone 身份通过；共享校准准备成功，未启用 placement。此次不能证明重新放门后的轮廓/贴地发布。

| 项目 | 蓝侧 / 入口 0 | 橙侧 / 入口 1 |
| --- | ---: | ---: |
| 完整读取的 brush | 71 | 115 |
| 静态 prop 条目 | 17 | 27 |
| 地图 displacement 清单 | 326 | 326 |
| 区域完整三角形 | 20 | 0 |
| 生产快照模型 | 393 | 403 |

整体模型创建/释放 **796/796**，prop 提取/释放 **198/198**。没有 poison/restart，未接管 movement、未写 BSP。brush 84 的两个 `STONE/STONE_EXT_04` 面实测为 `props=65535 / signedProps=-1 / flags=2048`；全批共 37 个此类属性面，186 个 brush 全部完成。这验证了保留宿主 `-1` 的修正；旧失败日志未记录原值，仍保留其证据局限。[完整解码与原始对照](evidence/task4-production-surface-capture-2026-12-09/oracle-comparison.json)可复核。

## 两项宿主结果适配

源码快照仍为 `c6e36f88f0ce10ee115451060d56d3efe0b46c82`。沿用已核实的 `engine/engine_inc.vpc` → `cmodel.cpp/cmodel_bsp.cpp/cmodel_disp.cpp`，本轮没有增加原生接口、猜测 ABI 或重新逆向既有边界。

**静止 brush 占位。** 12 个拒绝均是 kind 2、静止 8-unit hull，原因 `unknown-hit-surface`。原生自建模型正确给出 fraction 0、startsolid/allsolid，但没有接触面且 left 为 0。宿主 `CM_ClearTrace` → `CM_TestBoxInBrush` → unswept `CM_BoxTraceAgainstLeafList`（`cmodel.cpp:1307,2092,2170`）没有命中面，保留空 plane/surface，并令 left 为 1；本次 12 个原始 trace 与之吻合。

`PortalStaticQuery` 仅对静止、delta 为零、fraction 0、startsolid 与 allsolid 同时成立、全部属性已知的 **Brush** 输出该宿主空表面合同。仍保留 contents/world 身份，起终点从带 offset 的原 ray 恢复。swept、标志不一致、未知元数据和 displacement 不走这条适配。原始 VPhysics adapter 和 poison 边界不变。

**几何平面。** 原来的 32 个有效命中仅 `distance/planeMeta` 与原始 trace 不一致：例如向下 hull 的源平面是 `z=-968`，native 返回中心接触位置 `-959.96875`；类型也为 0。源码箱体路径 `cmodel.cpp:919–935` 使用源面距离；加载器 `cmodel_bsp.cpp:702–720` 保留 BSP type 并计算 signbits。`utils/vbsp/map.cpp:226` 的 `PlaneTypeForNormal`、`public/mathlib/mathlib.h` 的 0–5 类型和 `mathlib_base.cpp:787` 给出对应值合同。

`PortalBrushMetadata::ResolveTrace` 在既有面归属成立、候选平面唯一时，发布源面在查询空间的 normal/distance/type/signbits。相同材质而不同平面仍拒绝；不靠中心位置或 hull 支撑距离重建 plane，也不修改 fraction/endpoints。owner 与离线回放共用该实现，源面变换兼容原远端模型空间及已烘焙 querySpace。轴向 type/signbits 有此次原始 trace 证据；非轴向分类和变换是源码支持、离线测试的值合同，尚非所有零售地图的运行认证。

## 实采输入的隔离原生回放

新增 `tests/prepare_portal_production_fixture.py` 从完整 schema 2 校验并导出输入：保留精确浮点字、凸体拓扑、逐面属性、querySpace、覆盖范围与查询顺序。远端模型已经烘焙，回放不会二次变换。`PortalProductionReplayTests.cpp` 只加载冻结 vphysics/tier0/vstdlib，重建自有模型，通过真实 Environment、归属器和查询协调器执行；不使用游戏裸指针，不加载 engine/client/server，也不声称再次执行了整个 production Build/Owner Prepare。真实生产链的证据来自上面的运行日志。

| 保留阶段 | 完成查询 | 原生模型查询 | 预期不符 |
| --- | ---: | ---: | ---: |
| 旧行为精确复现 `native-baseline` | 36/48 | 16,090 | 0（含预期的 12 拒绝） |
| 静止占位 RED `native-red` | 36/48 | 16,090 | 12 |
| 静止占位 GREEN `native-green` | 48/48 | 16,090 | 0 |
| 平面 RED `native-plane-red` | 48/48 | 17,968 | 32 |
| 最终 `native-host-green` | 48/48 | 17,968 | 0 |

每轮都是 796/796 模型创建/销毁。最终 17,968 包含 48 个基础查询及 6 个新增地形请求预演。**44 个基础结果的可比字段与实采原始 trace 一致**（只归一化进程地址与浮点正负零）；另 4 个门洞中心查询保留预期差异：原世界仍命中原墙，候选门洞放行。这不是任意场景或地形等价证明。

[回放汇总与散列](evidence/task4-production-surface-capture-2026-12-09/replay-analysis.json)保留所有中间轮次。最终 `native-host-green` 的 `native-hit.trace` 是未适配原生值，`attributedTrace` 是面适配值；中间 `native-plane-green` 的同名 trace 已在归属后记录，只作为中间回归结果，不用来证明原生 plane。原始失败、早先 214-hit/2-refusal 和 216-hit 批次均保留。

## 下一轮的区分性问题

此次 20 个非空地形三角形已被生产链读取和建模，但基础 48 查询没有地形最终命中。`cmodel_disp.cpp` 的 `CM_TestInDispTree/CM_PreStab/CM_Stab/CM_PostStab` 具有全 BSP 深层占位语义，有限局部 polysoup 尚不能替代。

新增有限 `PortalTerrainOracle::Plan`：每入口最多两个来源，每来源六个请求，均要求整个 ray/hull 在已封存覆盖范围内；独立记录 input/result 和 footer 计数，不改变基础 48。六项分别是 point/hull 向下、浅/深静止 hull、表面下 2/16 units 的静止 point。实际输入预演选中蓝侧 source 3 / primitive 5：前三项命中地形，深 hull 命中下面 brush；两个下方 point 在候选里为空。**只有下一轮原始游戏 trace 才能判定深层差异**，深 hull 被 brush 遮蔽的控制项不能证明地形正确。

共享校准下一步使用已有 opt-in `calibrate`，先完成一次生产，再各重新放置一扇门并第二次采集 draw/生产快照；将 `PortalSharedCalibration placement` 的 24 点轮廓、render/angles/gapBefore/gapAfter 与第二份 header/draw 对应。无需穿门，不恢复旧 C02/C03/C04 广泛队列。

## 验证与交付边界

brush/plane 24、query 19、owner 16、production/shared 7、terrain planner 5 组通过，Python 175 项通过；隔离 Debug x86 完整及最终增量构建通过，已有 convar 警告保留。源代码测试具有上述失败再通过记录。[交付核验](evidence/task4-production-surface-capture-2026-12-09/verification.json)记录文件与历史证据散列、分支、候选和检查结果。

当前分支仍为 `codex/portal-source-guided-rebuild`，HEAD `63656bb3e9be19cc22cc08823b9d6b639b15d18e`；没有提交、推送、启动游戏或注入。新 DLL **pe-6B196CDC**，SHA `eb53570a896a8b328d6a64ab9b02765538790f7a157d8caa8b4f4e5647835773`，2,682,368 bytes，安装与回滚见候选文档。Task 4 仍在进行；实际 movement、C04 和旧准备故障均未关闭。
