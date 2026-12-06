# C02 消费者模型准备诊断候选

> **2026-12-06 状态：旧定向实测暂停。** 以下候选身份、实现说明和操作步骤保留为历史证据；当前不要求继续采集或重新部署。后续由[源码指导的新计划](../../superpowers/plans/2026-12-06-portal-source-guided-rebuild.zh-CN.md)重评其必要性。原始准备失败仍未解决，若复用同一 native 构建路径，不得跳过失败定位、所有权核验及 poisoned/restart 防护。

2026-10-25，`codex/portal-official-mechanism`。承接[消费者第一轮分析](c02-consumer-round1-analysis.zh-CN.md)与[执行计划](../../superpowers/plans/2026-10-25-c02-preparation-diagnostics.zh-CN.md)。本版修复启动拒绝的可观察性并补全故障证据；尚未复现、更未修复首轮真实 native 构建失败。不提升 C02/M2/C04 验收状态。

## 实现边界

- 每次启动检查 active、pending、poisoned、生命周期及入口门。poisoned 优先明确提示 `native-poisoned; restart game before retry`，重复 start 继续拒绝，不调用 native、不解除保护。
- 收集完五组模型后，在首次 native Build 之前保存完整输入，关闭文件并计算 SHA256；保存或校验失败则拒绝启动。构建前失败原因保留为 geometry/input-write 等，不冒充 native 失败。
- Native 首次失败单独保留 stage、reason、group、piece、已创建凸体数、异常码、返回值和 vtable 检查结果。阶段区分 precheck / create-convex / compile-model / validate-model；随后每个模型的 release-model 结果另记，不覆盖首次错误。
- 不增加 native 清理调用，不尝试释放所有权未知的凸体/模型，不读取失配对象的新字段。已验证的 ABI、原始 BSP、trace/movement 输出均不改变。现有成功采集 schema 保持原样。
- ready 回执也须成功保存才允许进入 capture；回执保存失败时清理已知模型并明确拒绝。硬崩溃可能只留下预先保存的输入，不能伪造完整失败回执。

## 独立诊断协议

文件位于加载 DLL 的同一目录，前缀 `portal_group_preparation_`。UTC 毫秒、进程 ID、系统 tick 和进程内 attempt 构成文件名，不复用已有路径：

- `*.input.jsonl`：schema `c02-group-preparation-1`，build、四模块 SHA、地图 generation、thread、两门 render/collision frames、五组原始 pieces 和模型 pose。原始浮点 mesh 按已有 word 编码保存，不根据点/法线重建。
- `*.receipt.json`：关联 input 文件名、SHA、attempt/build/generation；包含 ready、首次错误、每个模型清理结果、created/destroyed/errors、保留指针、restartRequired。两份均明确 `captureStarted=false`；ready 只表示准备完成，真正开采仍以 movement/group `started` 为准。

分析入口：

```powershell
python tools/analyze_portal_group_preparation.py <input.jsonl> <receipt.json> --output <analysis.json>
```

退出码：0 为完整 ready 准备回执；3 为完整失败诊断；2 为缺失、截断、SHA/身份或生命周期不一致。`quality=complete` 只评价证据完整性。非法 native 输入本身也必须保留：解析器检查编码并另报 `geometryIssues`，不把失败输入误当安全重放输入；ready 回执仍执行严格几何检查。模型指针只用于库存关联，不供后续进程解引用。

## 首轮反例缺口与下一步

首轮三份原始文件只有一次成功包及其几何；第二次失败没有完整输入。主日志门点/法线不能恢复当时裁切的网格、piece 顺序与构建阶段。本轮有界检查未在工程或游戏松散地图文件中找到 `ssv1.bsp`；即便地图位于 VPK，也不能将重新推导的网格宣称为当时输入。因此按计划交付专门诊断版，不假造精确反例。

本轮新增代码仅记录既有验证边界的结果，未作新的二进制布局/所有权推断；复用既有 REA 证据。收到精确故障快照后，先核验 SHA、firstFailure 和 cleanup，再决定独立进程重放以及需要 REA 分析的具体 native 路径。所有权未核清前维持重启要求。

