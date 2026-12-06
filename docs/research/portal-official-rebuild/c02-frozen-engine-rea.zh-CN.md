# C02：冻结 L4D2 engine 的 BSP trace 静态核对

日期：2026-10-24。分支：`codex/portal-official-mechanism`。本报告只覆盖冻结引擎的静态行为；未启动游戏、未执行 engine.dll、未改产品查询或原 BSP。

**静态汇编已确认：L4D2 的一般 brush hull 裁切确实使用 0.03125 的进入／离开偏移和严格区间比较；不能只按 VPhysics 返回的最早接触 fraction 接管原查询。** 列表与完整 world 查询最终可以进入同一裁切函数，但候选遍历不同。故“两个结果命中时间接近”也不能自动视为完整 trace 等价。

## 1. 目标与证据

- 目标：`J:\Games\Left 4 Dead 2 v2.2.4.3\bin\engine.dll`。
- SHA-256：`677bbdc3430879a3c2bf25bd3a181791f2286e540260c946425746456cd3ce2f`。
- PE machine `0x14c`，映像基址 `0x10000000`；以下均为 **VA**，RVA = VA − 基址。
- [只读 PE 身份／常量](evidence/c02-offline-2026-10-24/rea-static-identity.json) 由 [独立读取脚本](evidence/c02-offline-2026-10-24/rea-read-static.py) 生成，包含文件偏移与原始字节。脚本读取文件，不调用 `LoadLibrary`。
- [BSP 汇编](evidence/c02-offline-2026-10-24/rea-bsp.disasm)、[引擎接口汇编](evidence/c02-offline-2026-10-24/rea-enginetrace.disasm)、[完整 BSP 查询汇编](evidence/c02-offline-2026-10-24/rea-fullbsp.disasm) 来自本机 GNU objdump 对同一目标的只读反汇编。名称由调用结构与源码对照推断，不是二进制调试符号。
- REA 6.7.0 / Ghidra 12.1.4：目标专用 [seed](evidence/c02-offline-2026-10-24/rea-engine-seeds.tsv) 与 [调用计划](evidence/c02-offline-2026-10-24/rea-plan2.json)；六条 `analyze_function` 均成功，首次分析约 249 秒。完整 [Evidence bundle](evidence/c02-offline-2026-10-24/rea-seeded2/evidence.json) 共 6 条；[Evidence 索引与文件哈希](evidence/c02-offline-2026-10-24/rea-evidence-index.json) 保留目标身份、限制和未解间接调用；[关闭结果](evidence/c02-offline-2026-10-24/rea-seeded2/91-close.json) 与 [关闭后会话](evidence/c02-offline-2026-10-24/rea-seeded2/92-session.json) 确认 `open=false, cleanup_pending=false`。

| REA procedure | Evidence ID | 本轮用途 |
| --- | --- | --- |
| `0x1014d8e0` | `ev_eba199c0dd3a857890187d5f5694e0bdfcbd93e6b8e9fefcae29ce84cbbcfe2a` | 一般 brush hull 裁切、enter/leave、metadata 写回 |
| `0x1014d5f0` | `ev_6e44799699778fd801b144a44b1b462ef6ed1d3381353bb7c11c09677b022ee6` | 点 ray 分支对照；不作为玩家 hull 主证据 |
| `0x1014f9b0` | `ev_19431c733dc4e1021da5455f8775f5f458c4f79f46db4b1838ff0ca305258fde` | 列表 world 候选循环 |
| `0x10150410` | `ev_638ddd2ce0ef172b1f95f1bbf5969dd93a49270c4db298de0079665289fbcf06` | 完整 BSP 查询入口及 swept hull 路由 |
| `0x10179760` | `ev_bd6cdf1a15b9cac6ee83c35013d93fdabdb5a844c1bbdc4de0546e514ec7ebce` | slot5；9 处未解间接调用 |
| `0x1017a240` | `ev_162c931c839ca66bffa623889f286966b7dde01e9fbd8ba2f7976d9769a25f5a` | slot8；7 处未解间接调用 |

