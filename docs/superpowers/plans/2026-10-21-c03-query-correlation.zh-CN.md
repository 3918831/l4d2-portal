# C03 玩家命令与碰撞查询关联实施计划

> **For agentic workers:** REQUIRED SUB-SKILL: Use superpowers:executing-plans. Steps use checkbox syntax for tracking.

**Goal:** 在官方机制分支建立本地玩家服务端移动、客户端预测、完整引擎 trace 与原生模型查询之间的只读关联，交付可实测候选。

**Architecture:** 复用已有命令和移动 hook，新增独立 C03 有界记录器。每次命令执行有独立 root ID，嵌套阶段和查询用 parent ID 关联；同一命令的预测重放保留多次执行。原生 slot36 观察复用 C04 已验证 hook，避免重复挂钩；两个采集命令互斥，C04 格式与行为保持。

**Tech Stack:** C++17、x86/v142、MinHook、JSONL、Python unittest。

**Spec:** `docs/research/portal-official-rebuild/c04-round2-analysis.zh-CN.md` 的后续顺序，以及用户本轮明确批准的 C03 范围；原机制约束见 `official-mechanism-map.zh-CN.md`。

## Global Constraints

- 在 `codex/portal-official-mechanism` 原 checkout 推进；BSP ref 保持 `f32267b7a16ce56b4505305fb97f44d4b25584e9`，保留现有未提交研究和 C04 工作。
- 只观察自然调用，原参数、原调用次数与返回值不变；不改开关、BSP、几何、movement 或玩家状态。
- 默认关闭，`portal_movement_probe start|stop|status`，30 秒限时、65536 条固定容量；回调内无文件 IO/文本格式化，保存失败可 stop 重试。
- 无当前玩家/命令作用域的查询不得用最近命令补齐；不把未验证客户端阶段 hook 当已覆盖。
- 新挂钩须核对指定模块磁盘 SHA/PE、重定位掩码入口与实际接口目标；首次安装固定 DLL 驻留，停止只停采。
- C04 代理初始化/销毁、启用和过滤是保留关口，不在本次启用代理。

## Review Focus

- 非本地玩家或跨域嵌套不能继承本地 root；Task 1 测试隔离与作用域恢复。
- 同命令多次预测不能合并或假定与服务器一一对应；Task 1/3 测试独立 root 和分组。
- stop/start、换图、容量和并发丢样不能产生伪完整链；Task 1/3 测试旧 epoch、未闭合节点、丢样。
- C04/C03 不能争用同一原生地址的 trampoline；Task 2 复用已安装原生 hook、采集互斥，最终审查调用转发。
- 引擎 trace 读失败、未知参与者、预测阶段缺失必须在解析器保留；Task 3 测试拒绝矛盾与报告覆盖缺口。

### Task 1: 关联状态与记录协议

**Files:** `src/Portal/PortalMovementProbePolicy.h`、`tests/PortalMovementProbeTests.cpp`、runner。
**Interfaces:** Domain(None/Server/Client)、Kind(Command/ProcessMovement/PlayerMove/WalkMove/FullWalkMove/TryPlayerMove/StepMove/Categorize/PlayerBBox/EngineRay/NativeRay/SetupMove/FinishMove)；Context(epoch,id,root,domain,player,command,tick,move)；Event 元数据、valid、80 个原始 word、complete。Recorder::Start/Begin/Finish/Stop。

- [x] 写并运行 root/replay、父子树、跨域与非本地隔离、旧 epoch、容量、未闭合记录测试，先观察失败。
- [x] 实现生产记录策略，运行 `tests/run_portal_movement_probe_tests.cmd`，预期全部通过。
- [x] 命令日志路由增加实际回归，先失败再允许 C03 摘要进入文件和控制台。

### Task 2: 只读运行接入

**Files:** `PortalMovementProbe.h/.cpp`、指纹证据、ServerPlayerRunCommand/ClientPrediction/CCSGameMovement、C04 原生观察入口、BaseClient、PortalBspCommands、工程文件。
**Interfaces:** RAII Scope 维护线程局部 Context，读取只进入 Scope 自有 Event，原调用返回后受锁与 epoch 校验提交。Command/Frame/LevelShutdown 管理采集；C04 暴露只读安装与模块校验，不开启 C04 采集。

- [x] 核对 engine TraceRay 和 server ProcessMovement 的目标、ABI 与指纹；原生查询继续使用 C04 slot36。
- [x] 用实际命令 player/command 和 ProcessMovement 参数关联，不依赖未证明的 gameMovement+4/+8 读取。
- [x] 复用已挂的阶段；新增经过验证的 server ProcessMovement 与 engine TraceRay 只读入口。引擎 trace 捕获 Ray80、mask/filter、trace84；BBox 捕获起终点、mask/group、trace84；native 捕获模型变换与原始结果。
- [x] 记录各域真实观察数、未关联/读取失败/未完成节点与容量丢样，暂停或保存后无历史上下文污染。
- [x] 运行策略/日志回归与 Debug x86 构建；预期 0 错误，不改变既有原调用。

### Task 3: 解析、验证与交付

**Files:** `tools/analyze_portal_movement_probe.py`、`tests/test_portal_movement_probe_log.py`、C03 研究与游戏步骤。
**Interfaces:** 独立 schema `c03-movement-1`；header 为身份和配置，event 为调用树，footer 为保存计数/损失。退出 2 表示矛盾/格式错误，3 表示观测不足，0 只表示本轮关联数据满足检查，不表示官方机制完成。

- [x] 先写有效双域、多次预测、原生嵌套、孤儿/跨域/旧 epoch、丢样、未闭合、缺覆盖/读取失败的解析测试并观察失败。
- [x] 实现严格关联校验与按 domain/command/root 分组；原始 native 与最终 EngineRay/PlayerBBox 分别保留，差异不自动判错。
- [x] 跑 Python 全部发现测试、相关 C++ runner、Debug x86 build，做一次独立审查及必要修正。
- [x] 打包并按既有授权部署 DLL/EXE/PDB，核验哈希；不启动或注入游戏。给出 30 秒内活动与手动停止/自动保存的明确步骤，遇容量/拒绝/缺域仍保存证据。

本轮以源码工作树快照、哈希、构建日志和部署清单保全产物；不混入提交此前未跟踪研究资产。

执行完成：2026-10-22，候选 pe-6AD8E120 已部署并核验。上述勾选是只读工具交付完成；C03 真实双域覆盖与 C04 生命周期仍须实测／后续验证。交付与步骤见 docs/research/portal-official-rebuild/c03-movement-correlation.zh-CN.md、c03-game-capture.zh-CN.md。
