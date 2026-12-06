# C02 模型准备失败诊断 Implementation Plan

> **2026-12-06 状态：待实测队列暂停。** 本文以下内容保留为 2026-10-25 的诊断实现/部署记录，不再自动触发一次定向采集。先执行[源码指导的新计划](2026-12-06-portal-source-guided-rebuild.zh-CN.md)的源码映射、SDK 审计与证据重评；若继续使用同一构建路径，原生失败及 poisoned/restart 防护仍须处理，不能因暂停而标记修复。源码改动按新计划另起分支。

> **For agentic workers:** REQUIRED SUB-SKILL: Use superpowers:executing-plans to implement this plan task-by-task. Steps use checkbox (`- [x]`) syntax for tracking.

**Goal:** 让每次消费者采集 start 的成功/拒绝明确可见，并封存原生模型准备失败的精确输入与阶段，以便离线定位。

**Architecture:** 保留现有只读查询、原生适配器及 poisoned 保守策略。在准备入口输出明确拒绝原因；在首次原生所有权转移前保存值类型几何快照，构建失败后保存独立诊断回执。失败证据不冒充正常 movement/group 包，也不自动重试原生构建。

**Tech Stack:** C++17 / Debug x86 / MinHook 既有接入 / 固定 VPhysicsCollision007 / Python 日志分析 / REA（仅必要二进制问题）。

**Spec:** [消费者首轮分析 §1、§4](../../research/portal-official-rebuild/c02-consumer-round1-analysis.zh-CN.md)。本轮已按诊断候选路径实施、验证并部署 pe-6ADE08CC；真实原生构建缺陷尚待定向采集定位，不能把诊断完成当作根因修复。

## Global Constraints

- 继续 `codex/portal-official-mechanism`；保留 BSP 分支、原始日志及已有未提交成果，不混合提交、不清理既有资产。
- 不修改原 BSP，不写回候选 trace/movement，不解除 poisoned，不猜测释放半成品凸体/模型。
- 新的 ABI、所有权及 native 内部推断必须复用已有验证证据或使用 REA；不另写逆向工具。
- 原有成功采集 schema 保持兼容；诊断数据单独 schema。C04 独立，五组模型生命周期不等于玩家代理生命周期。
- 默认不要求测试者重复完整三组。只有候选完成、可观察结果明确后才给游戏步骤，所有命令以 `;` 结束。
- 沿用本线程直接执行方式。执行前核对最新工作区与证据；若范围已获用户后续授权，不重复申请同一授权。

## Review Focus

- poisoned 后重复 start：必须持续输出明确拒绝与需重启，不出现只有 starting 的静默失败。
- 第 N 个凸体或合成调用失败：必须保留失败前输入、阶段和已确认对象记录，不能假称已释放。
- 非空但类型不符的 native 返回：禁止再次解引用不可信对象或猜测 Destroy；保留类型检查差异。
- 快照写入失败：准备阶段应明确拒绝，不能继续所有权转移却失去复现输入。
- 消费者未启用、正常启停/门位失效：不得改变旧 recorder 调用树或成功包语义。

## Task 1：明确每次启动结果

**Files:** 修改 `src/Portal/PortalGroupProbe.cpp`、`src/Portal/PortalGroupPolicy.h`；扩展 `tests/PortalGroupTests.cpp`；必要时修改外层 `src/Portal/PortalMovementProbe.cpp` 的状态反馈。

**Interfaces:** 现有 `PortalGroupProbe::Prepare(unsigned,void*,void*,void*) -> bool` 保持不变。新增纯值 `PreparationBlock { None, Active, Pending, Poisoned, NonIdle, InvalidSide }` 与 `CheckPreparation(bool active,bool pending,bool poisoned,Stage stage,unsigned side) -> PreparationBlock`，入口只消费该结果输出一次具体拒绝；Poisoned 优先表达 `restartRequired=1`。成功必须仍走原 prepared/started 链。

- [x] 在实际入口共用的 gate 上添加 `poisoned_start_refuses_every_attempt`、`pending_start_preserves_capture`、`idle_start_allowed` 用例；验证多次调用均拒绝且不触发 native callback、不改变状态。
- [x] 运行 `cmd /c tests\run_portal_group_tests.cmd`，先观察新增断言 RED；不能只断言源码含某段日志文本。
- [x] 实现 gate 和具体拒绝反馈，消除入口合并条件的无日志返回。外层 starting 只表示开始验证，明确成功仍是 started；旧 events 与本次 active 分开说明。
- [x] 同一命令 GREEN；正常 Begin/Stop/Save 与门位失效用例均通过。保留改动清单，不把既有脏文件混入提交。

## Task 2：失败独立存证

**Files:** 修改 `src/Portal/PortalGroupNative.{h,cpp}`、`src/Portal/PortalGroupProbe.cpp`、`src/Portal/PortalGroupCapture.h`；扩展 `tests/PortalGroupNativeTests.cpp` 和对应构建脚本；新增 `tools/analyze_portal_group_preparation.py`、`tests/test_portal_group_preparation.py`。