准备故障查清后，再补 Ground 支撑提前退出、Position 重叠/有效 handle、remote 最终获选，以及 ownership/readiness、TraceEntity。C04 玩家代理生命周期保持独立。

## 定向实测（历史步骤，已暂停）

完全退出旧游戏进程后，按现有 launcher 流程从主菜单注入。仍使用本地单人、原地图、god 和现有 HDR 规避。初始化：

```text
sv_cheats 1; god 1; director_stop; portal_bsp_phase1 0; portal_physics_probe stop; portal_movement_probe stop; portal_bsp_status; portal_consumer_probe status; portal_log_flush;
```

预期 BSP 未修改、采集 idle。先直接布置上次“地面组”所用门位，待两门完全展开后执行一次：

```text
portal_consumer_probe start blue; portal_consumer_probe status; portal_log_flush;
```

两种有效结果：

1. **成功**：准备日志含 input/receipt 路径，随后出现 movement `started schema=3 consumers=1` 与 group `started`。只需附近走动 5–10 秒后停止；仍被原地图阻挡是预期。
2. **拒绝**：日志显示 reason/group/stage/piece/exception、restartRequired、inputSaved/receiptSaved。若 `restartRequired=1`，只重复一次 start 验证明确重启提示，然后结束本轮；不要反复重试。

成功时保存：

```text
portal_consumer_probe stop; portal_consumer_probe status; portal_log_flush;
```

首次拒绝且 restartRequired=1 时检查重试反馈：

```text
portal_consumer_probe start blue; portal_consumer_probe status; portal_log_flush;
```

预期立即 `refused: native-poisoned; restart game before retry`，没有新 started，也不再调用 native。若首次拒绝是两门未展开/geometry/input-write 等其他原因，不按 native 故障解释；交回日志即可。

若直接地面组成功，可在同一进程仅补一次上次的顺序：墙面组短暂 start/stop，再恢复原地面组 start/stop，以区分门位与前一次生命周期的影响；无需全套动作。任何异常卡顿、崩溃或原阻挡消失即停止。

将此次新产生的 `portal_group_preparation_*.input.jsonl`、对应 `*.receipt.json`、主日志 `portal_l4d2_traversal.log`、如有的 movement 与 `.groups.jsonl` 一起放入 `TestLog\官方原理复刻测试\C02\消费者\2\`。即使缺回执，也保留输入和主日志。注明直接地面组还是“墙→地”顺序；不需要测试可推动物体或同时跑 C04。

## 验证与交付

2026-10-25 21:54（UTC+8）部署完成，构建 **`pe-6ADE08CC`**，Debug x86，DLL 1,424,896 bytes、SHA256 `7882ed717b6c29cf0a3dfe8ddaa6a7516d624a52cad54c33b1be06f798c92cee`。部署前确认游戏未运行；DLL/PDB/Launcher 目标哈希全部一致，未启动游戏。见[部署回执](evidence/c02-preparation-2026-10-25/deployment-current.json)、[源文件与产物清单](evidence/c02-preparation-2026-10-25/manifest.json)。

140 项 Python 回归、x86 consumer ABI、movement recorder、group 几何/生命周期、准备故障注入均通过。实际 C++ 序列化文件由 Python 校验为完整失败证据（预期 exit 3）；既有冻结 native 成功 harness 63 个模型创建/释放平衡、1,099 次查询通过。一次独立审查的分析器库存一致性问题已通过四条 RED→GREEN 测试修正，无延期 Minor，见[最终审查](evidence/c02-preparation-2026-10-25/final-review.zh-CN.md)。

首次受限构建遇到既有 MSVC PDB 服务 C1902，使用正常本机权限后完整构建成功；保留既有 C4355/LNK4075 警告。没有绕过 native 保护、改变调用约定或恢复 BSP 修改。

349 项既有代码/测试/策略基线仅七个本轮预期文件变化，无缺失；三份消费者首轮原始日志哈希未变。BSP ref 仍为 `f32267b7a16ce56b4505305fb97f44d4b25584e9`。保留所有脏成果和本轮台账，未混合提交。现在需要上述定向实测；历史构建根因仍待新证据。
