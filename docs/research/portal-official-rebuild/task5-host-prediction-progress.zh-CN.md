# Task 5 客户端出口查询与宿主预测时序

2026-12-13，分支 `codex/portal-source-guided-rebuild`。接续[分区遍历与碰撞顺序](task5-partition-order-progress.zh-CN.md)。[离线记录](evidence/task5-brush-2026-12-12/host-prediction-analysis.json)和[验证清单](evidence/task5-brush-2026-12-12/verification-host-prediction.json)保留原始失败、输入、测试和构建身份。

## 结论

**即便只有一名本地玩家，收包时也可能重跑预测。** 这种预测早于本次实体更新。正常预测与收包预测到达玩家命令时，调用参数中已经没有上游传入的预测原因。仅凭玩家、线程、命令号、重放标志和一份仍有效的清单，无法决定这次查询是否能读取服务端实体。

旧版本在缺少预测阶段证据的离线用例中执行两次服务端枚举和一次客户端碰撞，返回完整结果。现在相同用例在首次服务端读取前拒绝。只对客户端出口需要的独立服务端成员核验增加限制。原有服务端查询、客户端本地查询和普通预测纠正保持原路径。

**暂时无需进游戏。** 本轮使用源码和离线事件输入，没有在游戏内接入时序通知、提交与解码观察或双域写入保护。[此前实采](task5-participant-capture-analysis.zh-CN.md)记录命令和重放标志，缺少预测原因、任务汇合以及释放前的时点。现有游戏入口继续保留缺证拒绝，不恢复造成卡顿的旧探针。

## 源码与适用范围

宿主快照 `left4dead2_src@c6e36f88f0ce10ee115451060d56d3efe0b46c82`，以下为其 `src` 相对路径。核查 `engine/engine_inc.vpc` 的非专用服务器分支，以及 `game/client/client_base.vpc`、`client_left4dead2.vpc` 的 CLIENT_DLL、CSTRIKE_DLL、TERROR 与 `game/server/server_base.vpc`、`server_left4dead2.vpc` 的 GAME_DLL、CSTRIKE_DLL、TERROR。对照两树 `game/shared/portal/portal_util_shared.cpp` 的查询职责，宿主调度由 L4D2 目标决定。以下为源码约束，零售版本的实际运行顺序仍待核实。

| 时点 | 来源 | 对查询的影响 |
| --- | --- | --- |
| 选择调度 | `engine/host.cpp` 3440–3546、3589–3738、3790–3811 | 串行模式可多次处理输入、服务端与客户端，再进入正常预测。线程模式先处理客户端和正常预测，其后输入、提交异步任务，渲染、声音和客户端更新可在等待完成前运行。不能从默认配置推断当前模式。 |
| 任务提交与结束 | `engine/host.cpp` 783–811、2784–2849，`engine/baseserver.h` 101，`engine/sv_main.cpp` 3089–3172 | 提交先于工作线程执行。活动服务端是否走单人分支取决于最大客户端数。结束时可能主动执行任务或等待任务，释放后还会调用延后工作。另见 `cdll_engine_int.cpp` 903–904 及 `host_cmd.cpp` 1321 的提前结束调用。应观察实际有任务的首次完整结束，空操作不重复记账。 |
| 收包重算 | `engine/servermsghandler.cpp` 712–735、`cl_ents_parse.cpp` 704–742、`cl_pred.cpp` 27–76 | 在完整或增量处理前调用预处理。使用多人网络或最近发送命令等于确认命令时可预测，早于 PreEntityPacketReceived。两种原因经相同 Update 形参进入客户端，活动状态、有效增量或演示跳转也会使调用提前返回。旧清单应在预处理前退役。 |
| 客户端命令 | `game/client/cstrike/cs_prediction.cpp` 21–58、`prediction.cpp` 958–1053、1299–1375、1612–1692、1712–1815，`c_baseplayer.cpp` 2266–2314 | CCSPrediction 继承 CPrediction，覆盖 SetupMove 和 FinishMove。预测可重放多条命令，本地玩家有待处理命令才进入 RunCommand。先前是否预测过与本次预测原因是独立信息。正常玩家与载具分别处理运动。1805 行清理过期预测实体受 `!defined(TERROR)` 限制，本目标不执行该调用。 |
| 服务端命令 | `game/server/gameinterface.cpp` 1375–1444、`physics_main.cpp` 2111–2121、`player.cpp` 3327–3523、3581–3632、3760–3801，`terror/terrorplayer.cpp` 1774–1866、`cstrike/cs_player.cpp` 781–818、`player_command.cpp` 319–423 | GameFrame 在模拟前后清理删除列表。CTerrorPlayer 经 CCSPlayer、CBasePlayer 到移动处理。空命令、每次多命令及暂停路径均需单独识别。两端相同的命令号不提供同步保证。 |
| 释放和分区变更 | `engine/cl_ents_parse.cpp` 117–146、339、619，`game/client/cdll_client_int.cpp` 2488–2498、`cliententitylist.h` 296–298、`cliententitylist.cpp` 459–508、`c_baseentity.cpp` 1383–1404、2368–2387 | 网络删除经 DeleteNetworkedEntity、UTIL_Remove 到 DeleteEntity。延迟模式加入队列并标记，排空时先清标记再释放。未开启延迟删除时直接 Release，可能完全没有标记或队列记录。分区的移除与重新插入也能独立发生。 |

