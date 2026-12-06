# C02 官方外层消费：位置判据差异、条件化回放与原生阳性

2026-10-25，`codex/portal-official-mechanism`。承接[分组首轮实测](c02-group-round1-analysis.zh-CN.md)。本阶段新增离线合同、回放与证据，未修改游戏 C++、未重新部署 DLL、未接管玩家碰撞。

**结论：五组碰撞查询可以继续沿官方方案推进，但不能把合并后的 trace 直接回填所有 L4D2 调用点。** 已定位一项会影响门内停留的具体消费者差异：Portal 位置检查要求 `startsolid`；冻结 L4D2 服务端位置检查的返回判据只检查 contents 与实体。官方 clear trace 仍可能保留入口 contents/entity，因此必须同时适配位置判据。不是再调一次原生碰撞容差，也不能靠统一清空 contents 解决。

## 1. 官方合同已明确的边界

源码逐条引用、版本 SHA 与完整调用关系见[源码研究](evidence/c02-outer-consumer-source.zh-CN.md)。新增可执行值合同为 `tools/portal_movement_contract.py`。

| 位置 | 官方机制及本轮处理 |
| --- | --- |
| ProcessMovement | 入口以是否存在玩家 environment handle 同时初始化 allow/force；正常尾部清零。每次查询另读当前 handle/readiness。入口快照不随中途 owner 变化重设；当前源码的 CheckStuck 没有额外 force 写入 |
| BBox | 先 `_With`，必要时再独立调用 `TraceEntity`；只接受严格更近且非 startsolid/allsolid 的后置结果。不能用现有五组 Ray 输出代替 TraceEntity |
| `_With` | 无可用环境返回原查询；非 force 分支不是简单取最近。最终 hit 只用原查询回填 contents/surface，其余字段来自胜出候选 |
| Ground 象限 | 有环境时直接消费 inner，不经过 `_With`。保留 full-hull fraction/end，其余来自选择的象限；L4D2 的 restore bool 另需实采。Portal 客户端没有服务端的 not-ready fallback，不能杜撰统一回退 |
| Position | 普通阻挡要求 startsolid、entity、solid mask；服务端另有 proxy stuck 标志路径，且在普通分支之后。该副作用依赖代理身份，不等于“允许穿越” |
| Ownership | 来自 simulator take/release 与 player handle，不能以“离门近”“在洞内”“候选 clear”替代。其建立、转交、离开和门关闭链已整理，但 L4D2 尚未实现该状态 |

Python scope 的异常清理仅保护测试工具；原 C++ 是正常返回后的清零，不把测试工具的保护机制冒认为官方 RAII。未模拟 Portal `_DEBUG` 的位置阻挡重复查询，也未模拟完整 CategorizePosition/SetGroundEntity 或其运动副作用。

## 2. REA：已确认的位置消费者差异

本轮使用 REA 核对固定 server.dll（SHA256 `278a48dbc2668d6a9e826b3ba47ce798e343b46d4f8b26eda30e8ccc72f1d3dd`），保留[原始 Evidence](evidence/c02-outer-2026-10-25/rea-server.json)。地址为该文件静态 VA，RVA 为 VA 减 `0x10000000`，不是进程 ASLR 地址。

| 路径 | REA 指令证据 |
| --- | --- |
| 查询后读取 mask | `0x100f587d` 调用 vtable + `0x44` 的 provider |
| contents 判据 | `0x100f587f`：`TEST [EDI+0x30], EAX`；零则转无阻挡返回 |
| entity 判据 | `0x100f5884`：`CMP [EDI+0x4c], 0`；零则转无阻挡返回 |
| 有阻挡 / 无阻挡 | 前者调用实体 handle 获取路径并返回；后者在 `0x100f58a6` 分支写 `ffffffff`。该返回判定区间没有 startsolid 检查 |

整个查询后到两条返回的已知指令区间均有逐地址记录；没有把旧反汇编文本当成本轮 REA 结果。Ghidra 没有自动识别服务端函数入口，`analyze_function` 失败后改用 REA 的 exact instruction inspection。成功证据是指令级观察，不是完整函数反编译。客户端自动导入达到 900 秒期限后失败；后续 exact instruction 请求未返回有效证据，已终止等待并请求关闭目标。本轮客户端仍只有历史辅助查询资产，不声称新的逐指令确认。未新增解码工具或修改原二进制。

返回前还调用了其它虚函数，完整内部行为未扩展研究。本轮纯值模型只复现已确认的 contents/entity 决策，显式提供 mask，不声称恢复了 handle ABI、mask provider、调试绘制或完整辅助函数。

后续部署核验：上文关闭请求已成功返回，`binary_session` 确认 `open=false`、`cleanup_pending=false`，注册身份对齐且 Ghidra/JDK 检查全部通过。客户端具体分析瓶颈仍未确定，不能将分析超时说成基础部署损坏。详见[部署复核](evidence/c02-outer-2026-10-25/deployment-followup.json)。

## 3. 四份真实捕获的条件化回放

可复现入口：[collector](evidence/collect_c02_outer_consumers.py)；汇总：[JSON](evidence/c02-outer-consumers-analysis.json)。原 9 个日志文件 SHA 与首轮分析完全相同。数据质量不变：第 3 包因门位变化终止为 partial，其余 complete。

