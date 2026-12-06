# C02 双域位置检查与地面检测：只读适配候选

2026-10-25，`codex/portal-official-mechanism`。承接 [外层消费者结论](c02-outer-consumers.zh-CN.md) §6。本页交付状态以文末记录为准。

## 目的和边界

本轮把采集边界从内部 trace 向外扩到实际 Position、Ground、SolidMask 调用，记录原函数返回与调用树，再将既有官方分组结果按 invocation ID 对照。所有原函数仅调用一次，返回值、原 trace、参数和运动状态原样保留。没有创建玩家代理、写回候选或修改 BSP，C04 独立。

这仍不证明玩家可以停在门洞里。Ownership/readiness、BBox 后置 TraceEntity、实体过滤、完整几何类别和实际接地副作用尚未接管。稀疏分组只是条件化候选：如果原地面查询提前找到支持，而候选需要继续查未执行的象限，分析器必须报告 `unobserved-next-quadrant`，不能补造结果。

## ABI 证据

来源为本机冻结模块的 REA/Ghidra，原始 Evidence 在 [c02-consumer-2026-10-25](evidence/c02-consumer-2026-10-25)。静态 VA 的 image base 为 `0x10000000`；下面列 RVA。

| 边界 | server / client | x86 合同 |
| --- | --- | --- |
| Position | `f57b0` / `ff5d0`，movement slot61 | ECX=this；栈为隐藏返回 buffer、position、ignore、trace，共四个 word；两条返回都写 buffer、EAX=buffer、ret 0x10 |
| Ground | `f50b0` / `100f30` | cdecl，11 个 word：list/start/end/mins/maxs/mask/filter/trace/minNormalZ/restore/counter；裸 ret，由调用方清栈 |
| SolidMask | `2d20f0` / `276670`，slot17 | ECX=this；两个栈 word，返回 EAX，ret 8。保留原始 word，不额外调用 provider |
| movement vtable | `68d66c` / `5bdb44` | 安装前同时核验对象实际表、slot61/17、模块 SHA 与各入口 16 字节 |
| movement trace counter | `+7d0` / `+74c` | Position 对此字段递增；Ground 根据实际传入 counter 的地址匹配捕获绑定的 movement 对象。是否覆盖实际 Ground 调用仍需实测 |

Ground 的第一次、第二次支持检查使用传入阈值；第三次使用字面 double 0.7；最后一次直接进入公共尾部。restore 的低 byte 非零时，只恢复输入 trace 的 fraction/endpos。输入原始 word 同时保留，转发时不归一化参数。

两端 Position 都先查询 mask，执行 engine trace，再调用一次 mask provider，用后一次值检查 contents/entity 并返回实体 handle 或 `ffffffff`。普通判据不要求 startsolid。这次将第二次 mask 单独记录，解决上一阶段只能拿查询 mask 代替的证据缺口。

Seed 仅提供已知入口，名称和原型由指令核对。首个客户端分析成功配置为仅关闭 `Decompiler Switch Analysis`；后续绑定分析另关闭 `Stack`，均为目标专用独立 REA 进程，不改全局注册。JDK 线程诊断只针对 REA JVM，分别观察到 StackVariableAnalyzer 与 OperandReferenceAnalyzer 工作，不能据此宣称某个分析器必然死锁或所有超时已修复。

## 采集协议和实现

复用 C03 recorder，旧 kind 0–13 不变，新增 14 Position、15 Ground、16 SolidMask。仅 `portal_consumer_probe` 显式启用新事件和 schema `c03-movement-3`；原 movement/query/group 命令保留 schema2。停用时新 detour 直接透传，避免无效 ContextGuard 截断旧调用链。

事件必须属于当前本地玩家命令、当前运行域及绑定 movement 对象；Ground 的 counter 不匹配时不采集该子树。每次预测重跑保留独立 root/seq，不按相同 command 合并。停止、换图、门位变化、容量或异常沿用原保存机制，未完成 scope 留作 incomplete。

事件 data 使用原有 80 words：

| kind | 字段 |
| --- | --- |
| Position | 0–2 position；3 ignore；4 trace 指针；5 返回 buffer；6 EAX 指针；7 返回 handle；29–49 最终 trace84；result=EAX |
| SolidMask | 0/1 两个实际参数；result=实际 mask；caller 区分查询前与判定前调用 |
| Ground | 0–11 start/end/mins/maxs；12 mask；13 filter；14 list；15 minNormalZ；16 restore 低 byte；17 counter 指针；18/19 counter 前后；20–40 输入 trace84；41–61 输出 trace84；62/63 本地玩家 ground handle 前后；64 restore 原始 word |

Position valid bits 为 position=0、handle=1、trace=3。Ground valid bits 为四个向量=0–3、counter 前后=4/5、trace 前后=6/7、ground handle 前后=8/9。Mask 参数和值均为函数直接传入/返回，complete 才可使用。

Ground 边界内的 ground handle 不代表 CategorizePosition 最终设置了地面。实际移动阶段前后 handle 继续由父 movement snapshot 记录。完整 SetGroundEntity、触碰通知和代理反馈不在本轮结论中。

离线入口：

