# C02：原生离线重放与官方结果契约

日期：2026-10-24。分支：`codex/portal-official-mechanism`。承接 [C02 第二轮](c02-round2-analysis.zh-CN.md)及[本轮计划](../../superpowers/plans/2026-10-24-c02-offline-replay-and-contract.zh-CN.md)。

**本轮把实际原生输出、冻结引擎边界规则和官方最终结果选择拆开验证：6,546 次原生查询完整重现；brush118 的区间判据得到 L4D2 汇编支持；官方选择/字段规则已有可执行固定例。尚未构造正式门洞环境，不能据此接管玩家碰撞，M2 总门槛仍未通过。**

产品源码、当前部署 DLL 和 BSP 分支均保留。本轮新增研究工具、固定例和证据，没有启动/注入游戏、改原 BSP、启用玩家代理或部署新 DLL。此刻不需要玩家重复实测。

## 1. 独立原生重放结果

[输入准备/校验器](../../../tools/portal_c02_replay.py)读取原 schema2 及配套 C03 日志，重新验证身份、采样序列、几何、逐模型次序和原始 Ray/mask。生成数值 header 使用原始 float words；中心从日志九位有效数字恢复为 float32。轴指针非空的 Ray 不可重放。

[独立 x86 程序](evidence/collision_capture_replay.cpp)只加载已固定哈希的 vphysics/tier0/vstdlib，核对接口槽2/14/16/36、CPhysCollide wrapper 和模块实际路径。engine.dll 只核对磁盘身份，不执行；没有连接游戏。每个模型使用记录的 nativePlanes、中心、merge=.01，每次查询复制完整 Ray80、mask，并保留完整 trace84。

| 项目 | 结果 |
| --- | --- |
| 两份查询样本 | 346 + 355 = **701** |
| 自有模型 | 7 + 12 = **19**，创建/销毁平衡 |
| 逐模型原生调用 | 2,334 + 4,212 = **6,546** |
| 与实测逐模型 trace84 比较 | **6,546/6,546 逐字节一致**，未扩大容差 |
| Ray80 / 输出护栏 | 全部保持 |
| 诊断归约与记录 world trace | world 命中274，local命中277，原15条主差异仍在 |
| FP 状态 | 本进程 control=589855、MXCSR=8096；游戏采集没有保存该状态 |

这证明现有几何/Ray/mask 足以在这个冻结版本的独立进程重现这些 native 输出。**它不证明原 BSP 与 native 语义等价，也不证明所有浮点环境都相同。** 此次 surface.name 等指针字节恰好一致仍不能赋予它们跨进程、跨帧身份。

证据：[原生逐条输出](evidence/c02-offline-2026-10-24/native-replay.jsonl)、[完整比较](evidence/c02-offline-2026-10-24/native-comparison.json)、[载入与输入/源码/程序哈希](evidence/c02-offline-2026-10-24/native-receipt.json)、[七个固定样本](evidence/c02-offline-2026-10-24/findings.json)。`findings.json` 中 world/original 来自游戏记录，local 来自本次执行，二者来源不同。原始日志 SHA 保存在 sources 中。

重放初次把模块的 `CDynamicFunction` 输出混入 stdout，严格 JSON 解析按预期拒绝；随后将研究 JSON 写入独立文件，模块 stdout/stderr 单独保留。没有通过忽略未知行让失败变成功。

## 2. 三类差异现在能说明什么

| 类别 | 新证据 | 仍不成立的结论 |
| --- | --- | --- |
| 12条墙/地近零法线选择 | 原生重放一致；冻结 engine 同分不覆盖；list/full 使用不同遍历入口 | 未记录引擎实际 brush 访问顺序，不能说已逐条还原排序，更不能固定“地板优先” |
| 两条临界终点 | 两次 native 都稳定命中，记录 world 均 miss；差异虽小但命中语义不同 | 没有完整核对优化 box/树裁剪，不能仅因找到epsilon就宣布根因解决 |
| brush118 顶边 | server seq15583 原生稳定 fraction≈.389677644；冻结 engine 对 enter≥leave 拒绝，参考数据 .389677584≥.384720534；client seq15603 使用不同delta，区间有效且native/world同为≈.423713982 | 不是相同输入在客户端/服务端随机不同，也不是实际调用 engine 函数的离线回放；尚未实现官方分组门洞模型 |

