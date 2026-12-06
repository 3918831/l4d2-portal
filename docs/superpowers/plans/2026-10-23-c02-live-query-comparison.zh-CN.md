# C02 真实查询只读对照 Implementation Plan

> **For agentic workers:** Use superpowers:executing-plans. 当前用户已授权按阶段结论直接实施；保留当前工作区，不自动提交既有未提交资产。

**Goal:** 把本地玩家两端的真实 BBox、辅助 hull、地面分区和位置检查输入用于局部模型查询，输出可关联、可判读的只读对照证据。

**Architecture:** 复用 C03 的真实调用作用域和 C02 已验证的 VPhysicsCollision007 ABI。在显式 start 时从地图只读快照选取玩家附近的 world brushes，编译自有局部模型；原查询返回后，在同次调用内使用复制的 Ray 分别查询局部模型和原引擎 world-only 路径。独立 sidecar 保留原始返回、世界参考、各模型结果和诊断归约；不修改游戏返回值，不保存原 filter/list/model 指针用于后续调用。

**Tech Stack:** MSVC v142 / x86 / C++17；Python unittest；JSONL。

**Spec:** `docs/research/portal-official-rebuild/c03-round2-analysis.zh-CN.md` 第 4—5 节，`c02-local-query-validation.zh-CN.md`，本轮用户指令。

## Global Constraints

- 分支 `codex/portal-official-mechanism`；BSP 分支及 BSP contents 不变。C04 生命周期独立验收。
- 原函数原参数调用一次；影子查询使用自有 Ray/trace/filter/模型，禁止改写真实结果。
- 本候选是 world brush 基线，displacement、static prop、动态实体、出口候选重建和正式组合语义仍开放；不能将差异归约为通过。
- 所有实际查询角色进入覆盖计数；限频和范围外记录为未采样原因，不能记成等价。零长度单列。
- 地图代次、采集线程、原输入/返回不变、guard、资源创建/释放与异常必须可检查；未知 ABI 拒绝。

## Review Focus

1. BSP 平面侧和 hull support 半径；跨分割面必须访问两侧叶子，不能漏候选。
2. 回调重入、list→TraceRay fallback 不双计；影子调用不污染 C03/C04 自然事件。
3. 保存失败保留缓冲；地图切换停止；自有模型只释放一次，不释放借用模型。
4. 原生 startsolid/allsolid 差异必须原样保留，诊断归约不作为 movement trace。
5. 限频、未知角色、范围外、非法 Ray、缺失对照都必须显式报告，不能静默通过。

## Task 1 — 纯策略和协议

- [x] 新增 `PortalQueryComparisonPolicy.h/.cpp`：有界区域叶子/brush 收集、平面提取、Ray 范围校验、角色分类和采样额度。
- [x] 先写 `PortalQueryComparisonTests.cpp` 验证跨叶子、去重、非法树、box/一般平面、mask/范围、两端各角色限频及重叠字段保持，再实现并跑通。
- [x] 新增 `tools/analyze_portal_query_comparison.py` 和合成测试：原始 trace 差异与采集完整性分离；空/缺失角色不能通过，保留语义差异，校验 movement 关联。

## Task 2 — 游戏接入

- [x] 新增 `PortalQueryComparison.h/.cpp`：显式准备/保存/释放，自有模型和固定容量记录；模块/表项绑定验证。
- [x] C03 新增 compare 模式及 `portal_query_probe` 指令；在 slot5/slot8 原结果返回后调用只读对照，抑制影子重入，覆盖辅助路径。
- [x] 记录两份文件关联、每角色覆盖/限频原因、每个被测模型的原始 trace、world-only 参考、输入和返回不变性及耗时。

## Task 3 — 验证和交付

- [x] 相关 C++ runner、Python 全套、真实旧日志兼容解析、Debug x86 构建；独立最终审查。
- [x] 更新阶段状态和游戏测试文档；打包源码/测试/二进制 hash。沿用已授权部署方式，游戏未运行时部署，不启动游戏。
- [x] 提供两段短时附近走跳/蹲伏/墙角/台阶测试，不要求可推动道具，不要求实际穿门。

实施和验证证据：`.superpowers/sdd/2026-10-23-c02-live-query-comparison/`。本轮继续实施既定计划，不以局部 world-brush 对照代替后续出口环境或 C04 验收。
