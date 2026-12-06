# C04 第二轮分析与后续接入方向

2026-10-21，`codex/portal-official-mechanism`，游戏构建 `pe-6AD8D016`。本轮分析三个 JSONL 和一份主日志，原件位于 `TestLog/官方原理复刻测试/C04/2/`。输入 SHA-256、逐次计数、状态、查询参数分布及主日志行号保存在[证据清单](evidence/c04-round2-analysis.json)。

复算入口为 `python docs/research/portal-official-rebuild/evidence/collect_c04_round2_analysis.py`；调用现有生产解析器并重建证据清单，不修改原始日志。各原始 JSONL 单独执行 `python tools/analyze_portal_physics_probe.py <文件>` 均返回 3，含义见下文。

**三次采集均正常保存，命令反馈与有效空代理基线已取得游戏运行证据。当前会话的本地玩家在采样点没有 VPhysics controller、站立/蹲伏物理对象，但普通移动和跳跃正常推进。下一步应优先补齐 C03 的实际玩家 movement 查询链；C04 的代理创建、启用后的反馈和接触过滤仍需独立验证。**

## idle 与采集完整性

| 文件尾号 | 开始时间（UTC+8，文件名换算） | 首末事件跨度 | 结束原因 | 事件数 |
| --- | --- | --- | --- | --- |
| `_1.jsonl` | 23:13:25 | 15.036 秒 | timeout | 1052 |
| `_2.jsonl` | 23:14:01 | 14.972 秒 | timeout | 607 |
| `_3.jsonl` | 23:14:36 | 13.527 秒 | console | 471 |

跨度按事件的 QPC 时间计算，不等同于精确开始/停止耗时；停止之后没有额外的结束时钟事件。三份 header/footer、事件计数均一致，读取必需字段完整，配额丢样与锁竞争丢样为零，已记录 seq 区间内无缺号。

主日志第 502、853 行分别记录前两次 `saved ... reason=timeout`，第 1164 行记录第三次 `saved ... reason=console`；第 1365 行最终状态为 `active=0 installed=1 pending=0`。因此手动停止路径也已经有真实成功保存的证据。

日志中的 idle 出现在第 369、905、1367 行：分别是开始前、第二次超时保存后、第三次保存后的空闲确认。用户记忆中的“第一轮 stop 显示 idle”无法逐次映射到第一份 JSONL；能够确认的是，前两份都已自动保存，保存之后再 stop 返回 idle 符合当前状态机，并非采集失败或数据丢失。

计时从 `start` 发布采集开始，使用 `GetTickCount()`，没有“关控制台后重新计时”的逻辑；普通帧检查到 15000 ms 后结束。见 [Command/Frame/Stop 实现](../../../src/Portal/PortalPhysicsProbe.cpp)。第一份 451 条 PostThink 记录中，玩家位置恒为 `(33.7403,-1127.8688,-119.96875)`、速度恒为零；这份数据只能视为静止基线。第二、三份的水平位置和垂直速度均变化，分别包含约 56.94、56.97 单位的高度范围及站立/蹲伏标志变化，已补上活动基线，无需仅为第一份再测一轮。

## 本地玩家代理的确定结果

三次合计 **176 个 baseline 样本和 1299 次本地玩家 PostThinkVPhysics 调用**：

| 项目 | 三次采集的结果 |
| --- | --- |
| baseline 读取有效位 | 全部 `0xFFFB`；只缺不适用于 NULL controller 的虚表读取位 |
| 玩家/env/solver 绑定 | 全部 `bindingAdmissible=true` |
| controller | 成功读到 NULL，全部 `absent` |
| stand / crouch / active physics object | 成功读到 NULL |
| sv_turbophysics | 全部 1 |
| sv_turbophysics_shadow | 全部 0 |
| PostThink 前后代理字段 | 全部为零 |
| PostThink 前后物理目标位置/速度 | 全部为零，未发生目标更新 |
| UpdateVPhysicsPosition / ShadowUpdate / controller 更新与 getter | 均未记录到 |
| 与本地玩家关联的 solver 调用 | 未记录到 |

这次已排除第一轮“读取失败也可能被写成零”的歧义。第二、三份中玩家普通运动确实推进，而 PostThink 前后目标仍为零；不能再把“本地玩家必然已有物理代理”当成接入前提。

