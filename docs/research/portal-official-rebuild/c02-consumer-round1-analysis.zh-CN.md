# C02 消费者第一轮：调用链通过，后续模型准备失败

2026-10-25；分支 `codex/portal-official-mechanism`。输入为 `TestLog/官方原理复刻测试/C02/消费者/1/`，三份原始文件只读。构建 `pe-6ADD8BD1`，地图 `maps/ssv1.bsp`。

## 结论

本轮只有墙面组的一份有效配套采集。地面组首次 start 被拒绝后，后续重试**没有启动成功**；失效保存组也没有进入 active 状态。本轮不能算三个场景均完成。

有效包证明了双域 Position/Ground/mask 消费者边界在本次运行中的接入和记录，原始合同严格校验通过。尚无真实支撑象限、position 重叠或远端最终获选阳性；也没有证明实际碰撞替换。下一阶段先解决模型准备故障的可诊断性与重试反馈，再补有区分力的采集。当前无需重复进游戏。

复算入口：[collector](evidence/collect_c02_consumer_round1.py)；[统计与原始文件 SHA](evidence/c02-consumer-round1/summary.json)、[消费者分析](evidence/c02-consumer-round1/consumer-analysis.json)、[分组详细分析](evidence/c02-consumer-round1/group-analysis.json)。

```powershell
python docs/research/portal-official-rebuild/evidence/collect_c02_consumer_round1.py
```

## 1. refused 与重试时序

下表行号对应原始 `portal_l4d2_traversal.log`：

| 行 | 记录 | 判定 |
| --- | --- | --- |
| 2650–2654 | starting → prepared 5 models → group started → movement started schema=3 consumers=1 epoch=1 | 墙面组成功启动 |
| 3036–3041 | active=1；console 保存 29,544 events 和 477 group records；5/5 模型释放；errors=0；随后 active=0 | 墙面组正常手动结束 |
| 4270–4271 | starting；`preparation incomplete created=1 destroyed=0 errors=1 restartRequired=1` | 后续门位的模型准备失败；尚未开始新 epoch |
| 4397 | 再次 starting，后面无 prepared/started | 重试没有成功，缺少拒绝说明 |
| 4717–4721 | active=0 pending=0 samples=0；restartRequired=1；stop 为 idle | 没有新采集，显示的旧 events=29544 不是新数据 |
| 5047、5210–5214 | 又一次 starting，仍 active=0/restartRequired=1/idle | 后续测试也没有进入采集 |

共四次 start 尝试，仅第一次成功。没有第二份 JSONL 与日志时序一致，不是已经采到却漏保存。

### 已定位到的实现路径

