# C02 真实查询只读对照：第一版候选

**2026-10-24 实测更新：** 第二轮两段均正常手动保存，701 条对照与 19 个自有模型寿命平衡；四象限独立采样和 schema2 几何快照已生效。地面样本全部 miss，新增 BBox direct 和 server loop 反例使下一步转为离线重放及官方最终 trace 契约，不以 raw native 与原 BSP 全字段相等为目标。详见 [第二轮分析](c02-round2-analysis.zh-CN.md)，当前无需重复原测试。

**2026-10-24 候选更新：** `pe-6ADB8A12` 将采样细分为双域各 12 个调用位置，四地面象限和 direct/list 分支独立配额，只对区域内调用推进 stride。schema `c02-live-query-2` 保存自有构模平面及来源索引，分析器复核几何输入、采样决策、归约和完整默认结果，并单列路径缺口、地面支撑/位置重叠阳性及 plane/surface/entity 差异。面级材质映射仍明确 unavailable；26 组 C++、55 项 Python 测试和构建通过不提升游戏证据等级。下一轮以 [第二轮游戏采集](c02-round2-game-capture.zh-CN.md) 为准；下文共享角色配额/schema1 描述仅保留为首版历史。

**2026-10-23 实测更新：** 启动修正版 `pe-6ADB7B95` 三组采集有效，共 832 条对照；几何基线有正面证据，完整 trace 适配和辅助覆盖未通过。地面分区全部范围外，stride8 另有四 caller 周期偏差；原始 plane/surface 差异不能被两条摘要差异掩盖。见 [第一轮分析](c02-round1-analysis.zh-CN.md)。下文保留候选设计和交付历史，不再表示尚未取得实测。

2026-10-23，`codex/portal-official-mechanism`。依据 C03 第二轮完成的命令／移动／查询关联，开始在真实调用中比较局部碰撞模型。**当前是等待游戏实测的候选，不是 C02 语义通过或官方门洞实现完成。**

交付候选：`pe-6ADB7813`，DLL SHA-256 `0cae45cc2ede7b5fa8e31e9c96828e8531bfab1c30fde5127b65dd0827983ec0`。26 组 C++ runner 全部退出 0，45 项 Python 测试通过；C03 第二轮两份原始日志兼容解析为 complete。Debug x86 DLL/Launcher 构建通过，保留 5 条既有 convar C4355 警告；首次默认 host 链接 LNK1101，改用项目已有的 x64 host/新目录构建方式成功，没有改工具集或关闭调试信息。

独立审查的三处问题已以 RED→GREEN 修复：配套 C03 文件完整性/归属校验、范围外查询不消耗有效采样额度、停止后的 C02 故障不阻断独立 C03。零长度样本按 Ray delta 单独统计。源码、二进制和验证清单封存在 `.superpowers/artifacts/c02-live-query-2026-10-23/`；部署回执单独保存。

## 本轮具体回答的问题

以原版移动实际发出的 Ray、mask 和域为输入，比较三组结果：

1. 本次原查询的真实返回（含游戏自己的 filter 和候选列表影响）；原函数原参数调用一次。
2. 同次回调内、同一 engine trace 实例上的 world-only 参考查询；使用自有 filter，不重复调用游戏 filter，不复用或修改列表缓存。
3. 从当前地图只读快照提取、编译为自有 `CPhysCollide` 的 world brushes；逐模型记录原生 trace，再单列 nearest/anyStart/anyAll 诊断归约。

三者均保留原始 84 字节结果。第 3 组的归约**不是**正式 movement trace 合并器，也不回写游戏；已知原生内部起点 allsolid 差异必须保留。第 1 与第 2 组不同可能来自实体/过滤/缓存；第 2 与第 3 组不同可能来自几何提取、位移表面、容差、重叠或材质语义，需结合证据分析，不能自动归因。

## 有界区域与所有权

- start 时围绕玩家位置建立半宽 192 单位的区域；以 200 单位半宽保守收集树两侧叶子和去重 brush，避免边界 epsilon 漏项。
- 完整复制 brush 平面，支持一般 brush 与已验证的特殊 boxbrush 表示；不修改任何地图 contents，不裁洞。模型平面转换到区域中心坐标，原生查询同时传入相同模型 origin。
- 最多 256 个模型，越界/缺失数据/非法平面直接拒绝准备，不静默截断候选；失败日志给出原因。
- 创建和释放只针对本次自有模型。游戏原 filter/list/model 指针不跨调用保存或重放。发生原生异常时禁止继续采集并要求重启，所有权不确定的对象不冒险再次释放。
- 采集绑定地图代次、线程和本地玩家身份；换图先停止。C04 capture 与 C02/C03 capture 互斥，C04 玩家代理生命周期仍独立开放。

## 查询覆盖和开销

沿用 slot5/slot8 已验证的钩子，在原查询返回后进行对照；同一次列表内部 fallback 只对照一次。C03 记录保留完整自然链路，对照调用使用线程局部抑制，避免记成游戏自然查询。

角色由冻结二进制的 caller RVA 分类：BBox、通用辅助 hull、四组地面查询、零长度位置检查、其他 movement 查询。域分别计数。普通角色每 8 次取 1 次，位置检查每次取样；每域每角色最多 128 个样本。超过额度、范围外/不支持的 Ray、异线程和竞争单独计数，不写成通过。非空 axis 的旋转 Ray 本轮明确不调用原生实验接口。

局部查询逐模型使用该 brush 的 contents callback 和真实 mask；当前没有实现原材质恢复、displacement、static prop、动态实体或出口候选重建。**world-brush 基线是局部/组合查询验证的第一段，后续仍需扩展这些几何和过滤语义。**

## 文件与分析

每次 `portal_query_probe start` 生成配套文件：

- `portal_movement_probe_<时间_PID_epoch>.jsonl`：原 C03 schema2。
- `portal_movement_probe_<相同时间_PID_epoch>.c02.jsonl`：C02 sidecar，引用同次 movement 文件名和 build/epoch，逐条绑定源 seq/cmd/tick/domain；包含原始 Ray、mask、原返回、世界参考、各局部模型 trace、耗时和保护检查。

分析命令：

```powershell
python tools/analyze_portal_query_comparison.py <配套的.c02.jsonl路径> --json <分析结果.json路径>
```

默认寻找同目录配套 movement 文件；也可显式 `--movement` 指定。校验源事件身份与原始 Ray/trace 后再分析。退出 0 表示采集可用且主要角色有样本；退出 3 表示部分采集或覆盖不足；退出 2 表示文件/关联无效。即使退出 0，语义差异仍独立列出，`replacementApproved` 恒为 false。

准备/采集/释放完整性与语义一致性分开判读。尚未实测的性能、生成模型稳定性和真实差异不能靠离线单元测试宣告通过。

操作说明见 [第一轮游戏采集](c02-live-game-capture.zh-CN.md)。


## 2026-10-23 启动修正

用户在未放门的地图收到 snapshot unavailable；主日志 queryReady=false，挖空关闭。根因是 C02 Prepare 只检查缓存，漏调仅由 portal-placement 正常触发的 EnsurePortalBspDataReady。修正版 `pe-6ADB7B95` 在 start 内主动执行地图感知的只读初始化，按修改状态/无效坐标/初始化失败/不完整快照分别拒绝；C02 标签同时补入文件与控制台白名单。5 组相关 C++ runner 与 45 项 Python 测试通过，Debug x86 构建 exit0，首次实际 start 仍待用户确认。新包 `.superpowers/artifacts/c02-startup-fix-2026-10-23/` 保留旧候选。