目标引擎一般 hull 使用 `epsilon=.03125`，接受条件严格为 `enter < leave && enter < trace.fraction`；plane/surface/contents 来自 leadside/brush。slot5 与 slot8 的 world-only 早退分别核对；这里排除了静态道具参与 world 对照，不能用 NPC/prop 解释这些 world 差异。

完整地址、汇编、静态限制和六条 REA Evidence 见 [冻结引擎报告](c02-frozen-engine-rea.zh-CN.md)。REA 已导出、保存快照并关闭。默认导入未识别函数，首次默认证据导出失败的缺口也已记录；本轮成功结论基于后来目标绑定 seed 会话，不引用丢失的默认记录。

## 3. 官方结果契约已固定为可执行例

[纯值契约](../../../tools/portal_trace_contract.py)与[测试](../../../tests/test_portal_trace_contract.py)对应本地官方源码 [UTIL_Portal_TraceRay](../../../Reference%20Code/portal-sdk-2013/src/game/shared/portal/portal_util_shared.cpp) 和 [TracePlayerBBoxForGround2](../../../Reference%20Code/portal-sdk-2013/src/game/shared/portal/portal_gamemovement.cpp)。它消费“已经查询、已经转换到当前坐标系”的候选；不负责生成碰撞几何或运行引擎。

规则如下：

1. **内层 world 顺序**为 local world → tube → local wall → remote world。后续只在严格更小 fraction 时替换；tube 的 startsolid 结果排除。remote 条件包含 linked、holy wall、RayIsInPortalHole，不能无条件把出口所有几何叠加。
2. **brush 元数据**在这一层恢复 portal backbrush 的 surface、contents、entity；plane normal/dist 保持胜出 trace。随后普通实体按过滤结果比较，再比较 local/remote clipped props；props 胜出时使用自身元数据。world-only、entities-only、静态道具过滤和局部碰撞存在性分别处理。
3. **外层 RealTrace**并非无条件取最近值：在非force且RealTrace不startsolid、PortalTrace.fraction≤RealTrace.fraction时返回RealTrace；否则使用PortalTrace。命中时只将contents/surface从RealTrace覆盖回来，entity/plane/solid flags仍来自胜出结果。point ray跨门条件也列入固定例，但子弹穿门不因此进入产品范围。
4. **force属于移动作用域**：官方 `ProcessMovement` 约141–152行从 `m_hPortalEnvironment` 设置 allow/force，执行 PlayerMove/FinishMove 后归零。本纯值模型返回调用后flag，不模拟整个移动周期；L4D2实现不能把它做成没有作用域的永久全局开关。
5. **ground四象限**按 `--, ++, -+, +-`，以entity存在且normal.z≥.7决定支持；保留原完整hull的fraction/endpos，其他字段来自选中象限；全失败时保留最后一象限其他字段。测试覆盖四种成功位置、陡面、缺entity、全miss，未擅加原函数没有的fraction/solid判据。
6. 空候选分支保留源码 `m_Start - m_StartOffset` 的写法；负fraction的元数据恢复也原样记录。这些是源码行为模型，不是替L4D2正式接口背书。

因此后续不能用“找最小fraction，再填一个world entity”代替官方结果合同。当前逐brush nearest/any-solid仅作诊断；与官方按用途分组的compound模型是不同层。

未实现：空间划分/候选枚举、生成与裁剪分组碰撞体、hull/远端模型变换、表面缓存的实际所有权、entity真实指针适配、force作用域接线、引擎回写与玩家物理代理。普通实体候选的纯值顺序不代表出口感染者阻挡已运行证明。

## 4. 重叠与输入历史不被隐去