## 本轮实现

1. [宿主时序](../../../src/Portal/PortalHostPrediction.cpp)从已确认无遗留工作的会话开始。每帧独立保存调度模式、地图和阶段，允许多次收包、串行执行和没有可预测命令的帧。只有进入正常预测后才绑定一次发布。线程模式在队列提交前记录开始，在实际工作和延后工作都返回后才能确认结束。顺序错误、中断或未完成上一帧时拒绝继续。异常跳转可能绕开栈清理，生产接线必须提供显式取消与恢复依据。
2. [命令作用域](../../../src/Portal/PortalHostPrediction.h)持有原有参与者作用域，仅在有效的正常预测中为本次客户端命令生成许可。[发布身份](../../../src/Portal/PortalClientInventory.h)比较同一个共享对象，同时仍核对地图、玩家、世界和发布状态。不同数据流即便交付编号与所有句柄相同也不能互换。嵌套命令会遮蔽外层，重放要取得新许可。其他线程可取消捕获的帧，迟到的信号无法取消后继帧。
3. [动态提供器](../../../src/Portal/PortalDynamicProvider.cpp)在服务端首次查表前、每次见证读取前后、遍历与外部回调边界、结果复核和调度资源释放后检查资格。有效清单缺少本次许可时返回 `remote-client-prediction-unavailable`。缺少交付仍为 `remote-client-inventory-unavailable`。只有客户端执行过滤和碰撞。取消丢弃本次结果，不触发原生故障重启。网络实体寿命失去覆盖时还须独立撤销对应发布。
4. 此机制不等待其他线程，不能打断已经开始的读取。调用方仍须保证整个借用期间没有冲突的写入或直接释放，消费前重查资格。时序由测试输入提供。现有 [ParticipantProbe](../../../src/Portal/PortalParticipantProbe.cpp) 没有挂接该生产者。本轮没有增加原生接口、二进制布局或新地址。

## 验证与未完成项

- [时序测试](../../../tests/PortalHostPredictionTests.cpp)普通和优化构建各通过 32 组时序、19 组绑定、37 组中断。覆盖多次收包、跳过预测、相同标量命令重放、嵌套遮蔽、独立清单、跨线程撤销和缺失汇合。
- [提供器测试](../../../tests/PortalDynamicProviderTests.cpp)两种构建各通过 758 组。保留既有 379 组，新增 379 组，包括原始缺证反例，以及两种入口各 10 组无效借用、1 组有效重放、168 组逐次取消和 10 组回调期间失效。336 组逐次取消用例均在指定读取内启动另一线程发出信号，并等待该线程返回。这些用例均无下一次服务端读取，也未返回完整结果。两种构建使用同一批输入。这里的 168 只统计单个受控命中场景的服务端读取。
- 9 个时序和 6 个提供器破坏性对照均触发预期断言。参与者 8、查询 42、身份 27、成组身份 57、主表 2、移除 38、交付 70、清单 31、扫描 77、寿命 150、路由 129、提交 310、服务端快照 91、配对 147 和原生适配 24 组回归通过。Studio 原生几何测试程序仅复核编译和链接。独立测试保留 MSVC C4324 对齐提示。
- Debug x86 构建 0 警告、0 错误。离线 `pe-6B1DAB89`，SHA-256 `1c46fa4cfb71771452c4c379d6277650adfadb704ca570c1e3e123df95f86c3f`。游戏目录仍为 `pe-6B1B8CFE`，SHA-256 `37befde5a9adb7f118aa871e4e0623fef88a828b7cbbd3ccf863497ad430c055`。未部署、启动或要求玩家采样。

下一步沿[本地提交](task5-local-submission-progress.zh-CN.md)、[接收与发布](task5-local-route-progress.zh-CN.md)和[实体删除](task5-client-removal-progress.zh-CN.md)核对异常退出、交接缺口、直接释放前的撤销与两端写入排他性。受控取消用例不能证明所有真实通知都到达，也没有测量本版游戏帧时间。移动同分、起始重叠、静态道具次序、完整物理后端、C04、参与者选择和唯一跨面提交继续独立验收。

后续见[接收结束、释放前通知和查询撤销](task5-packet-return-progress.zh-CN.md)。区分外层接收与单次实体更新。收包预测事件属于每次实体预处理，一批接收可能有多次预处理。