| 输入 / 结果 | 数量与意义 |
| --- | --- |
| 真实查询 | 1,060：BBox 384、position 67、ground 象限 92、辅助调用 517 |
| 构造诊断 | 88，单独统计；其中 site=0 是占位标签，不当作真实 BBox |
| 位置判据不一致 | 67（server 61、client 6）。在假设 ready 门环境的候选上，官方位置判据 clear，而 L4D2 contents/entity 判据有阻挡 |
| bound-forced 几何字段变化 | 439；全部字段有变化 1,060，后者包含 entity/surface/contents 差异，不能称为 1,060 次物理变化 |
| bound-unforced 几何字段变化 | 122；全部字段变化 214。这是“入口无 owner、稍后获得 handle”假设，不是默认玩家状态 |
| BBox/position 后置链缺口 | 有环境假设下 265 条无法完整判断：没有 touch/cvar/TraceEntity 结果。451 条 BBox/position 中其余只表示核心结果不触发该补查，仍不是实际替换许可 |

三列是相互独立的给定状态：无环境、有环境非 force、有环境 force；没有从稀疏查询推演真实 ownership 或跨查询 force 时序。ground 两个有环境列都直接用 inner。517 条辅助查询只展示候选，消费者路径未映射。

**67 是接入前的兼容反例，不是 67 次实际卡住。** 此计算使用捕获的查询 mask，未测返回前再次调用 mask provider 的输出；并且尚缺 BBox 后置链。61 条服务端样本已有本轮静态判据依据，6 条客户端样本目前沿用历史同构判据作待复核对照。正式接管前需要在两个运行域记录实际返回和 mask，将这些条件补齐。

## 4. 新执行的原生阳性与消费者固定例

复用冻结的 `PortalGroupNativeTests.exe`，本轮重新执行：**63 个模型、157 个样本、1,099 次原生查询、383 项几何检查通过**；模型 create/destroy 平衡。加载前核验 tier0/vstdlib/vphysics SHA，执行回执见 [receipt](evidence/c02-outer-2026-10-25/native-receipt.json)，原始输出见 [native.jsonl](evidence/c02-outer-2026-10-25/native.jsonl)。独立进程未挂接游戏，未加载 engine/client/server。

在真实原生输出上新增 **341 项消费者检查**，结果见[JSON](evidence/c02-outer-2026-10-25/consumer-positives.json)：

- 墙、地、天花板、斜面 4 个出口障碍中心样本：remote 实际获选；24 个非对称远端障碍样本通过。
- 8 个 hole 外样本不错误引入 remote；8 个 hold 样本保留 clear 与位置判据差异；8 个 withdraw 样本保持 clear。
- 4 个出口重叠样本保留原生 startsolid/allsolid，未为获得“可穿越”清零。墙向样本还暴露原查询 contents=0 被 OUTER 回填后的 proxy 身份需求；这里只输入符号 proxy 身份演示专门分支，不作为 C04 身份证据。
- 地面支持固定例中，第 2 象限提供向上法线和支持实体，只恢复 full fraction/end；其它值例另覆盖 full/象限 fraction 不同的情况。

几何与重叠标志来自本轮原生执行；surface/entity 是明确的符号 fixture，force 门槛另使用构造的 clear original。不能把这些说成游戏里已经接地、停在门内或被出口实体挡住。

## 5. 验证与保全

115 项 Python 回归通过。collector 验证 336 个本轮开始前的源代码、工具、测试与策略文件 SHA 未变，9 个原日志未变；BSP 分支仍为 `f32267b7a16ce56b4505305fb97f44d4b25584e9`。既有未提交工作保留。没有 C++ 产品变化，因此本轮不重新构建或部署 DLL。

一次[独立最终审查](evidence/c02-outer-2026-10-25/final-review.zh-CN.md)无 Critical/Important。暂留一个不影响本轮输入的 minor：纯值工具以 truthiness 判断实体，未支持整数 0 作为有效符号实体 ID。实采零指针已解码为 None，fixture 均用非空字符串；扩展该工具时要补这一边界。未提交混合工作区，执行 ledger 和基线保留。

本轮不提升 C02/M2/C04 的完整验收状态。进一步缺口是消费者/ownership 运行接线、TraceEntity 与实体过滤、完整几何类别、真实 ground/position 阳性、模型持有期间换图/关门及玩家代理反馈。

## 6. 下一步：落在消费者边界，不再重复内层统计

建议下一批做 **双域消费者适配器的只读候选**，具体输入/输出已可界定：

1. 先用 REA 补足双域位置 helper 的入口/返回 ABI 与已知查询调用关系，然后挂在其外层采集完整调用：输入 hull/mask、实际输出 trace、返回 handle、第二次 mask provider 值，以及 command/execution 身份。计算“原判据 / 官方判据”两份结果，第一版只记录，原返回原样保留。不要全局清 contents。
2. ground 同时捕获 full-hull 输入 trace、restore bool、各象限、helper 输出及实际 ground 结果。把 BBox→后置 TraceEntity 的需求作为独立结果字段，缺实际能力时明确 unsupported。继续映射辅助 hull/服务器循环调用者，不能把全部 trace 无差别接到 `_With`。
3. 为新门环境状态设计显式的 owner、readiness、generation 与移动作用域。离线合同作为一致性检查，接线以 simulator acquire/release/transfer 为依据，不能用距离门面阈值替代 owner。出口实体阻挡仍是首版要求；实体自身穿越仍按后续扩展处理。
4. 候选完成静态 ABI 核对、构建及离线验证后，再提供一次有目标的游戏测试：远端静态障碍实际获选、ground 支撑、占位重叠/退出，以及持有模型时换图/关门。提供版本身份、完整分号命令和逐步预期后才请用户进入游戏。涉及真实回写前，必须先满足相应 consumer 完整性门槛；C04 继续独立验证。

**现在无需进游戏。** 本轮没有新游戏候选，重复上一轮采集无法提供新增消费者字段。下一批交付目标是可观测的适配入口与可实测候选，而非继续无目标增加同类样本。