```powershell
python tools/analyze_portal_consumer_probe.py <movement.jsonl> --groups <movement.groups.jsonl> --output <analysis.json>
```

先严格验证 C03 身份、调用时序、丢失和载荷，再核验调用点、第二 mask、返回 buffer/handle 判据、1–4 个地面象限和恢复规则。分组文件另经现有严格校验后才按 seq 连接；候选结果标 `conditional` 或 `partial`，从不设置 replacementApproved。缺候选单列候选缺口；配套分组出现故障、跳过或覆盖问题时，所有候选均降为 partial，顶层 quality 为 partial、CLI exit 3，具体原因进入候选 gaps。`originalQuality` 单独保留原函数观测质量。

当前保守边界：restore 低 byte 只接受 0/1；若原生实际传入其他非零 byte，包装仍原样转发，但分析器降为 partial。该低风险校验限制已记录在[最终审查](evidence/c02-consumer-2026-10-25/final-review.zh-CN.md)，不能将它误判为运动故障。

## 实测步骤（候选部署确认后执行）

沿用本地单人、主菜单注入、god 1、现有 HDR 规避。此次无需可推动道具；C04 不同时采集。

初始化：

```text
sv_cheats 1; god 1; director_stop; portal_bsp_phase1 0; portal_physics_probe stop; portal_movement_probe stop; portal_bsp_status; portal_consumer_probe status; portal_log_flush;
```

预期 BSP 关闭、modified=0，capture active=0 pending=0。两门完全展开后再开始。遇 refused 保存主日志并停止，不启用 BSP 修改绕过。

1. **墙面 Position**：蓝门放普通平整 BSP 墙面，底部贴地；橙门放开阔墙面。靠近蓝门后开始，约 8–12 秒前进顶墙、后退、左右贴边、蹲起和原地跳一次。

```text
portal_consumer_probe start blue;
```

预期首次出现 `[PortalConsumerProbe] installed`，随后 movement `started schema=3 consumers=1` 与 group started。玩家仍被原墙阻挡。保存：

```text
portal_consumer_probe status; portal_consumer_probe stop; portal_consumer_probe status; portal_log_flush;
```

2. **地面 Ground**：停止后，把蓝门放在地面靠近台阶/斜坡/边缘的合适平面，橙门前方尽量有一块 BSP 墙或柱。重新 start blue，在门附近跨台阶边缘、斜坡小幅走动并跳落，8–12 秒后用相同停止块保存。普通平地可能只走 full hull，不保证触发 Ground 象限；是否覆盖由日志判断，不要求你反复试到出现某个数字。

3. **生命周期**：开始一段后重放一扇门，预期自动保存 `portal-pair-changed`；门重新展开后 start orange，短暂移动后 stop。若方便，再在 active 时正常换图，旧图应保存，进入新地图并放门后可重新 start。无需本轮重复 C04。

原墙/地面仍阻挡、运动无异常、两份 JSONL 保存、模型创建释放平衡、errors=0 是本轮期望。内部 Position/Ground 是否双域覆盖及候选阳性由分析器判定，不从画面宣称已穿越。30 秒自动保存后再 stop 显示 idle 正常；capacity 保存保留数据但判 partial。明显卡顿/抖动、crash、原阻挡消失或 restartRequired=1 时结束并交回日志。

将普通 `.jsonl`、同名 `.groups.jsonl`、`portal_l4d2_traversal.log` 放入 `TestLog\官方原理复刻测试\C02\消费者\1\`；注明地图、门朝向、出口 BSP 障碍、动作和停止方式。

## 交付记录

2026-10-25 13:25（UTC+8）已部署到 `J:\Games\Left 4 Dead 2 v2.2.4.3`；部署前确认游戏未运行，未启动或注入游戏。构建号 **`pe-6ADD8BD1`**，Debug x86，DLL 1,412,608 bytes，SHA256 `f4e4be6d23b5f4777c8a40d251ed0f0a3a9f9afd67663d3bad5eb79955733fd5`。DLL/PDB/Launcher 三份目标文件与候选哈希一致。见[部署回执](evidence/c02-consumer-2026-10-25/deployment-current.json)。

六处入口指纹核对通过；REA 会话均已完成并关闭。130 项 Python 回归、x86 ABI 转发与 recorder 两个套件通过；Debug x86 DLL/Launcher 构建成功（保留既有 C4355/LNK4075 警告）。一次独立审查发现的配套日志质量门控问题已 RED→GREEN 修正，见[审查记录](evidence/c02-consumer-2026-10-25/final-review.zh-CN.md)。

继续保留 `codex/portal-official-mechanism` 工作区，没有混入提交或清理既有资产；BSP 分支 ref 未变，九份官方分组首轮原始日志哈希未变。候选封存于 `.superpowers/artifacts/c02-consumer-2026-10-25/`，含源文件哈希 manifest。

**首次采集已分析，见[首轮报告](c02-consumer-round1-analysis.zh-CN.md)。** 墙面包的双域消费者 clear 路径通过记录校验；后续模型准备失败并进入 restartRequired，重试未成功。当前先推进失败诊断，不重复上述完整三组。静态指令、转发 harness 和单个成功包不能代替全面稳定性、支撑/占位/出口约束验收；C02/M2/C04 总门槛不提升。
