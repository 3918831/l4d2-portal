# Task 4：地形实采、放门对应与共享渲染续作（2026-12-09）

用户完成 **pe-6B196CDC** 两轮采集并反馈“未发现异常”。两轮均完成 48/48 基础查询，已证明上一轮 brush 静止占位/源平面适配在当前游戏中的结果；实际放门、第二轮查询 frame 与模型绘制位置也已关联。非空地形发现了可定位的元数据和接触平面差异，本轮修正后完成原始输入回放。Task 4 仍进行中，下一入口是[共享轮廓近裁剪候选](task4-shared-render-candidate.zh-CN.md)。

## 原始证据与运行结果

先将游戏日志完整归档到 `.superpowers/artifacts/task4-terrain-calibration-capture-2026-12-09/`，复制前后 SHA 一致；[归档清单](evidence/task4-terrain-calibration-capture-2026-12-09/archive.json)记录大小、路径、候选与用户反馈。

| 采集 | JSONL SHA256 | 基础查询 | 模型创建/释放 | 提取创建/释放 |
|---|---|---|---|---|
| 1，原门位 | `a7a8ecc09d1ede1bed5cfc5cd220e1f3ddb6c699cd60bbf2470d3e4f904f25c3` | 48/48 | 807/807 | 198/198 |
| 2，重新放门后 | `4e24fedf6a7702382922028d96e896407d5aef122380a4b23100ca401e7e55a7` | 48/48 | 839/839 | 230/230 |

两轮 outcome 均为 `bounded-production-complete`，无拒绝、poison 或 restartRequired。各有 44 个基础结果与原游戏 trace 的可比字段一致，4 个保留“原墙命中、新门洞放行”的预期差异。不是 48 项全部与原墙相等。

第一轮蓝/橙侧分别 71/114 个 brush、17/27 个 prop 条目、20/10 个地形三角形；第二轮为 71/120、20/32、19/0。地形原始对照分别 12、6 项，单独计数，不包含在基础 48 项内。[第一轮完整分析](evidence/task4-terrain-calibration-capture-2026-12-09/capture-1.json)和[第二轮完整分析](evidence/task4-terrain-calibration-capture-2026-12-09/capture-2.json)保留实际输入、原始字段、库存和 draw 记录。

## 地形差异、来源和适配

采样对象是 source 3 / primitive 5，中心约 `(766.666687,3456,-970.666687)`。每个相关方向包含向下点/box、浅/深静止 box、面下 2/16 单位的点。

1. **packed triangle 字段不是 trace flags。** 原记录 triangle `+6` 的 `1513 (0x5e9)` 包含 sign bits、plane type 和 flags；正确 trace flags 为 `(packed >> 6) & 31 = 23 (0x17)`。`src/public/dispcoll_common.h:78–80`、`dispcoll_common.cpp:646–676` 支持此解码。`src/engine/cmodel_disp.cpp:36` 的 SURFPROP2 选择也必须使用解码后的 bit 4。原 raw 值仍保留，新 `PortalDisplacement::TraceFlags` 只在发布/绑定时解码。
2. **接触平面距离。** VPhysics 原值含 hull 支撑或接触余量；用它直接发布会得到 `-1020.069641` 或 `-1028.682129`，实际源支持平面约 `-1028.713379`。新 `ResolveTrace` 在接触附近用完整 triangle/box SAT 选择同一 native normal 下的唯一源支持平面，仅修正 distance；缺失、退化、不同平面歧义均拒绝。保留原生 fraction/end/normal/type/signbits，不修改原生 adapter。
3. **静止 hull 重叠。** `CM_TestInDispTree` 返回空 plane/surface、disp 0、left 0，和 brush 的 left 1 区分。新增适配仅允许已知单一属性、非零 hull、静止且 startsolid/allsolid/fraction0 的 displacement；不扩展到 swept overlap、点 Stab 或未知属性。
4. **点查询仍有约 1/32 单位余量。** 原生 fraction `.499509871`，原游戏约 `.499999642`；沿法线提前接触，端点约差 `.03137`。本轮保留该差异，使用显式容差对照。新参考树 `game/shared/portal/portal_util_shared.cpp:617` 的 displacement 路径本身使用 VPhysics TraceBox；旧 Portal SDK 对应路径不同。不能伪造 fraction/end 使结果看起来逐字节一致。
5. **面下点没有发现漏碰撞。** 2/16 单位下方的点，在新查询和原游戏中均 clear。原游戏 Stab miss 留下的 scratch plane/material 与“未命中”无关；比较时只对双方 clear 排除这些无意义字段，完整原值仍留存。深 hull 选中的是下层 brush，不能当作 displacement 深体积阳性。该局部结果不证明任意地图/深度下全局 BSP Stab 语义等价。