该现象与目标指令吻合：`server+0x16fe56` 检查 `player+0x1dd8`，为空就跳到返回路径（见[指令](evidence/c04-server.dll-disassembly.txt)，第 136–137 行及 `0x17021d` 尾部）。上一轮定位的 CTerrorPlayer 初始化开关也与本轮实际值一致：`sv_turbophysics_shadow=0` 选择清理代理的分支，见[第一轮开关指令](evidence/c04-round1-shadow-gate.disasm)。

当前证明范围是此游戏版本、会话和采样窗口。没有初始化/销毁事件，不能把静态开关分支与采样到的空指针扩大为“已观测完整创建/销毁过程”；也不能据此断言所有模式、配置或特殊状态都没有代理。非本地玩家的 solver 调用被过滤，不可将 solver=0 解读为整个游戏物理系统未运行。

## C02 自然查询获得了什么

| 事件 | 第一份 | 第二份 | 第三份 | 合计 |
| --- | --- | --- | --- | --- |
| PostThink | 451 | 442 | 406 | 1299 |
| 原生 TraceBox | 540 | 105 | 10 | 655 |
| baseline | 61 | 60 | 55 | 176 |
| 其余七类 | 0 | 0 | 0 | 0 |

655 次查询均来自返回地址 `engine+0x17918c`，正好对应已定位的 `0x17918a` 调用 slot36 后的位置（见[engine 指令](evidence/engine-c02-caller-2026-10-18.txt)，第 423–424 行）。这把“静态找到的查询调用点”推进到“确实捕获游戏内自然调用”。

其中 650 次为零 extents 的射线，5 次为半尺寸 `(1.5,1.5,1.5)` 的小盒体；84 次 fraction 小于 1。输入 Ray 均保持不变，axisMatrix 均为 NULL，startsolid/allsolid 均为 0；返回的 surfaceProps、surfaceFlags、hitEntity 原始字段均为 0。没有 DestroyCollide 事件。

**这些查询不能被认定为本地玩家 movement hull 查询。** kind7 当前是全局采集，不按玩家筛选；本轮全部 `cmd=0,parent=0`，没有关联到本地玩家的已记录服务器 RunCommand 或 PostThink 作用域，也没有与玩家完整 hull 相符的尺寸。不能仅因玩家当时在活动就归因于玩家移动，更不能用 model 地址直接认定它是某类 brush/static prop/displacement。

因此本轮没有验证 C02 的内部重叠/allsolid 差异、最终 movement trace 合成、真实材质归属或引用/销毁顺序。已有严格 allsolid 反例继续有效。

三份运行解析器均为 **`quality=complete`、退出码 3**：前者表示这些记录满足数据检查；后者表示指定 callback 覆盖仍缺失。`missingCoreKinds` 仍列出五类代理链回调，`missingCollisionObservations` 仍列出 solver，`officialMechanismValidated=false`。不能为了让本轮“通过”而删除这些缺口。

## 后续顺序

1. **优先 C03，连同 C02 补证。** 沿当前 server GameMovement 和 client prediction 的实际入口建立玩家/命令/查询作用域，覆盖 TracePlayerBBox、ground、step、stuck 和可能绕过该入口的查询。关联原始 BSP/实体查询、原生局部查询和最终 trace，保留 fraction、法线、重叠标志、ground/实体身份。由该链路确定官方组合查询应替换的位置，同时保留 L4D2 的运动参数。
2. **C04 保留为独立适配关口。** 先逆向确认初始化、销毁和开关生效时机，判断启用原生 shadow 是否能在合法生命周期建立、恢复，并是否改变原有运动响应。之后再设计有界的代理启用/过滤/接触刷新实验。不能要求测试者直接改开关来“补出”回调，也不以此次无代理为由永久移除官方代理及未来实体扩展职责。
3. **当前无需重复第二轮步骤。** 第三份已覆盖手动保存，第二、三份有活动数据。下一次实测应在新增 movement 关联或生命周期探针准备好后，针对明确缺口安排。

原 BSP 保持完整。默认无 shadow 会影响 C04 的接入条件，不改变官方的局部几何、门环境归属、出口约束和查询合成方向，也尚未证明这些能力已在 L4D2 实现。本轮只更新分析与阶段记录，没有修改产品源码、编译、部署或启动游戏。
