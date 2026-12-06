# C03 第一轮游戏采集分析

分析日期：2026-10-22（Asia/Hong_Kong）。分支：`codex/portal-official-mechanism`。本轮仅分析日志、读取源码／冻结二进制及保存研究资产；未修改产品代码、未重新部署。BSP 分支保持 `f32267b7a16ce56b4505305fb97f44d4b25584e9`。

**阶段结论：本地服务端命令、客户端预测与玩家 BBox 查询已经关联；双域各自的 BBox→TraceRay 路径也取得了运行证据。但主要引擎列表查询入口没有被当前探针观察，C03 完整查询覆盖仍未闭合。** 这次发现使下一步具体收敛为补 slot8，而不是重新尝试 BSP 挖空或直接接管碰撞。

## 1. 输入身份与采集质量

输入目录：[C03/1](../../../TestLog/官方原理复刻测试/C03/1)。三份文件均已读取：两份 JSONL 与 `portal_l4d2_traversal.log`。构建 ID 均为 `pe-6AD8E120`，与部署候选一致；三个模块 SHA 与冻结 manifest 匹配。原始文件哈希、详细统计、调用示例见 [分析 JSON](evidence/c03-round1-analysis.json)，可用 [采集分析脚本](evidence/collect_c03_round1_analysis.py)重现。

| 项目 | `_1.jsonl` | `_2.jsonl` |
| --- | ---: | ---: |
| 文件 UTC 时间／香港时间 | 10-21 17:31:24／10-22 01:31:24 | 10-21 17:32:01／10-22 01:32:01 |
| 首末事件跨度 | 22.212 秒 | 23.967 秒 |
| 保存原因 | console | console |
| 事件数 | 13,234 | 14,278 |
| 配对 cmd/tick | 670 | 720 |
| dropped / contention / incomplete | 0 / 0 / 0 | 0 / 0 / 0 |
| 解析器质量／退出码 | complete／3 | complete／0 |
| 最低覆盖缺口 | client:movement-engine-chain | 无 |

解析器 complete 表示记录结构、有效读取和已记录调用树完整，**不表示所有查询路径都被挂钩**。退出 0 的现有条件只是“两域各观察到 Process→BBox→TraceRay，加共同 cmd/tick”，并没有要求每一条 BBox 都能解释。因此第二份的 0 不能作为 C03 完整验收。

文本日志第 230、232—233 行明确 `enabled=false carvingActive=false modified=0`，禁用操作 `writesCompleted=0`；第 452／797 行开始，第 673／1059 行成功保存；第 1117 行 `active=0 installed=1 pending=0`，第 1174 行 idle。**本轮两次都是手动停止，不是 30 秒自动停止**；后续 idle 表示没有活动采集，不是采集失败。自动停止路径本轮未覆盖，但不阻塞查询路由分析。

两份共 120,501 次未归属查询被单独计数，不补用“最近命令”；这与丢样计数为零并不矛盾。全部已记录事件都在同一线程 `37784`，玩家与 movement 身份稳定。

## 2. 已经关联到哪一层

| 调用 | 第一份 server / client | 第二份 server / client |
| --- | ---: | ---: |
| Command root | 670 / 670 | 720 / 720 |
| ProcessMovement | 670 / 670 | 720 / 720 |
| PlayerMove、FullWalkMove（各） | 670 / 670 | 720 / 720 |
| WalkMove | 544 / 545 | 614 / 614 |
| BBox | 1,664 / 1,663 | 1,890 / 1,890 |
| 所有已关联 TraceRay | 1,227 / 95 | 1,122 / 122 |
| **BBox 的直接 TraceRay 子调用** | **1 / 0** | **14 / 14** |
| Native TraceBox | 0 / 0 | 0 / 0 |

服务端还记录 Categorize 670／720 次、TryPlayerMove 126／106 次；客户端 SetupMove／FinishMove 各 670／720 次。StepMove 没有事件；未挂钩的客户端 Categorize/Try/Step 不能解释成未执行。两侧 BBox 共 7,107 次，其中各有 1,790 次 fraction<1 的命中；不仅捕获了空查询。已记录 BBox 的 startsolid/allsolid 均为零，不能据此验证起始重叠／卡住语义。

第二份 `cmd=2915, tick=2945` 是一个明确的双域实例（seq 对应原 JSONL 的行号为 seq+1）：

```text
server: Command 8886 → Process 8890 → PlayerMove 8891
        → FullWalkMove 8894 → BBox 8898 → TraceRay 8899
client: Command 8907 → Process 8909 → PlayerMove 8910
        → FullWalkMove 8912 → BBox 8915 → TraceRay 8916
```

两条引擎查询均为 hull extents `(16,16,35.5)`，mask `0x22004a0b`，fraction 约 `0.483309`。两份中全部 29 条直接 BBox→TraceRay 的 trace84 与外层 BBox 最终 trace 逐字节一致。这证明当前观测归属与结果衔接确实发生，不能再说只有无命令归属的全局物理查询。

每个 cmd/tick 本轮只有一次服务端根和一次客户端根；客户端 hasbeenpredicted 原始低字节均为 0。**多次预测重放的区分能力有合成测试，本轮没有实际重放样本。**

## 3. 为什么绝大多数 BBox 没有 TraceRay 子调用

服务端 3,554 条 BBox 中只有 15 条直接 TraceRay；客户端 3,553 条中只有 14 条。双方各有 3,539 条 BBox 没有已记录的引擎子事件。它们有正常命中结果，不能解释为没有碰撞。

独立源码调查和主线程复核冻结二进制后，确认 BBox 有两条分支：