既有[合成原生探针复跑](evidence/c02-offline-2026-10-24/native-overlap-regression.txt)仍为122次查询、101次创建/释放平衡。其内部起点→外部终点得到startsolid=1/allsolid=1，而独立终点占位检查为空；原生契约通过仍保留数学反例。纯值契约拷贝胜出trace时不清理allsolid。本轮701条真实样本没有补出游戏初始重叠阳性，合成例不能替代这一缺口。

起跳cmd4196的oldButtons分歧与下一命令重新对齐，继续按[第二轮输入历史证据](c02-round2-analysis.zh-CN.md)跟踪。下一次最小观测应在双域同一cmd记录：输入命令按钮、ProcessMovement入口的当前/历史按钮、跳跃分支消费的当前/历史按钮和本次执行/预测编号；先用REA确认字段来源和写入链，再决定采集点。不依据相邻命令推断所有权，不在本轮修补速度或按钮。

## 5. 验证与复现

- Python全套当前 **70项通过**；本轮新增15项。导出/比较测试拒绝坏配对、坏几何、旧schema、漏行/重复/乱序/错模型、guard失败、balance失败、坏trace；一个ULP变化也保留完整差异。缺数据不会产出“通过”。
- 原生重放exit0，原生合成回归exit0；guard对齐引起的既有类型padding编译告警已确认是尾部填充，紧邻trace84的偏移有static_assert与运行护栏双检。
- REA六条分析、完整导出/关闭；不将静态推导记为运行证明。
- 产品冻结输入清单与BSP ref复验结果见同目录 `verification.json`；只新增研究工具，所以未重复构建或部署产品DLL。
- [最终独立审查](evidence/c02-offline-2026-10-24/final-review.md)没有阻塞项；两项非阻塞整理项保留：REA seed的LF文本digest与CRLF文件SHA口径说明，以及ground浮点边界固定例补强。当前比较实现与官方无后缀`0.7`一致，不改成`.7f`。

在仓库根运行以下开发机命令（不在游戏控制台运行）：

```powershell
& 'docs/research/portal-official-rebuild/evidence/run-c02-capture-replay.ps1' -GameBin 'J:\Games\Left 4 Dead 2 v2.2.4.3\bin';
C:\Python314\python.exe docs/research/portal-official-rebuild/evidence/collect_c02_offline_results.py;
C:\Python314\python.exe -m unittest discover -s tests -p 'test_*.py';
```

输入仍需保留 `TestLog/官方原理复刻测试/C02/2/` 两组原文件；生成header/bundle/exe保存在该计划的 `.superpowers/sdd/.../native/`。SHA清单不是源码或目标DLL的替代品。

## 6. 下一阶段入手点

**建议接下来做“官方分组门洞环境的离线最小样本”，再做只读游戏对照。** 现有数据已能复现，继续重复自然走动采集的收益较小。

1. 先承接官方 `PortalSimulation` 的分组/裁剪职责，分别持有 local world、local wall、tube、remote transformed world；第一组固定平墙双门，随后覆盖地面↔墙、天花板和斜角。原BSP保持完整，全部几何为自有模型。追踪source brush/plane/表面来源，缺失数据必须报unavailable。
2. 将本轮纯值选择/字段合同接到这些实际模型输出，验证门中心空通道、边框阻挡、停在门中/退回、出口实体/几何阻挡的候选规则，以及ground/position初始重叠→离开。先隔离三类边界反例，不以清空allsolid或扩大容差获得通过。实际NPC候选/过滤接口仍需独立验证。
3. 这些离线门槛成立后，再准备双域只读shadow候选及针对性实测：真正有支持面的四象限、零长度占位和重叠、辅助hull/StepMove、出口候选空间；记录原返回、官方组合候选和最终字段来源。届时才给用户明确场景、分阶段指令（全部带分号）及预期结果。当前无新DLL需要测试。
4. C04继续保留：有效替代碰撞与合法参与者过滤同时成立后，再验证代理启用/释放、接触刷新和下一物理步是否拉回；不能由19次局部模型销毁或122次合成查询代替。

第一项产品验收不变：**原 BSP 不动，玩家能在门洞中停住和退回，并受出口侧几何/实体正确约束，同时保留 L4D2 运动参数。**
