# M0：基线与复用资产

日期：2026-10-11。范围：M0—M2 研究；没有改写、部署新的游戏行为。

> 2026-10-18 承接已执行：下文快照与测试仍为 **10 月 11 日历史记录**。另建恢复点，保全 `codex/bsp-portal-traversal@f32267b`，从官方分支 `cd636ba` 按职责承接连续性资产并完成构建/确定性测试。新清单与边界见[连续性承接记录](continuity-adoption.zh-CN.md)，本轮碰撞结果见[C02 验证](c02-local-query-validation.zh-CN.md)。未部署或进行新游戏回归。

## 工作区与恢复点

已在原 checkout 创建并切换到 `codex/portal-official-mechanism`。起点是 `codex/bsp-portal-traversal`，两者 HEAD 均为 `cd636baeb5baf2568b2ed1d29827ac38a8439d1e`。原有未提交和未跟踪内容原样保留，没有自动提交其他任务的 demo/TAS 研究，也没有 reset/clean。**分支只保存提交关系，下面的完整快照才保存本次脏工作区。**

恢复点位于仓库内 `.superpowers/backups/portal-official-mechanism-2026-10-11/`：

| 文件 | 内容与核验 |
| --- | --- |
| `workspace.zip` | 32,206 个文件；压缩后 3,710,666,007 字节，原始 7,791,246,849 字节。包括跟踪/非忽略未跟踪文件、整个 Reference Code、TestLog 和现有 Debug/Release 目录 |
| `manifest.json` | 各文件相对路径、长度、SHA-256；缺失文件单独标记 |
| `complete.json` | ZIP 所有条目逐项读回并匹配 SHA-256 的完成记录 |
| `history.bundle` | 原仓库全部 Git refs 的 bundle，`git bundle verify` 已通过 |
| `tracked-worktree.patch` / `tracked-index.patch` | 完整二进制工作区差异和暂存差异 |
| `status-before` | 原始 porcelain v1 `-z` 状态；需按 NUL 分隔解析 |
| `game-binaries.zip` / `game-binaries.json` | 实际测试目录的 client/server/engine/vphysics、已部署 Mod DLL 和游戏 EXE，已读回核验 |

切换分支后原始 status 字节一致，405 个非忽略源码/文档/测试文件与快照哈希一致。后续只新增研究资料、更新本计划状态；构建生成物另记身份。没有创建第二个工作树，避免遗漏当前 checkout 的未提交及 ignored 资产。

恢复时应先在**新的空目录**恢复，不能覆盖正在修改的工作区：用 bundle 建立历史，在基线 HEAD 的临时分支上展开 workspace.zip，按 manifest 验证；manifest 中 `missing:true` 的条目表示原工作区缺失，须在这个新目录核对相应删除。若需要精确暂存状态，再依据 index patch/status 重建索引。仅展开 ZIP 不等于恢复了 Git 索引。游戏二进制备份独立保存，恢复工作区不自动覆盖游戏目录。

备份是本机 ignored 文件，未推送；不要执行 `git clean -fdx` 删除恢复点。

## 实际研究对象

历史第 17 轮日志的 modulePath 指向 `J:/Games/Left 4 Dead 2 v2.2.4.3`。本次实际读取该目录，而不是另外找到的 `I:/SteamLibrary/steamapps/common/Left 4 Dead 2`；两个安装目录二进制不同，不能混用 RVA。

| 模块 | SHA-256（实际 J 盘目录） |
| --- | --- |
| client.dll | `d2553cca3a63bdd844864f5fee2c20a233ab19dee816463a90857b95309982a2` |
| server.dll | `278a48dbc2668d6a9e826b3ba47ce798e343b46d4f8b26eda30e8ccc72f1d3dd` |
| engine.dll | `677bbdc3430879a3c2bf25bd3a181791f2286e540260c946425746456cd3ce2f` |
| vphysics.dll | `fb67731de574e015cfcbd5c2544098f4a2305695bbcd3c529356bc22890323bf` |
| 已部署 L4D2_Portal.dll | `6fba33d2ae4af5ff7de0b0444d861eb14670834a63d216a0f4b2eecfa959db44` |

均为本次磁盘身份，不是新的游戏运行验证。完整 PE、大小、目标地址见 [binary-inventory.json](evidence/binary-inventory.json)。已部署 Mod 的 PE timestamp 为 `0x6AC92621`，与第 18 轮诊断产物一致；本次 Debug 构建输出 DLL 与其哈希相同。第 17 轮捕获则是 `pe-6AC7BAD4`，不能拿旧日志证明第 18 轮已运行。

参考项目 HEAD 为 `52806f1b0d34733467e1da392184409038e10bb6`。README 将其描述为 Portal 到 Source SDK 2013 的移植；它不是未修改的零售版源代码快照。工作区有本地改动，实际编译清单和研究文件逐项冻结在 [reference-source-identity.json](evidence/reference-source-identity.json)。其中 shared `portal_util_shared.cpp` 相对 HEAD 只注释了 `CTransformedCollideable` 的两个 PreScaled bounds 转发方法；这仍是 ABI 适配痕迹，不能照搬类布局。server 下同名 simulator 副本的修改不混入 shared 版本结论。

