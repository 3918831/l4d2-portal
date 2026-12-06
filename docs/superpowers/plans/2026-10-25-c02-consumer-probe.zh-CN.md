# C02 双域消费者只读候选 Implementation Plan

> **For agentic workers:** Use superpowers:executing-plans in the existing official checkout, task by task; preserve this plan's ledger and pre-existing changes.

**Goal:** 记录本地玩家双域位置检查与地面 helper 的输入、子查询、最终 trace 和实际返回，使官方消费者对照有完整调用上下文。

**Architecture:** 扩展已有 C03 invocation tree，增加 position、ground、mask-provider 事件；查询仍走原函数一次且原样返回。复用现有 C02 分组候选，以事件 ID 关联，纯值消费者在离线分析中运行，不从距离推断 ownership。新入口仅在明确消费者命令启动时安装，模块 SHA、实际接口及入口字节不符即拒绝。

**Tech Stack:** MSVC v142 x86/C++17、MinHook、Python unittest、现有 REA/Ghidra MCP。

**Spec:** `docs/research/portal-official-rebuild/c02-outer-consumers.zh-CN.md` §6 与用户本轮继续授权。

## Global Constraints

- `codex/portal-official-mechanism` 原 checkout；BSP ref `f32267b7a16ce56b4505305fb97f44d4b25584e9` 不变，原有未提交资产保留，不混合提交。
- 不改原 BSP/trace/运动状态，不创建玩家代理；C04 独立。
- 新二进制事实用 REA；已有 MCP 驱动只编排公开工具，不新增反汇编器。目标专用分析选项与 seed 记入证据，不改用户级配置。
- Position 的隐藏返回缓冲、ground 的 cdecl 参数、mask provider 的栈清理必须先获得指令证据；缺一项则不猜测 hook ABI。
- 明确区分真实输入、假设环境状态、缺失 TraceEntity/实体过滤；未证实项不可成为通过项。
- 实测候选构建和校验通过后才部署；不开游戏、不代替玩家测试。命令逐条以分号结尾。

## Task 1：ABI 与入口绑定

**Files:** `evidence/c02-consumer-2026-10-25/*`；新增 `PortalConsumerProbeFingerprint.h`、ABI 说明。

**Interfaces:** 对固定 server/client 提供 position、ground、mask 函数 VA/RVA、入口 16 字节、调用约定/参数/返回，及实际 movement vtable slot 关联。REA seed 仅声明历史已知入口，不作为名称/原型证明。

- [x] 使用目标专用 REA 会话核对两端 position 和 ground；查询 vtable 后再核对 mask provider；导出证据并关闭。
- [x] 对照入口、调用现场和返回栈清理写 ABI 合同；必要时停止讨论，不实施猜测。

## Task 2：消费者记录与严格分析

**Files:** 新增 `src/Portal/PortalConsumerProbe.{h,cpp}`、`tools/analyze_portal_consumer_probe.py`、`tests/test_portal_consumer_probe.py`；扩展 `PortalMovementProbe.{h,cpp}`、`PortalMovementProbePolicy.h`、C03 分析器/测试、项目文件与命令注册。

**Interfaces:** `PortalConsumerProbe::Prepare()` 只安装已验证入口；`PortalMovementProbe::Command(..., consumers=false)` 控制新 schema/命令；position/ground/mask 作为同一 recorder 的新 kind，子 trace 共享 invocation parent/root。新分析器先严格验证 C03，再检查位置返回/第二次 mask 和 ground 输入恢复规则；分组对照可选配套，缺配套不声称门环境已接管。

- [x] 先写失败用例：跨域/错误 movement 身份拒绝、缺失 mask/子查询保留 partial、position clear 非零 contents、ground 提前退出与 restore true/false、重复预测 invocation 不混合、停止后事件不续写。
- [x] 实现记录值与 parser，观察 RED→GREEN；原函数调用一次，无额外 mask 查询/句柄获取游戏调用。
- [x] 新命令显式启动消费者 + 分组；保留老命令/旧日志可读性，安装失败回滚自有 hook 或要求重启，不保存虚假的完整结果。

## Task 3：构建、审查与实测交付

**Files:** 新采集说明/技术报告；独立构建输出与 manifest；阶段结论/能力矩阵。

- [x] C++ recorder/ABI harness 与 Python 回归通过；Debug x86 独立输出构建成功。
- [x] 一次独立最终审查，重要问题以失败用例修正；确认 BSP ref、非本轮文件和日志未变。
- [x] 核验游戏未运行后部署候选（既有部署授权），记录 DLL 哈希与 build ID；若当前运行则停在可部署产物。
- [x] 给出开始/动作/停止步骤和逐项预期，包含原碰撞仍阻挡、ground/position 样本及失效保存，不宣称穿越已实现。

## Review Focus

- x86 位置检查隐藏 sret 与 ground cdecl 栈清理；ABI harness 不能替代游戏首次实测。
- mask hook 只记录实际 provider 调用，不自行重算 mask；用 return caller 区分查询前/返回判定前。
- ground 提前退出 1–4 个象限及 restore=false，不能强制四个样本或覆盖 trace。
- 全局 helper 被非本地实体调用时原样透传；只在当前本地 invocation 树中记录。
- 稀疏分组缺候选、持有模型门位/换图变化、停止时未完成事件：严格标 partial，不推演 ownership。