REA 复用冻结 engine SHA `677bbdc3430879a3c2bf25bd3a181791f2286e540260c946425746456cd3ce2f`：`0x10163dd1..0x10163ddd` 对 triangle+6 执行 `SHR 6 / AND 1f` 后写 trace+34；`0x10154580` 按解码后的 bit4 选择 +6e/+6c 属性。[两条导出证据](evidence/task4-terrain-calibration-capture-2026-12-09/engine-triangle-flags.json)。未引入新 ABI 或新的原生读取偏移；Trace84/triangle 既有读取边界保留。

## 放门、绘制和查询的对应

traversal SHA `df222af752e196454b58bc0d5bd14f09b255e61d4a7655464959d09b8f054ae8`。`calibrate` 后两色均记录 outline24、snapped1；最低支撑点 gap 从 `-1.599400 / -2.067357` 修正至 0。

| 门 | 请求的 render center | 第二轮实际 frame 与 draw translation |
|---|---|---|
| 蓝 | `(923.255432,3679.46875,-914.020325)` | `(923.25,3679.46875,-914.03125)` |
| 橙 | `(1112.988159,3679.46875,-914.020325)` | `(1112.96875,3679.46875,-914.03125)` |

实际查询 frame 与 draw translation 相等；请求到实际位置的误差均小于 1/32，符合源码 `coordsize.h` 的 5-bit fraction/cell-origin 路径。请求 yaw270 与 draw yaw-90 等价。不把请求的全精度浮点误称为已原样同步，也不对实际收到的位置再次擅自贴地。四份 mounted 身份和两色 checksum/单骨骼映射继续通过。[逐事件分析](evidence/task4-terrain-calibration-capture-2026-12-09/placement-analysis.json)。用户“未发现异常”作为主观反馈单独记录，不能代替数值证据。

## 回放与共享近裁剪接线

实采 geometry/射线原字保留，仅重建旧 scene 的错误地形 metadata。最终两轮离线回放分别执行 23,691 / 20,323 次原生查询，基础各 48/48，地形各 12/12、6/6 语义对照通过；其中可比字段精确一致仅 4/12、2/6。模型分别 807/807、839/839，零失败。额外验证 Ground 值消费 3 次、Position 值消费 12 次（重叠与 clear 各 6），后者检查两次 mask 和 world→handle 映射。[回放分析](evidence/task4-terrain-calibration-capture-2026-12-09/replay-analysis.json)。这些是重建模型、合成 world token 上的值消费者，不是游戏原生 Ground/Position callsite 执行，更不是 movement 接管。

近裁剪 stencil proxy 此前仍用 12 个椭圆切平面。现在 opt-in 后从同一份 map-scoped `PortalSharedCalibration` 复制实际 24 点轮廓；每次核对当前 model checksum，保留线程/map/poison/stop 边界。按 left/up 的 CCW 边界转换为 renderer 的 right/up 半空间，保持源码的视觉 1.1 扩张、zNear+.05、front clip 和矩阵恢复合同。非法非空轮廓拒绝绘制，不降回旧轮廓。仅完整打开的模型启用，开门动画沿用已有显示，留待 Task 7。两棵参考树的 `portalrenderable_flatbasic.cpp` 作为算法参考，不宣称这是 L4D2 原生活跃 Portal renderer。

渲染几何新增菱形裁剪、24 点 roll 和无效轮廓用例，已保留真实 RED 并转绿；legacy 4 组保持。`PortalRenderFix` 成功绘制日志新增 outline 字段，24 才表示共享轮廓实际参与，0 表示旧路径。

验证：terrain 15、query 20、owner 16、production/shared 7 组；render geometry 6 组及 mesh writer 通过；独立原生 terrain 6 direct+2 owner、模型 3/3；Python 176 项。完整 Debug x86 与交付校验见[验证清单](evidence/task4-terrain-calibration-capture-2026-12-09/verification.json)。旧失败输入、旧 214-hit/2-refusal、旧准备故障、EAB 36/48 实采、原始 CDC 日志均保留。

剩余：新地形适配及共享 proxy 的游戏运行确认，随后按 Task 4 条件审查是否进入 Task 5。不能用本轮释放平衡关闭 C04 或历史准备故障；BSP 写入、玩家运动替换均未启用。
