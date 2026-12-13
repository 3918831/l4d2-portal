# Task 5　移动命令、列表寿命与选路

2026-12-13 · [实施计划](../../superpowers/plans/2026-12-06-portal-source-guided-rebuild.zh-CN.md) · [查询接入计划](../../superpowers/plans/2026-12-11-portal-task5-query-entry.zh-CN.md) · [上轮列表准备](task5-movement-leaves-progress.zh-CN.md) · [逐项核对](evidence/task5-brush-2026-12-12/movement-command-analysis.json) · [验证清单](evidence/task5-brush-2026-12-12/verification-movement-command.json)

**同一个列表地址会跨命令复用，选路全对也无法确定原始准备范围。** 两套受控输入都复现了 75,259 条历史记录的查询路径，12,828 条命令的实际测试范围却不同。范围不同可能改变入选的实体和几何。后续接入必须观察原始准备参数、分组前插入及过滤决定，不能根据子查询拟合一个范围交给产品使用。

[命令观察代码](../../../src/Portal/PortalMovementCommand.cpp)已连接参与者票据、地图与列表核对、原始过滤记录。仅由测试驱动。没有新增实机回调、替换移动结果或部署候选。Task 5 的五项验收继续开放。

## 参考源码与本机模块

L4D2 参考提交 `c6e36f88f0ce10ee115451060d56d3efe0b46c82`。按 `game/client/client_left4dead2.vpc:51,192,202,300` 和 `game/server/server_left4dead2.vpc:17,101,109,239` 选取 TERROR、CSTRIKE_DLL、CLIENT_DLL 与 GAME_DLL 分支。使用 cstrike 目录。两棵树的 `game/shared/portal/portal_gamemovement.cpp:613–708` 都包含另外的解卡和 TraceEntity 行为，不能把它们算作宿主已经执行的调用。

1. 客户端 `cstrike/cs_prediction.cpp:17–48` 和服务端 `cstrike/cs_playermove.cpp:20–99` 各有共享的 CMoveData。它们调用 `client/prediction.cpp:694–769,958–1058`、`server/player_command.cpp:130–196,411–437`。普通路径先 SetupMove，再 ProcessMovement，最后 FinishMove。车辆有独立分支，仅看到 SetupMove 不够。
2. `shared/gamemovement.cpp:1258–1291` 先重置已有列表或分配新表，再检查玩家句柄。即使没有走到盒查询，上一次准备也已经失效。站立边界来自两个传入 false 的虚调用。计算半径时依次做单精度平方和、平方根、加当时的最大速度、乘帧时长、加 1。竖直方向再加玩家台阶高度。上界和下界各自先加起点与站立盒偏移，再加减扩展量。引擎 `enginetrace.cpp:1625–1641` 另行重置列表并把各面向外再扩 1。
3. SetupMove 写入客户端速度限制。准备读取的是另一个速度上限字段。沿 `terrorgamemovement.cpp:675–685`、`cs_gamemovement.cpp:276–280` 到 `gamemovement.cpp:1298–1357`，之后才会缩放帧时长并重新设置最大速度。速度还可能受蹲姿、地面、约束和速度修正影响，见 `terrorgamemovement.cpp:446–457`、`cs_gamemovement.cpp:135–155`。禁止用后来的值补回早先输入。
4. 命令末尾的移动 Reset 只清玩家引用。列表在下一次准备时重置，析构才在引擎接口有效时释放，见 `gamemovement.cpp:674–687,1355–1358`。其他调用者如 `client/terror/terrorclientmode.cpp:449–479` 可自行准备和释放列表。

本机模块身份与 [C03 清单](evidence/c03-static-manifest.json) 一致。客户端保留原 140 条、新增 28 条，服务端保留原 39 条、新增 36 条，两次静态分析已导出并关闭。表内地址为各模块 RVA，字段偏移为十六进制。

| 边界 | 客户端 | 服务端 |
| --- | --- | --- |
| 移动对象、CMoveData | `7c3cc8`、`6e2fc0`，`ev_e11cdc9cbc19`、`ev_d02567ad459d` | `84ced8`、`7a3788`，`ev_8f01f3d490ec`、`ev_6386902c8f45` |
| 命令调用与 SetupMove | `17b460`，`ev_0d1f8faf1ea4`、`ev_10c7cae7371d`、`ev_aac52cebe758`、`ev_c37d54f01ddc` | `1802f0`，`ev_916c82ec56dd`、`ev_48ff90e17ff8`、`ev_6164b5e612ed`、`ev_b2aad3eb9562` |
| 移动表槽 12、列表与玩家台阶高度 | `fc510`，`+748`、`+1200`，`ev_c674728ba479`、`ev_2bbfcab0542f` | `f3d00`，`+7cc`、`+1ad0`，`ev_3a29980bae83`、`ev_15be8ff34e8e` |
| 清空边界的初值为 ±99999 | `ev_a46cd5f20438`、`ev_3f8eac72dbc7` | `ev_d16e0f0dcb64`、`ev_bd30e5f36fbc`、`ev_458e5c07808a` |
| ProcessMovement 调用和基础实现 | `ev_f1b6d027b099`、`ev_80c02d4ea23b`、`ev_0c217ce387d5` | `ev_4ed323fc4379`、`ev_63f8a167df4a`、`ev_3705056c6b04` |
| 命令清理、析构释放 | `ev_6542a49a8f96`、`ev_6490888028e0` | `ev_2cc118aff4ad`、`ev_406621881805` |