1. [PortalGroupProbe.cpp:200](../../../src/Portal/PortalGroupProbe.cpp#L200) 的 `Prepare` 进入 `PrepareModels`，按组构建自有碰撞模型。
2. [PortalGroupNative.cpp:42](../../../src/Portal/PortalGroupNative.cpp#L42) 的 `Adapter::Build` 在 `BuildNative` 失败时设置 `poisoned=true`；其前置参数检查也可能先返回 false，但不会自行置 poisoned。本阶段还没有执行采集查询。
3. `Prepare` 失败后调用 Release；`Adapter::Release` 遇 poisoned 会直接拒绝释放，实际 native Destroy 异常也会置 poisoned。因此 **errors=1 是当前失败清理计数，不能读成“只发生一次构建错误”，也不能只据末态证明原生构建一定是首次异常**。至少一个此前成功创建的模型未获确认释放；中途凸体/失败返回模型的数量和所有权没有保存，不能声称创建/销毁平衡。
4. 再次 start 时，`Prepare` 的入口条件含 `g_native.poisoned`，直接 `return false`，没有日志；外层先打印 starting，产生了“没有再报错似乎就成功”的误导。

因此可明确诊断“准备/失败清理过程进入故障锁定，后续重试静默拒绝”。优先调查原生 BuildNative 失败导致清理被保守拦截，也必须保留“构建前置检查拒绝后，实际 Release 异常”的候选路径。**不能从现有日志进一步选定 Create/Compile 返回 null、调用异常或返回检查等具体根因**。失败路径没有保存组名、piece、异常码或完整几何，不能猜根因后直接修数值阈值或放宽类型检查。下一版必须分别记录首次准备失败与清理结果，避免后一个错误覆盖前一个。

此前墙面包已经保存完毕，排除 active/pending 占用；失败日志不是“门未展开”或“背墙表面不可用”分支。实际错误仍需精确阶段证据。

拒绝前最后记录的蓝门/橙门表面法线均为 `(-1,0,0)`，蓝门点 `(291.969,-178.625,-65.969)`，橙门点 `(623.969,-1140.656,-65.969)`（主日志 4115/3938）。这记录的是失败前最后门位，不能仅因测试名称为“地面组”就归因于地面门角度；这些点/法线也不足以替代完整失败网格快照。

## 2. 有效包取得的证据

有效采集跨度约 23.965 秒，手动 console 保存，29,544 条事件全部完整；dropped/contention/incomplete 均为 0。consumer、C03 和配套 group 校验均 complete，消费者 CLI exit 0；这只表示已记录数据符合当前合同，不代表所有验收场景齐备。

| 项目 | server | client | 本轮结论 |
| --- | ---: | ---: | --- |
| ProcessMovement | 722 | 722 | 722 对共同 cmd/tick，前后 origin/velocity 均一致 |
| BBox → 唯一列表查询 | 1,822 | 1,822 | 无缺失、多重或 fallback；direct 本包未触发 |
| Position | 26 | 1 | 两次实际 mask 均为 `0x02014a0b`，返回 buffer/handle 与 contents/entity 判据一致 |
| Ground helper | 122 | 122 | owner counter 地址、调用点、mask/filter、query count、restore 输出校验通过 |
| Ground 象限查询 | 488 | 488 | 每次四象限全执行，全部 clear；restore raw word 均为 1 |
| 分组真实样本 | 255 | 200 | 合计 455，加 22 条构造诊断 |

Position 原始 27 条全部 clear，返回 handle 全为 `ffffffff`，没有重叠/阻挡返回阳性。客户端只有一条，不能称为充分覆盖。

Ground 输入 full-hull、四象限原始结果全部 clear，helper 内 ground handle 始终 invalid。244 次中有 32 次得到完整的四象限分组候选（每域 16），其余 212 次因稀疏采样缺候选而 partial；这不是 recorder 丢样。32 个条件化候选也全部 clear、normal=(0,0,0)，没有真实支撑阳性。旧分析字段 `supportEntity` 实际只是候选 trace 的实体字段，包含背墙元数据回填的非零 world 指针，**不能单独理解成已接地**。

### 同命令状态与性能边界

722 对命令无重复 invocation，前后位置/速度/stepHeight 一致。39 对 buttons/oldButtons 有 IN_JUMP 位差异，本包没有相应运动分歧；保留为既有输入历史观察，不据此宣布预测完全等价。

559 对原始 ground handle 是 server `04a3c000`、client `0023c000`；其余 163 对均 invalid。按项目现有 SDK 的 entry mask `0xfff`，两个非空值均指向 entry 0，serial 不同。不得把跨域完整 handle 不同直接判为接地对象不同，也不声称两个域的句柄字节相同。

分组查询记录内的耗时：455 次真实样本合计 16.327 ms，p95 0.0793 ms，最大 0.1766 ms。它不包含全部 hook/记录器/准备与保存耗时，不能替代整帧性能或主观体验测试。

## 3. 分组与消费者适配结论

455 条原 trace 均未被修改，原始与额外 world 查询输出逐字节相同；200 个共同 cmd/tick/site/语义 Ray 键的双域分组结果一致。2,385 次逐组查询、2,389 项来源复算通过。四份入口/出口背墙表面信息有效；本包五个模型创建/释放平衡，不能覆盖后续失败阶段，也不能替代 C04。

真实分组选择 world=443、wall=2、tube=10、remote=0。remote 有 30 次命中，但其中 20 次更晚、2 次同 fraction、8 次未穿过 hole，未获最终选择。候选与 world 有 48 次几何字段差异，符合这是门环境候选而非要求原 BSP 全字段相等的对照性质；不能直接标为错误或可替换。

25 条有配套的 Position（server 24/client 1）在 **bound-forced 假设**下，再次出现“候选 clear 但回填 contents/entity，L4D2 判阻挡、Portal 判不阻挡”的差异。这次使用实际返回前第二次 mask，增强了上一阶段兼容风险证据。没有把候选写回游戏，所以不是玩家本轮被卡住的记录；touch/cvar、TraceEntity 和 ownership 仍未观测，全部 position 候选保持 partial。

## 4. 下一阶段设计与优先级

推荐按以下顺序推进，执行细节见[实施计划](../../superpowers/plans/2026-10-25-c02-preparation-diagnostics.zh-CN.md)。

1. **先让准备失败可解释、可回放。** 每次 start 必须明确成功或拒绝；poisoned 时说明需重启。模型构建前保存精确输入和门位，失败记录组/片段/阶段/异常或返回检查、已确认所有权清单；失败独立存证，不伪装成正常采集包。不要自动解除 poisoned 或猜测释放半成品。
2. **再查具体构建缺陷。** 优先使用已有验证过的独立原生 harness 复现；如需原生内部原因或所有权证据，使用 REA。当前没有失败网格，先查可否精确还原；若不能，诊断候选准备好后只补一次失败场景，而非重跑三组。以实际反例决定修几何、原生适配还是返回类型校验。
3. **恢复针对性消费者验证。** 本轮双域 owner gate 已有运行证据，不应先放宽。随后采支持象限提前退出、Position 重叠/有效返回及 remote 最终获选；优先按一次 Ground invocation 成组采样，避免无意义地增加原有空查询量。32 个 clear 候选不是接地验收。
4. **继续外层适配合同。** 用实际 mask 对 clear+metadata 反例固定 L4D2 位置返回适配；显式补 ownership/readiness、BBox 后置 TraceEntity、CategorizePosition/SetGroundEntity 的后续消费。此项在前面的故障与证据门槛之后推进，C04 保持独立。

本轮没有修改产品 C++、现有分析器或部署 DLL，仅保存分析和下一阶段计划。无需现在补测；若当前游戏进程仍留在 restartRequired 状态，重复 start 不会恢复，后续测试必须先退出并重启游戏。原 BSP 修改仍不进入方案。