分析 profile digest 为 `70926416f3755d52b55b3cd40464df8e61d5a35f372b997fa31e2bbd878a7a15`；seed SHA-256 为 `99dccf390790a973e4443e543b331a3a56750cd4189e28cd4d25deab2b047c6c`。REA 确认 6 个入口创建成功；这些入口是已由汇编／vtable 核验的调用方断言，并非 Ghidra 自动发现的函数名。PDB 名称与结构未恢复；伪代码参数出现 `in_ECX/in_EDX`，本报告不据此声明可调用 ABI。bundle 的 `unknowns=0` 仅为导出计数，不能覆盖 dossier 中明确存在的未解间接调用。

默认 MCP 会话未识别已知入口，因此另开带 seed 的独立会话；未修改用户级 MCP 配置。默认会话导出时因目标目录不存在而失败，随后关闭造成该会话两条 retained Evidence 未保存，不能把空的 `rea-default-evidence.json` 作为成功分析证据。首次独立会话在 Windows 沙箱中无法建立 Ghidra 私有副本（Win32 5），失败输出保存在 `rea-seeded/`；随后在获准的静态分析权限下重跑 `rea-seeded2/`。这些失败不说明引擎没有对应函数。

## 2. 两条查询路径与 world-only 边界

两个已知接口表 VA `0x103873fc`／`0x10387474` 的 slot5 均为 `0x10179760`，slot8 均为 `0x1017a240`，由 PE 字节独立核对。

| 路径 | 汇编事实 | 解释与范围 |
| --- | --- | --- |
| slot8 列表入口 | `0x1017a2ab–0x1017a30f` 检查范围；`0x1017a319` 取自身 slot5；`0x1017a323` 可回退调用 | 不能把列表查询无条件等同完整查询；本轮日志未触发内部回退 |
| slot8 world 部分 | `0x1017a369` 调 `0x1014f9b0`；此函数 `0x1014fe82–0x10150071` 顺序读捕获列表里的 brush 编号、过滤 mask 并调用 hull 裁切 `0x1014d8e0` | 该辅助函数名称对照 `CM_BoxTraceAgainstLeafList`；这里按已有列表顺序遍历，不是重新沿本次射线路径遍历 BSP |
| slot5 world 部分 | `0x1017995b` 调 `0x10150410`；swept hull 在 `0x10150624` 进入 `0x1014efb0`，其叶节点分支 `0x1014f102` 调 `0x1014e770`，再于 `0x1014ea14` 调 `0x1014d8e0` | 名称对照 `CM_BoxTrace` → hull 树遍历 → leaf brush 枚举；ray 与不动查询走其他分支 |
| slot8 world-only | `0x1017a380–0x1017a390` fraction 为 0 时早退；`0x1017a39e–0x1017a3a5` filter 类型为 1 时早退 | 发生于后面的实体／静态道具枚举之前 |
| slot5 world-only | `0x10179978` startsolid 时早退；`0x1017998d–0x10179992` filter 类型为 1 时早退 | 本版不是照抄 slot8 的 fraction==0 条件；两条实际二进制分别核对 |

`TRACE_WORLD_ONLY == 1` 的名称来自 SDK 接口，二进制事实是比较返回整数 1 并跳至函数尾。结合当前探针 world filter 返回 1，可排除静态道具参与本轮 world 对照；不能用“可能遇到 NPC／prop”解释该 world 对照中的法线差异。

同分结果可能保留先枚举的 brush；完整查询的树路径、列表建立顺序与 local 模型数组顺序不是同一契约。本轮没有保存原引擎列表内部数组，也未记录每个 brush 的访问次序，**不能断言 cmd2498 的差异已经还原到具体哪个叶节点先后**。

## 3. 一般 brush 的 hull 裁切

入口 `0x1014d8e0` 的 brush side 数为 `0xffff` 时转 `0x1014c680` 优化 box 分支；一般 brush（如七平面的 brush118）进入下述循环。不能把本节 general-brush 结论扩大成所有 box／位移面／静态模型算法的完整复刻。