## 构建、测试和配置

- 已运行 28 个适用 `tests/run_*.cmd` runner，全部 exit 0；逐项名单与日志见 [tests-result.json](evidence/tests-result.json)。它们证明旧代码的确定性测试基线，不能证明新碰撞路径、运行 ABI 或主观连续性。
- VS2022 MSBuild，Debug x86，`/m:1 /nr:false` 构建成功，DLL/Launcher 均有输出。首次 `/m:2` 在 DLL 输出后未完成，已中断，未将该次记为成功。见 [构建记录](evidence/build-result.json)。
- `node TestLog/高速穿越连续性修复/17/analyze-map.cjs --assert` 返回 0、`diagnostic-valid`，重放确认旧的 floor-wall native origin 不变现象。见 [重放证据](evidence/test17-replay-result.json)。这不是重新进游戏复验。
- C02 新独立进程实验未通过碰撞查询断言，单列于能力矩阵，不包含在“28 个通过”的计数里。
- 未启动游戏，未注入、未重新部署。当前游戏地图、实际 cvar 状态、运行帧率本轮没有捕获。旧日志不足以可靠固定地图名，不编造地图基线。
- 后续正式运行夹具固定：local listen server、本地幸存者、`god 1`、正常 timescale；HDR 关闭作为已接受规避。精确地图、出生点、两门姿态、原生运动 cvar 值随捕获记录，不从源码默认值推断实际配置。
- 当前代码引用 `models/blackops/portal.mdl`、`portal_og.mdl`（`weapon_portalgun.cpp:388`）。目标目录没有对应 loose MDL，可能来自挂载包；本轮没有确定实际挂载包及模型哈希。M3 几何契约前必须核对可见模型与 32/56、provisional 54 尺寸来源，不宣称模型身份已完成运行验证。

## 资产迁移表

以下路径相对仓库根；“保留”表示保留成果，不保证其旧接口原封不动使用。

| 分类 | 资产 | 证据和后续处理 |
| --- | --- | --- |
| 保留、改接入 | `src/Portal/PortalTransform.*`、`PortalPlacementFloorSnap.*` | 数学和贴地行为留存；当前 transform 测试含 GMod head-position 语义，M3 补官方 center/origin 和任意姿态；统一孔径尺寸 |
| 保留、改接入 | `PortalBspData.*`、`PortalBspQuery.*`、`Hooks/EngineTrace/EngineTraceBspProbe.h` | 只读几何、历史 ABI 和布局证据可复用；不得经 carver 写原 brush |
| 替换产品路径 | `PortalBspCollisionCarver.*`、`PortalCollisionBridge.*`、`PortalPhysicsMode.h` | 当前仍为 BspTraversal；保留可恢复旧行为和日志，未来新路径不依赖开关为 enabled，不以空 trace 作为成功 |
| 保留入口、重建交接 | `Hooks/GameMovement/CCSGameMovement.*`、`Hooks/ServerPlayer/ServerPlayerRunCommand.*`、`PortalPlayerTeleport.*` | 有实际 movement/服务端提交证据；单次 Teleport 不等于官方 ownership + shadow controller + prediction 交接 |
| 保留呈现、改所有权 | `L4D2_Portal.*`、`CustomRender.h`、`PortalRenderFix*`、ModelRender/RenderView Hooks | M3 接新快照，M4/M5 继续显示门景；M6 完成主视图，M7 完成身体/武器/裁切/资源。现在没有把已有画面丢弃重做 |
| 待修复 | `L4D2_Portal.cpp:775` 第三人称标记作用域 | 能让身体出现；不覆盖 held weapon 的可见性规则。不能将其标为 C07 完成 |
| 仅诊断、保留 | `PortalNative*`、`PortalRenderCadenceTracker.*`、`PortalEyeLeafHandoffDiagnostics.*` | 第 17 轮重放有效；第 18 轮缺实际 capture。继续保留诊断预算、身份和只观察约束 |
| 待复验、按机制替换 | `PortalTransition*`、`PortalEyeContinuity.*`、`PortalViewReorientation.*` | 有可用接口和测试，也混有 eye shadow/release tail/projected path 等实验；不让多个补偿器同时成为新架构默认 |
| 已被证据排除的解释 | “一定是 staleTime 回退”“local 已插值但 Part2 不传播” | 第 17 轮关联数据不支持；不是宣称所有历史相关问题都已排除 |
| 待复验 | HDR 文档、近门可见性/PVS、RT 生命周期 | 保留历史结论及成果；旧 HDR 文档不能覆盖用户仍需关闭 HDR 的新反馈 |
| 仅保存、范围外 | demo/TAS、瞄准等其他功能修改 | 不自动提交、不借重构 Portal 改写这些模块 |

工具能力：未暴露 codebase-memory、IDA 或运行调试连接器。已使用本地 `rg`、PE32 读取脚本和 objdump 做有边界的静态核验。缺运行调用者证据的部分明确列为缺口。