**Interfaces:** Native adapter 增加只读 `Failure` 记录（阶段、piece index、异常码、返回值、预期/观察 vtable、已完成凸体数）及 `const Failure& LastFailure() const`。阶段至少区分 precheck、create-convex、compile-model、validate-model、release-model；Native 参数和调用次数保持现状。Probe 在清理前复制首次准备 Failure，另记每个清理结果，避免 LastFailure 被后续 Release 覆盖。另附 attempt ID、group ID、build/module SHA、地图 generation、两门 render/collision frames 与所有组 pieces。

失败格式采用独立 `c02-group-preparation-1`：准备输入先写入并确认关闭成功，再进入 native Build；诊断回执通过 attempt ID/输入 SHA 关联。明确 `captureStarted=false`、`ownershipKnown` 与未知对象边界；完整失败回执不能被成功 group analyzer 接受。复用 `PortalGroupCapture::Piece/Pieces/Frame`，不新建替代几何编码。

- [x] 添加实际包装 seam 的失败注入用例：首/后续 Create null、Compile null、model type mismatch、native exception、poisoned cleanup 拒绝、precheck 拒绝后 Release 异常；断言首次准备错误与清理错误均保留，阶段/piece/计数准确，原调用一次、无额外 native 清理。
- [x] 添加独立回执解析用例：输入 SHA 不符、缺模型/门位、失败阶段缺失、文件截断必须拒绝；正常失败报告必须与 `captureStarted=false` 和保留对象计数一致。先运行新用例观察 RED。
- [x] 实现 native 失败记录和准备输入封存。仅在已有受保护读取边界内读取 vtable/返回值；SEH 与 MSVC x86 对象展开限制由现有包装结构承接，不能另猜调用约定。
- [x] 将快照写入失败放在首次 native 调用之前拒绝；测试假文件写入失败时 native 调用计数为零。最终失败回执写失败时主日志仍输出具体阶段和路径错误。
- [x] 新测试 GREEN；`python -m unittest discover -s tests -p "test_portal*.py"` 与消费者 ABI、movement/group suites 通过。原生故障注入仅验证记录/门控，不宣称真实失败原因已复现。

## Task 3：精确反例与交付门槛

**Files:** 复用 `docs/research/portal-official-rebuild/evidence/collision_group_probe.cpp`、`run-c02-group-probe.ps1`、既有固定模块证据；新增本阶段 evidence 子目录、报告和部署回执。

**Interfaces:** 消费 Task 2 的输入快照和诊断回执。转成既有独立原生 harness 的 group input 时逐值验证数组/pose；不把主日志的点/法线补猜成完整原网格。REA 仅用于新增 native 语义/所有权问题。

- [x] 先盘点已有地图/快照是否能精确恢复失败输入。若不能，明确记录缺口，不伪造离线复现；本计划允许交付一次专门的诊断采集版。
- [x] 条件分支已判定：首轮没有精确失败输入，因此本轮不执行反例重放，按计划交付一次专门诊断版。收到新快照后，再按原 group 顺序独立重放、保存阶段/返回/哈希；具体缺陷修复仍未完成，不扩大入口容忍范围或清除 poisoned。
- [x] 核对必要 REA 证据；未核清部分构建失败后的所有权时维持需重启策略。恢复/清理方式若需变更，单独列为后续修复门槛。
- [x] Debug x86 独立输出构建、回归和一次独立审查后核验候选；沿用已有部署授权，确认游戏退出后部署，不自行启动。
- [x] 若需采集，只要求重启后重现失败门位的一次准备：预期要么 started，要么具体 refused + 输入/失败回执；重试必须仍明确提示需重启。候选准备完成时再给完整命令与输出示例。

## 本计划后的工作顺序

构建缺陷修复并验证后，再补 Ground 支撑提前退出、Position overlap/有效 handle 和 remote 最终获选。对于 Ground，优先按 invocation 成组采样；修正 `supportEntity` 只代表结果实体的歧义。用实际第二 mask 固定 clear+metadata 的 L4D2 位置适配合同，再补 ownership/readiness、TraceEntity 与后续接地消费者；仍不闭合 C04。

## 自检

本计划覆盖首轮发现的静默拒绝、失败输入丢失、原生子阶段不明和未知所有权；不把未复现的构建原因写成已知修复。Task 1 的 gate 被真实准备入口消费，Task 2 的诊断独立于成功包，Task 3 接受精确输入或明确缺口；不会因没有快照而要求盲目重复完整三组。

## 本轮执行结果

见[候选说明与定向实测](../../research/portal-official-rebuild/c02-preparation-diagnostics.zh-CN.md)。140 项 Python 回归、C++ 故障/转发/策略套件及原生成功路径通过；一次独立最终审查后完成一轮 RED→GREEN 修正。Debug x86 构建与部署已完成，游戏未启动。Task 3 的精确失败重放分支因缺输入转为诊断交付；下一步等待用户定向实测。