1. `0x1014da1c–0x1014da90` 计算 plane 距离：`effectiveDist = plane.dist + Σ abs(normal[i] * extent[i])`；`d1 = dot(start,normal) - effectiveDist`，`d2 = dot(end,normal) - effectiveDist`。extent 累加使用 x87，点积和后续除法有 SSE 标量指令；本轮没有捕获游戏浮点控制字，不能声称纯 Python float32 公式逐指令等价。
2. `0x1014da95–0x1014daa3`：起点与终点都在该面外侧时立即返回。
3. `0x1014dabc`：进入面计算 `max(d1 - epsilon, 0) / (d1 - d2)`；`0x1014dad4–0x1014dadf` 仅在更大时更新 enter 与 leadside。
4. `0x1014dae4`：离开面计算 `(d1 + epsilon) / (d1 - d2)`；`0x1014daf9–0x1014dafe` 仅在更小时更新 leave。
5. epsilon 常量 VA `0x103727d4`，文件偏移 `0x3719d4`，字节 `00 00 00 3d`，即 float32 **0.03125**。
6. `0x1014dbbd–0x1014dbc0`：若 `leave <= enter` 则返回；`0x1014dbdb–0x1014dbde`：若 `trace.fraction <= enter` 则返回。两处都是严格接受条件。
7. 接受后 `0x1014dbec–0x1014dc34` 写 fraction，并从选中的 leadside 复制 plane、查 surface，再写 brush contents。`0x100ee6c0` [复制函数汇编](evidence/c02-offline-2026-10-24/rea-plane-copy.disasm) 明确复制 normal、dist 和四个 plane metadata 字节。原 BSP plane 与 native 接触点重构的 plane.dist 不必相同；不能只补一个常数偏移。

另外，startsolid 分支 `0x1014db26–0x1014dbb2` 有独立的 allsolid／fractionleftsolid 更新。本轮没有使用实测正样本完整验证该分支，也没有据此把 VPhysics 的 allsolid 清零。

本地 CSGO `engine/cmodel.cpp` 的 `CM_ClipBoxToBrush`（约 1511–1682 行）用于命名和理解对照；公式与严格比较的结论以上面的冻结二进制为依据。Portal `portal_util_shared.cpp` 里的本地／远端模型组合和元数据恢复是另一层，须由独立的官方结果契约研究约束，不能由这个 BSP 内部函数替代。

## 4. 对 C02 第二轮三个差异类别的影响

- **brush118 顶边：** 已保存的 server seq15583 参考计算 enter≈0.389677584、leave≈0.384720534，符合实际二进制拒绝的 `enter >= leave`；client seq15603 使用不同 delta，enter≈0.423713982、leave≈0.532299995，符合接受条件。由此“引擎应按这个区间规则拒绝服务器那条 hull”的机制依据升级为目标二进制汇编证据。**仍不是引擎函数离线执行结果，也未证明运行时实际访问 brush118 的每个分支。** 原生 VPhysics 重放的结果应单独报告。
- **零 fraction 法线：** strict fraction 更新与列表／完整枚举分离都已在本版确认，支持接触平面归属受顺序影响的解释。尚缺实际候选访问次序，不能将所有 12 条差异直接归零或扩大容差。
- **接近终点的 local hit / world miss：** epsilon 确实存在，但本轮没有完整复刻优化 box 分支及遍历裁剪，也没有证明这两条差异仅由 epsilon 引起。继续作为显式的 hit/miss 契约样本。

## 5. 接入建议和剩余范围

先把原生重放与本报告的区间判据放入研究契约层，保留原始结果、候选来源及元数据。只有候选取舍、同分、正向地面命中、起始重叠等语义有明确决定后，才评估覆盖运行时返回值。

本轮完成的边界是冻结引擎通用 hull 裁切和两条 world 路由；未完成优化 box 全部边界、完整 BSP 访问顺序回放、任意朝向 portal 组合、游戏浮点环境采集与 C04 代理生命周期。静态发现不能替代这些关口，也不需要玩家为本报告重复一次相同测试。