```text
BBox
 ├─ 候选列表可用 → EngineTrace slot8: TraceRayAgainstLeafAndEntityList
 └─ 否则         → EngineTrace slot5: TraceRay
```

本版只挂 slot5。服务端真实 slot5 返回位置 `server+0xf56e3`、客户端 `client+0xff473` 与已记录 caller 精确相符；未观察的 slot8 入口是两侧共享的 `engine+0x17a240`，预计直接 caller 为 `server+0xf56c4`／`client+0xff454`。slot8 内还可能 fallback 到 slot5，预计 caller 为 `engine+0x17a325`，必须保留嵌套并避免重复计为两次独立玩家查询。

证据详见 [查询路由研究](evidence/c03-round1-query-path-research.zh-CN.md)，本轮另保存 [server BBox](evidence/c03-round1-bbox-server.disasm)、[client BBox](evidence/c03-round1-bbox-client.disasm)、[引擎列表查询](evidence/c03-round1-list-query.disasm)的连续反汇编。**“未覆盖列表入口”有二进制依据；“所有 7,078 条缺口均走列表入口”仍是待运行验证的推断，不能记成已经观察到。**

源码参照表明这里缓存的是 BSP 叶片／实体候选集合，最终 trace 仍针对本次 ray 计算。以后在门另一端查询时，不能默认入口侧候选集合对出口空间也有效；列表准备、空间边界与失效语义应成为官方机制接入的设计约束。

Native TraceBox 为零也不能简单归因于没挂 slot8：原生 Scope 本身可以直接继承 BBox／command 上下文。世界 BSP 查询不保证经过选中的 vphysics slot36。结论仅限于**本地命令作用域内未观察到这个模型查询入口**，不能否定 C02 能力，也不能证明 C04 代理不存在／生命周期通过；不需要测试者专门寻找可推动道具。

## 4. 预测一致性与保留异常

按相同 cmd/tick 配对，1,390 组 ProcessMovement 的入口位置、速度均完全相同；出口位置、速度有 **1,389 组完全相同**。第二份的 720 组全部相同；按同 cmd 内调用顺序配对的 1,890 条 BBox，其输入与几何 trace 字段也全部相同（不比较两域的实体指针和 surface 字符串地址）。这是本次基线的一致性证据，不代表未来传送门状态或预测重放已经通过。

第一份存在一个明确单命令差异：

- `cmd=1886, tick=1916`，server Process seq10861、client seq10876，入口位置/速度相同，根 buttons 都为 `0xe`。
- 服务端出口 z=`-110.334724`、vz=`275.326691`，客户端出口 z=`-119.96875`、vz=`0`；三维位置距离约 **9.635**，速度差约 **275.345**。形态符合落地后服务端起跳、客户端该命令未起跳，但具体原因未验证。
- 前一条 cmd1885 的根 buttons 为 server=`0xc`、client=`0xe`，与“跳跃边沿历史不同”的假设相符；当前探针没有记录 m_nOldButtons／完整 ground 状态，不能将这一线索升级为已证明根因。
- `cmd=1887` 的客户端 SetupMove（seq10903）前态仍是上一条客户端结果，后态变为服务端上一条结果；随后两域 Process 入口/出口重新一致。**未观察到持续分歧**，不能据此复现或归因于旧传送门连续性问题。
- 第一份另在 cmd1908 出现 BBox 数量 5/4，但最终位置/速度相同；其余等数量配对 BBox 中仅 cmd1886 的两对输入／几何结果不同。

两份分别有 35／13 条根命令 buttons 不同，差值全部为 `0x2`（跳跃位）；其余记录的 viewangles、forward/side/up 原始 words 相同。仅有当前按钮、位置、速度不足以解释跳跃资格：旧按钮、ground、duck 与现有输入辅助链没有完整记录。把这些作为下轮的少量观察字段，先核对 ABI／来源，再判断是否需要修复，不能凭单个差异改 movement。

本次以位置／速度和原始 trace 作对照；读取 valid 位不等于验证全部 CMoveData 字段语义。没有 StepMove、startsolid/allsolid、真实预测重放样本，不宣布台阶／stuck／重放完整覆盖。日志本身也不能替代测试者对卡顿、自然运动体验的反馈。

## 5. 下一步建议

建议继续 **C03 覆盖补齐**，再开展 C02 真实输入对照；C04 生命周期继续独立保留。

1. **先补 slot8 只读事件与解析规则。** 核验完整 ABI、实际两侧对象表项、入口指纹，记录 ray、mask、filter、候选列表地址、最终 trace 和原有 cmd/root/parent；保持参数、返回值、缓存和 BSP 行为不变。以 BBox→slot5 或 slot8 计覆盖，显式保留 slot8→slot5 fallback。保留未解释 BBox 列表，不能仅“观察到一次”就判覆盖完成。
2. **再补阶段与候选列表来源。** 对已记录、绕过 BBox 的引擎 caller 做 ground/stuck 等命名核验；需要解释列表准备／复用时才加 slot7 等轻量观察。验证客户端 Categorize/Try/Step 后再挂钩；补少量旧按钮／ground 等状态，用于判断 cmd1886 类型分歧。下一轮用相同普通动作即可，不需要复杂地图或物理道具。
3. **得到完整查询样本后，进入 C02 组合查询对照。** 使用真实 hull、mask、filter、初始重叠／ground 条件对照原生和局部／出口组合结果，同时明确候选列表所处空间；不通过修改 allsolid 或清空 BSP 绕过问题。C04 代理启用、生命周期、过滤和 shadow 回写仍是独立关口。

现在不需要重复这一轮测试。先完成上面的最小探针扩展，再给出下一轮明确操作；本轮分析不提前部署新产物。
