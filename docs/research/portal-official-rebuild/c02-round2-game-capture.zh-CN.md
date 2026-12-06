# C02 第二轮：调用点覆盖与真实几何快照

**实测已完成：** 2026-10-24 用户反馈正常，两段手动保存；分析见 [第二轮结果与下一步](c02-round2-analysis.zh-CN.md)。下文保留当时操作步骤，当前不要求重复采集。

2026-10-24，`codex/portal-official-mechanism`。本轮仍是只读对照，不放门、不穿门、不改变 BSP 或物理代理配置。

本轮候选版本和部署哈希见本文末尾交付记录。必须完全退出旧游戏后重新启动，避免使用已加载的旧 DLL。`portal_log_flush;` 后主日志的 build 应与交付记录相同。

## 本次变化与预期

- 四象限地面分别采样；BBox/hull 的 direct/list、共享 hull wrapper、服务端循环分别保留配额。范围外查询不推进区域内的抽样间隔。
- start 输出固定区域中心，status 输出最近 sweep 的余量及每个调用点的 seen/inside/sampled/outside。负余量表示这个 sweep 越界；余量不是当前摄像机距墙距离。
- `.c02.jsonl` 升为 `c02-live-query-2`，新增各模型完整构模平面、来源索引、转换后位级输入及创建顺序。仍与同名 C03 文件配对。
- 分析器分开报告几何、plane/surface/entity 与调用点覆盖。**面级材质映射尚未验证，快照明确标为 unavailable，不据此宣称正式 trace 适配已完成。**

## 1. 初始化

从主菜单启动/注入，进入本地单人地图；建议继续使用首轮 `ssv1`，保持既有 HDR 临时规避。以下每块可整块复制，指令均以分号结尾。

```text
sv_cheats 1; god 1; director_stop; portal_bsp_phase1 0; portal_bsp_status; portal_physics_probe stop; portal_movement_probe stop; portal_query_probe status;
```

预期 BSP `enabled=false carvingActive=false modified=0`；探针 `active=0 pending=0`。尚未采样时 `marginValid=0` 和所有计数为 0 正常；stop 显示 idle 也正常。

## 2. A：墙角与斜面/台阶接缝，约 10–15 秒

**先走到首轮测试过的墙角、斜面或台阶接缝旁，再 start。** 不要在房间一端启动后跑到另一端。本次固定半宽 192，整个玩家 sweep hull 必须留在区域内；操作时两三步便折返，单方向尽量不超过约 96 单位。

```text
portal_query_probe start;
```

预期先后出现 `prepared ... ownedModels>0 ... center=(...) readonly=true`、query `started ... schema=2 ... geometrySnapshot=true` 以及 movement `started schema=2 ... listQuery=installed`。缺任意一项或出现 refused 时停止动作，保留主日志。

关闭控制台后马上小范围前后/侧向移动、贴墙滑动，切换站立/蹲伏，再松开跳跃键后原地跳两次并正常落地。不要停在控制台里等待 30 秒。

```text
portal_query_probe status; portal_query_probe stop; portal_log_flush;
```

预期 `samples>0`，两个配套文件 saved，`created=destroyed errors=0`。BBox/hull 的部分 `sampled` 应大于 0；并非每个动作必然触发 direct/list 两路。

## 3. B：地面边缘，约 10–15 秒

上一段保存后，先走到**附近低台阶或斜面边缘**，身体稳定站在附近，再启动新段。这样局部模型围绕边缘建立；不要继续沿用 A 的建模中心。

```text
portal_query_probe start;
```

小范围沿边缘前后/侧向走，蹲下再站起，上下低台阶或从低边缘落下，落地后折返。只做正常移动；不需要把玩家卡入墙里，也不要求寻找可推动道具。

```text
portal_query_probe status; portal_query_probe stop; portal_query_probe status; portal_log_flush;
```

重点反馈：server/client 的 `ground-0` 至 `ground-3` 都希望取得 `sampled>0`。每行含义：

| 状态 | 含义 / 处理 |
| --- | --- |
| seen=0 | 当前动作未触发此调用点；不是 hook 已经证实失效 |
| seen>0、inside=0、outside>0 | 查询离开了建模范围；下一段需在目标位置重新 start |
| inside>0、sampled>0 | 此调用点已获得对照，但仍需离线判断命中和语义 |
| limit>0 | 已达到该调用点额度，已保存样本仍有效 |
| unsupported>0 / invalid>0 | 交回日志，由分析定位；不要自行关闭碰撞绕过 |

若这一段仍没触发全部分区，保存即可，并说明位置/动作；不要求反复尝试直到全部非零。四象限是否出现真正的地面命中、初始重叠、其他循环及预测重放仍由日志验收。

30 秒会自动保存；随后 stop 显示 idle 正常，记录是否超时即可。`status` 的 margin 是最后一条记录到的移动查询，即使已 stop 也不表示当前玩家位置。

## 4. 交回与停止条件

放入 `TestLog\官方原理复刻测试\C02\2\`：

- 每段一份普通 `.jsonl` 和同名 `.c02.jsonl`（两段共四份，实际多段也可全部交回）；
- `portal_l4d2_traversal.log`；
- 地图/位置类型、保存方式、是否有启动停顿或移动抖动的简述。

出现 refused、comparison-fault、errors 非零、restartRequired=1 或墙地失去阻挡时，停止本轮并保留已生成日志。写入失败且 pending=1 可执行 `portal_query_probe stop; portal_log_flush;` 重试保存。

**本轮采集的完成不等于 C02 全部通过。** 不改原 BSP 的门洞、完整 trace 语义适配、重叠阳性、出口实体约束及 C04 代理生命周期仍各有后续验证。

## 交付记录

- 候选 build：`pe-6ADB8A12`；DLL SHA-256：`727b01a7f08aa5c233ea33e0a3992d6da2aca3f3b2dfe612acbcf74aa81e114d`。
- 26 组 C++ runner 和 55 项 Python 测试通过；Debug x86/v142、x64 host 构建成功，保留 5 条既有 convar C4355 警告。
- 独立审查发现的“全未命中时默认结果未完整校验”和“缺 direct/list 等路径仍可能宣称覆盖完整”均已通过失败用例→修正→通过验证。地面支撑候选和位置重叠阳性独立报告，采到某条路径不等于证明其语义。
- 源码、二进制和验证证据包：`.superpowers/artifacts/c02-coverage-snapshot-2026-10-24/`；部署目标为 `J:\Games\Left 4 Dead 2 v2.2.4.3`，实际复制和目标 SHA 以包内 `deployment-latest.json` 为准。未启动游戏或注入，实际游戏表现仍待本轮采集。
- 部署已完成：2026-10-24 00:38（UTC+8），DLL/EXE/PDB 三项目标 SHA 与封存包一致；复制前确认游戏未运行，按已有授权不另备份旧 DLL。
- 当前工作区的既有未提交资产保留，BSP 分支仍为 `f32267b7a16ce56b4505305fb97f44d4b25584e9`。没有修改 BSP、movement 返回结果、玩家代理或原 filter。