服务端分析器未识别槽 2、12 的过程边界，见 `ev_9d907044a03a`、`ev_1ef184f20086`。保留该限制。按移动表的实际目标读取原始字节，对照客户端指令、两侧调用者、常量和返回。两侧均先用列表槽 1 或引擎槽 19，再用引擎槽 7。释放用引擎槽 20。CMoveData 的句柄、最大速度、客户端速度限制、速度和起点偏移依次为 `+4`、`+38`、`+3c`、`+40`、`+9c`。没有以这些静态事实推断实时读取已受保护。

## 归档能回答哪些问题

12 份完整日志中，服务端与客户端各有 7,920 个命令根，分别记录 37,407 和 37,409 次列表调用。各文件每端只有一个列表地址。客户端每个根内均为 SetupMove、ProcessMovement、FinishMove，分别从 `17b625`、`17b6b8`、`17b700` 返回。服务端只记录了 ProcessMovement 从 `18057c` 返回。所有列表调用都在相应的移动阶段内。两份旧格式记录和一份中断记录继续分开保存。

客户端同文件相邻的 7,908 对命令中，下一次 SetupMove 前的位置和速度均与上一次 FinishMove 后相同。一次 SetupMove 自身前后这两项有变化。旧探针没有记录准备时的最大速度、帧时长、玩家台阶高度、站立盒返回和实际盒参数。仅凭 `m_outStepHeight`、地址或命令号无法补齐这些值。服务端没有相应的 SetupMove 实测，不能据此推出跨命令字段来源。

### 两套能解释历史选路的测试输入

取 `terrorgamerules.cpp:94–109,3354–3356` 的站立盒，最小点为 (-16, -16, 0)，最大点为 (16, 16, 71)。参考 `public/const.h:28`、`gameinterface.cpp:1033–1053`、`movevars_shared.cpp:38,62–66`，实验帧时长取 1/30，台阶取 18。蹲下按钮置位时取 75，另外两种假设分别取 210 和 220。按钮只用来构造测试参数。没有将这些数值硬编码到产品观察器。

| 假设 | 74,950 条需判断列表范围的查询中，选路一致的数量 |
| --- | ---: |
| 固定 320 | 74,938 |
| 固定 210 | 74,946 |
| 按钮置位用 75，其余 210 | 74,950 |
| 按钮置位用 75，其余 220 | 74,950 |

固定 210 时的四处差异来自同一份日志的命令 6206、6354，每端各两处。两种分档方案在 12,828 条命令上产生不同的存储范围。该反例足以排除仅靠选路恢复原列表的做法，无需再采相同的外围日志。

## 实现、原生对照与失败记录

[命令接口](../../../src/Portal/PortalMovementCommand.h)沿用参与者门版本、完整句柄、命令、预测轮次与票据。分配与复用分开记录。先验明来源与原始盒参数，保留分组前的插入顺序，等盒查询和准备都成功返回，在匹配的 ProcessMovement 内才接受逐次递增的查询序号。进入和返回都检查保护状态。读取期间的协作写入必须延后。重入、取消、错误归属或缺失事件使本次准备失效，迟到的旧代次无法取消新命令。命令观察器不保留可调用的过滤器。

[独立进程测试](../../../tests/fixtures/PortalMovementCommandFixture.h)使用真实引擎的列表重置、盒准备、CanTraceRay 和世界查询。两套参数各跑一遍。按文件、域、根、序号和调用点逐条核对。每种编译配置下共有 31,680 次命令执行，149,632 条列表查询、268 条直接 BBox、618 条直接 Position，合计 150,518 行。Position 在原命令顺序中直接执行，没有调用列表判断。两种配置的结果文件 SHA-256 均为 `6dedecf694d98ac629f0ecb2a946fe19513a4856ffde18f45d3b615ff9492fe1`。

历史回放采用受控世界和 WorldOnly 类型，只比较路径。另设带角色与道具的受控场景验证过滤和命中。独立进程没有加载游戏客户端或服务端逻辑。分区查询 36,060 次，2,587 个测试对象和 36 个列表全部释放。旧 1,687 行、两张地图派生的 3,248 行与 8 条世界碰撞对照保持一致。没有据此推定实机性能。

[状态测试](../../../tests/PortalMovementCommandTests.cpp)覆盖移动和暂停、11 项无效输入、38 种归属与阶段错误、重放、跨线程撤销。初始边界测试失败。后续发现调用点标错仍会进入读取，读取时玩家或命令被改写仍可进入或返回。补上调用点与路径一致性检查，并在回调后复核调用和过滤身份。保留三次失败及修复证据。最终每端 35 项干扰均被拒绝，13 个故意改错的版本均被检出。原分析工具 17 项、采集工具 58 项通过。

Debug x86 首次链接发生 LNK1101，复用同一工具链重试后 0 警告、0 错误。离线 `pe-6B1E6A95`，SHA-256 为 `ffb032b500bbeb77712c996a83d3ba0483df34940565266c6b6fd2a95f5f1711`。游戏目录仍是 `pe-6B1B8CFE`。

下一步核对 Step 和 Stuck 各自的入口、落地选择、重试与返回，再区分玩家自身和其他实体的 TraceEntity 路径。客户端的 CheckStuck 可能在 TestPlayerPosition 前返回，见 `gamemovement.cpp:3879–3905,5280–5295`。不能把所有 Position 都记作解卡。真实准备参数、原始插入和过滤事件、两端写入排除、局部交付与正常预测纠正、`remote-client-inventory-unavailable`、动态物理、C04、参与判定和单次穿越提交继续独立验证。
