# 源码指导的 Portal 重构 Implementation Plan

> **For agentic workers:** REQUIRED SUB-SKILL: Use `superpowers:executing-plans` to implement this plan task-by-task. Steps use checkbox (`- [ ]`) syntax for tracking. 沿用直接执行方式；仅在用户选择多代理执行时使用 `superpowers:subagent-driven-development`。任务 0 已完成；任务 1—8 尚未执行，下一步为源码/现有实现/证据映射。

**Goal:** 保留 L4D2 普通运动特征，在原 BSP 不变的条件下，完成官方式本地玩家穿越、两端碰撞、自身身体与武器呈现、完整门生命周期。

**Architecture:** 从 L4D2 参考实现和新旧 Portal 机制出发，建立源码、当前 SDK/适配层、已有二进制及运行证据之间的对应关系；先修正实际依赖的 SDK，再接入共享门几何、局部碰撞、玩家/实体协作和状态提交。源码指导设计，REA 只补目标版本差异，游戏验证负责实际行为；保留 L4D2 原生普通 movement 和已验证连续性能力，按职责替换旧路径。

**Tech Stack:** Windows x86、C++17、Visual Studio 2022/v142、Windows SDK 10.0.26100.0、现有 MinHook/VMT、L4D2 SDK、两份参考源码、REA、现有 C++/PowerShell/Python 验证工具。

**Spec:** [2026-10-10 首版范围与验收约定](../specs/2026-10-10-portal-official-mechanism-scope.zh-CN.md)。R01—R12、O01—O03 及体验取舍不变；本计划替代[原计划](2026-10-10-portal-official-mechanism-rebuild.zh-CN.md)的排程和调查起点，不推翻原目标或清空历史进度。工程级规则见 [README](../../../README.md) 与 [AGENTS](../../../AGENTS.md)。

## Global Constraints

- 首版面向单人 local listen server 的本地幸存者玩家，不实现远程服务器或多人同步。
- 保留 L4D2 原有移动速度、地面与空中加速度、摩擦、重力、跳跃及普通运动特征。
- 新穿越路径不修改原 BSP brush contents，不以 whole-brush 清空、持续 noclip 或直接清空命中结果作为产品方案。
- 门支持贴合静态平面的任意空间朝向和角度，包括地面、墙面、天花板、斜面及门面内旋转。
- 主线必须支持出口侧静态几何与动态实体对玩家的正确阻挡；非玩家自身穿越延期不构成跳过阻挡的理由。
- 身体、手持武器、第一人称武器及穿越视角的正确呈现与连续性属于首版必需。
- 门的放置、替换、关闭、断链、重新配对和占用期间的生命周期属于首版必需。
- HDR、手电筒跨门照明和投掷物穿越均为非阻塞观察项。
- 测试者使用 god 1；特殊玩家状态和不规则放置首版只要求不崩溃，不保证穿越体验。
- 实现工作在新分支开展；保全当前已提交、未提交和必要的未跟踪资产，允许大幅重构 Portal 相关代码与接口。
- 工具链沿用 C++17、Visual Studio 2022、v142、Windows SDK 10.0.26100.0，主验证配置为 Debug x86。

2026-12-06 首轮只修订文档。随后用户授权保存/推送官方机制分支检查点并新建实施分支，任务 0 已完成；提交前单元检查与独立 Debug x86 构建通过，没有产品源码修改、部署、游戏启动或旧采集恢复。下一步从任务 1 开始。已确认技术细节由实施者推进，只有必需范围、运动特征或体验取舍改变才另行讨论。

## Review Focus

1. 非轴对齐、门面内旋转、完整 hull 擦边和半穿门退出：不可只变换中心射线或照搬存在 AABB 限制的辅助函数；任务 4/5 以完整 hull、支撑/重叠阳性及双向退出夹具验证。
2. 原生模型准备部分失败、门/地图/实体换代：必须保留输入、首次失败和清理结果，拒绝陈旧引用与未知所有权释放；任务 2/4/7 覆盖失败注入、poisoned 重试和换代。
3. Terror 辅助 hull 绕过 BBox、客户端与服务端消费者不同、玩家 controller 为空：不能把单一 Hook 或空代理基线视为全部接入成功；任务 3/5 覆盖真实调用域、原墙过滤及下一物理步反馈。
4. 同命令预测重放、signed fall 阶段差异、传送后的角度/眼位历史：不得重复提交或禁用正常预测纠错掩盖不一致；任务 5/6 验证唯一写入者、重放幂等和已有 A/B 基线。
5. 远端实体数据缺失、持枪身体裁切、递归视图提前返回：必须区分服务器可见性、客户端绘制与状态恢复；任务 5/6/7 覆盖实体阻挡、武器 worldmodel/viewmodel 及 RT/clip/stencil/depth 恢复。

## 1. 当前基线与暂停范围

### 1.1 工作区核对（2026-12-06 文档修改前）

| 项目 | 已核对状态 | 后续含义 |
| --- | --- | --- |
| 当前分支 | `codex/portal-official-mechanism` | 保留为既有官方机制基线 |
| HEAD | `bd6ae1b264807c3c0f820678dc6620caa3bdd53c` | HEAD 不包含全部现有成果 |
| BSP 分支 | `codex/bsp-portal-traversal`，`f32267b` | 保留，不能整体重新迁入旧 BSP 写入路径 |
| 工作树 | 1 个；22 个已跟踪文件修改，336 个未跟踪文件，暂存区为空 | 未跟踪文件包括文档/证据、代码、测试、工具及生成产物，不能全部当垃圾或全部提交 |
| 未跟踪分布 | docs 227、src 42、tests 42、tools 25（逐文件统计） | 下次执行时重查；本轮文档修改后数量会变化 |
| 本地参考 | `Reference Code/left4dead2_src` 为独立 checkout，干净，HEAD `c6e36f88f0ce10ee115451060d56d3efe0b46c82` | 父仓库忽略 `Reference Code/`；新工作树不会自动携带参考目录 |
| 参考缺口 | `src/lib` 子模块 `3bd99127aac44bdfc7ad235840b7a8f47c285880` 未初始化；无 VPhysics/IVP 后端实现树 | 本轮不补下载或承诺完整源码构建；使用接口和调用者解释边界 |

上述为文档修订前的历史工作区快照。其后已将 C02 分组/消费者/准备诊断、C03 movement 关联、C04 代理观测及相关测试/证据保存为检查点 `c10f9a0` 并推送，已创建和切换到 `codex/portal-source-guided-rebuild`。`TestLog/`、参考目录和部分构建产物被忽略，不计入上述 Git 数量；必要日志和旧产物已另行备份。当前状态见[任务 0 基线记录](../../research/portal-official-rebuild/source-guided-baseline.zh-CN.md)。

### 1.2 旧流程暂停，证据保留

暂停旧 C02 准备诊断的一次定向采集、既有 C02/C03/C04 未完成补采安排，以及无新增判别信息的重复验证。历史文档中的“下一步”“待测试”不是当前指令。源码研究、有效离线重放、必要 SDK 验证及设计草案可以继续。

| 既有成果或缺口 | 本计划的处理 |
| --- | --- |
| M1 Portal 机制、C02 REA/native 适配、分组与消费者证据 | 对照新源码后复用；不从零重做，不把 clear 样本外推成支撑/占位/远端获选已通过 |
| C02 后续门位原生准备失败 | 未解决。保留输入封存、firstFailure/cleanup 分离、poisoned 与重启要求；复用同一构建路径时必须解决相关缺口 |
| C03 命令/查询基线与辅助 hull 记录 | 保留已证明的关联；用源码补调用路径，不凭函数相似度重新归因每条旧事件 |
| C04 空代理与无 target 更新基线 | 源码可解释默认配置；仍未证明启用、过滤、接触刷新、反馈和完整生命周期 |
| C05 出口动态实体 | 仍是首版必需缺口；不能因实体自身传送延期而跳过 |
| C06 第 27—29 轮及 signed fall/eye 成果 | 保留功能、身份发现依赖和回归；只对新接入时机补必要验证 |
| C07 身体缺枪、C08 Hook/资源生命周期 | 保留缺口，不将旧门景可见或 brush 恢复记成完整通过 |

证据入口：[阶段结论](../../research/portal-official-rebuild/phase-conclusion.zh-CN.md)、[能力矩阵](../../research/portal-official-rebuild/l4d2-capability-matrix.zh-CN.md)、[源码核实报告](../../research/portal-official-rebuild/2026-12-06-l4d2-source-assessment.zh-CN.md)。这些结论只在其构建、模块、配置与场景范围内成立。

## 2. 任务顺序与文件责任

```text
0 保全完整工作区并建立新代码分支
  → 1 源码/现有实现/证据映射，形成设计草案
  → 2 SDK 审计与必要修正（实现前置）
  → 3 重评旧验证，固定下一阶段接入合同
  → 4 完整局部几何与静态查询
  → 5 玩家接入 + 动态阻挡 + 基本提交：首个机制闭环
  → 6 扩展连续性、身体/武器和可见性
  → 7 门/地图/实体/Hook/渲染全生命周期
  → 8 主观验收与交付
```

任务 1 的设计草案、任务 2 的审计和任务 3 的证据重评可交替推进；不等待所有旧 M2 子项完成才思考架构。依赖某个 native 接口的实现仍受该接口证据门槛约束。任务 4 起的生命周期责任同步实现，任务 7 负责组合验证。现有门景从任务 4/5 接入，基本状态提交从任务 5 接入，不等任务 6 才能体验穿越。

任务 0—3 是下一轮可直接开展的前置工作。任务 4—8 固定交付边界和验收责任；进入各阶段前，由任务 3 维护的合同导出该阶段代码任务单，写明精确文件、已核验签名、测试断言与命令，再开始代码改动。不得在本计划中编造尚未证明的零售函数签名，也不再为此发起一轮全面泛查。

| 文件/区域 | 责任 |
| --- | --- |
| `docs/research/portal-official-rebuild/source-guided-baseline.zh-CN.md`（任务 0 新建） | 分支、完整资产清单、恢复点、参考/二进制身份及本轮差异 |
| `docs/research/portal-official-rebuild/source-guided-contracts.zh-CN.md`（任务 1 新建，任务 3 固定） | R/C 目标到实际源码分支、当前实现、证据、模块合同和验证处置的可复用映射 |
| `docs/research/portal-official-rebuild/sdk-audit.zh-CN.md`（任务 1 新建，任务 2 更新） | 实际 SDK 依赖、声明/布局差异、调用者、证据、修正或保留决定及验证结果 |
| `src/SDK/L4D2/Interfaces/EngineTrace.h`、`src/SDK/SDK.h`、`src/SDK/SDK.cpp` | 优先审计接口声明/绑定；仅修改经核验的实际问题 |
| `src/Hooks/EngineTrace/EngineTrace.cpp`、`EngineTraceBspProbe.h`、`src/Portal/PortalGroupNative.cpp` | 已有 native 边界；与 SDK 一致性核对，保留有效版本保护与适配 |
| `src/Portal/PortalGroupGeometry.cpp`、`PortalGroupPreparation.cpp`、`PortalTransform.cpp`、`PortalPlacementFloorSnap.cpp` | 局部几何、构建与门轮廓；按合同复用纯值能力，不将只读 probe 直接当产品状态机 |
| `src/Hooks/GameMovement/CCSGameMovement.cpp`、`src/Hooks/ServerPlayer/ServerPlayerRunCommand.cpp`、`src/Hooks/ClientPrediction/ClientPrediction.cpp` | movement 覆盖、服务器提交与客户端预测边界；不整体替换 L4D2 普通运动类 |
| `src/Portal/PortalPhysicsProbe.cpp`、`PortalFallWrite.cpp`、`PortalEyeContinuity.cpp`、`L4D2_Portal.cpp` | 代理证据、已验证连续性及现有门景复用；功能依赖与诊断按职责分开 |
| `tests/`、`tools/`、`docs/research/portal-official-rebuild/evidence/` | 复用已有行为用例、解析器和 native harness；只增加能区分新行为的验证 |

表中同一行的简写文件名与该行首个文件同目录。新产品模块的文件和函数签名在任务 3 随已核验合同确定，不能把待取证地址/结构作为既定接口。

## Task 0：保全基线并建立新分支

**Files:** 新建 `docs/research/portal-official-rebuild/source-guided-baseline.zh-CN.md`；读取当前 Git、未跟踪资产、必要忽略资产及旧部署回执。此任务不修改产品源码。

**Interfaces:** 输入为当前完整工作区；输出为可恢复资产清单、来源身份和新分支工作基线，供所有后续任务引用。

- [x] 重查 `git status --short --untracked-files=all`、`git branch -vv`、`git worktree list --porcelain` 与暂存区；逐类区分源码/证据、外部参考和可再生产物，记录当前 HEAD。
- [x] 为已跟踪差异、必要未跟踪文件、原始日志及旧候选产物建立可校验恢复副本并记录路径/哈希；保留原文件。不得 blanket-stage、清理、reset 或用 stash 默默遗漏资产。
- [x] 核对参考树提交和本地改动；对旧 `portal-sdk-2013` 的实际使用文件记录哈希。记录目标 DLL SHA 与已有 REA 证据的对应关系，只有身份匹配的证据直接复用。
- [x] 确认建议分支名未占用后，先按用户后续授权提交/推送完整检查点 `c10f9a0`，再于当前工作区执行 `git switch -c codex/portal-source-guided-rebuild c10f9a0`。未新建 worktree，没有遗漏未提交实现或必要证据。
- [x] 比较分支前后文件清单和哈希，确认旧两分支指针与资产保留；新分支建立时 Git 工作区干净。原本忽略的参考、日志和产物留在原地，另有恢复包。

**通过条件：** 新分支身份明确、当前完整成果可恢复、必要参考可访问；没有丢失未提交代码/证据，没有把参考源码或生成产物批量混入提交。

## Task 1：建立源码、需求与现有资产映射

**Files:** 新建上述 `source-guided-contracts.zh-CN.md`、`sdk-audit.zh-CN.md`；读取原 Spec、现有能力矩阵、12 月源码报告和相关实现。此任务不改 native 调用。

**Interfaces:** 每条记录包含 `R/C 编号 / 源码快照与活跃分支 / 调用链 / 当前实现与 SDK 依赖 / 已有证据 / 未决差异 / 下一判定动作`。证据分为源码、目标二进制、运行、设计推断、主观反馈；接口审计状态为“已确认错误 / 差异待证 / 已验证保留”。

- [ ] 从 R01—R12 和 C01—C08 建立对应行，优先复用已有研究结果；每行明确由谁生产状态、谁消费、何时失效。
- [ ] 根据下表定向读取活跃调用链及 VPC/条件宏，交叉核对两份 Portal 实现；只有本任务涉及的缺口才继续扩大阅读范围。
- [ ] 查本项目调用者，列出真正依赖的接口、结构、虚表槽和状态写入；不能把“参考文件不同”直接记为“当前 SDK 错误”。
- [ ] 形成局部环境、查询消费者、玩家参与者、动态阻挡、提交与视觉的设计草案，显式标记尚待目标版本证明的边界。

下表 `R/` 指 `Reference Code/left4dead2_src/src/`；精确证据与行号复用[核实报告](../../research/portal-official-rebuild/2026-12-06-l4d2-source-assessment.zh-CN.md)及其三份分项报告。

| 主题 | 新源码起点 | 必须区分的责任 |
| --- | --- | --- |
| 原几何、trace 与实体分派 | `R/engine/enginetrace.cpp`、`R/public/engine/ienginetrace.h` | world/list、brush/prop/displacement、实体类型与元数据 |
| L4D movement | `R/game/shared/gamemovement.h`、`gamemovement.cpp`、`terror/terrorgamemovement.cpp` | 活跃内联与 `#if 0` 副本；BBox、辅助 hull、Position、Ground、Step/Stuck |
| Portal 局部环境 | `R/game/shared/portal/portal_gamemovement.cpp`、`portalsimulation.cpp`、`portal_util_shared.cpp` | ownership、局部分组、结果消费、后置 TraceEntity、完整 hull 的适用边界 |
| 物理代理与过滤 | `R/public/vphysics_interface.h`、`R/game/server/physics.cpp`、`player.cpp`、`terror/terrorplayer.cpp`、`R/game/client/physics.cpp` | 六参数 solver、cache 语义候选、双域差异、controller/站蹲对象/模型缓存寿命 |
| 预测与连续性 | `R/game/client/prediction.cpp`、`c_baseplayer.cpp`、`R/game/server/player.cpp`、`R/game/shared/gamemovement.cpp` | signed fall 生产阶段、纠错、命令提交与历史；保留原生 Reset |
| 可见性与呈现 | `R/game/server/portal/portal_player.cpp`、`R/game/client/portal/c_portal_player.cpp`、`c_prop_portal.cpp`、`R/game/shared/predicted_viewmodel.cpp` | 服务端数据可见性、客户端门景、身体/武器副本、真实裁切消费者、TERROR 分支 |

**通过条件：** 所有必需目标均有实现责任和证据入口；下一阶段的 SDK 依赖清单完整，未决项均有具体问题及影响范围，不再保留“继续泛查”的空任务。

## Task 2：SDK 审计与必要修正（产品实现前置）

**Files:** 更新 `sdk-audit.zh-CN.md`；优先审计 `src/SDK/L4D2/Interfaces/EngineTrace.h` 与任务 1 找到的实际依赖；复用 `src/Hooks/EngineTrace/EngineTraceBspProbe.h`、`src/Portal/PortalGroupNative.cpp` 及相应测试。修改范围由已确认问题决定。

**Interfaces:** 不更改调用者已验证的 native 契约来迎合参考头文件。第一个已确认修正项是将旧 SDK 声明与现有 bool adapter 对齐：`virtual bool GetBrushInfo(int iBrush, void* pPlanesOut, int* pContentsOut) = 0;`；它只说明已核验的返回类型，不授权扩大结构访问或改变其他槽位。

- [ ] 核对 `GetBrushInfo` 的已有 AL/bool 二进制证据和调用者，修正当前 `int` 返回声明；保留已正确使用 bool 的 Hook/adapter，避免重复改造。
- [ ] 对 `GetBrushesInAABB` 的 `CBrushQuery&`/额外参数与参考声明差异，先定位目标版本及实际调用者。未经确认不换签名；下一阶段不用的疑似差异记录隔离，不能阻塞无关正确接口。
- [ ] 核对 Ray、trace、物理接口、movement/预测结构及实体生命周期中实际依赖的布局；复用已有证据，缺失项仅做定向 REA。六参数 solver 已验证不等于 cache 字段布局已验证。
- [ ] 保留 `PortalGroupNative.cpp` 中已有 slot 8/14/16/37 适配、版本保护和所有权规则，除非新证据明确否定；不按参考 virtual 重载排列直接重写调用。
- [ ] 对确认的行为变更先建立能够复现差异的用例，再修正并验证；仅声明纠正使用编译与既有边界测试，不增加只比对源码文本的测试。涉及 ABI 的检查必须消费已核验接口，普通 mock 不能冒充零售验证。
- [ ] 运行受影响的已有 runner 和 Debug x86 构建，逐条检查退出码/输出，在审计表记录修正前后与仍隔离的缺口；不部署或进游戏。

**验证入口：** `cmd /c tests\run_engine_trace_bsp_probe_tests.cmd`、`cmd /c tests\run_portal_group_tests.cmd`、`cmd /c tests\run_portal_group_preparation_tests.cmd`，按实际影响选择。native 边界变化另复用已有固定模块 harness，不猜签名。构建命令见第 4 节。

**通过条件：** 下一实现阶段依赖的 SDK/native 边界均为已核验且一致的状态；确认错误已修正，未决差异有隔离范围和解决条件。不是要求全仓库所有 SDK 文件与参考树相同。

## Task 3：重评旧验证并固定接入合同

**Files:** 更新 `source-guided-contracts.zh-CN.md`、`l4d2-capability-matrix.zh-CN.md`、`phase-conclusion.zh-CN.md`；按需追加新阶段任务单到本计划，不覆盖旧原始报告。

**Interfaces:** 输入任务 1 的草案、任务 2 的审计结果和现有 C01—C08 证据；输出下一阶段精确文件、native 边界、纯值类型、状态所有者/版本、唯一写入者、回滚/释放顺序及对应断言。未核验原生字段不得进入可调用合同。

- [ ] 将旧待办逐项归入“已证复用 / 源码已回答，取消重复调查 / 旧候选失去必要性，保留历史 / 仍需运行证明，重设计实验”。每项记录理由与仍保留的 R/C 门槛。
- [ ] 明确 L4D 原生 movement 与门局部查询的边界，覆盖 BBox 以外辅助 hull、Position、四象限 Ground、Step/Stuck、列表 fallback 和后置实体查询；核对返回语义、mask/handle、元数据与恢复规则。
- [ ] 决定玩家代理是否以及何时参与，分别列出原墙过滤、替代碰撞、cache/接触刷新、target 更新、反馈和销毁证据。若采用无代理方案，也必须证明目标配置下物理交互与下一物理步行为；不能把空 controller 观察当 C04 完成。
- [ ] 明确出口感染者/prop 的查询资格、跨门表示与必要响应，不从 owned moveables 自动推导所有实体已覆盖；服务端数据可得性与客户端预测/绘制分别安排。
- [ ] 固定门对几何和 map/entity/portal generation、full-hull 判定、命令重放、基本提交及 renderer 适配合同。普通运动参数保持原状；新旧路径不能同时写同一状态。
- [ ] 复用同一 native 构建路径时，把 C02 准备失败列为候选可用性依赖；先用源码、已有快照和离线工具缩小问题。仍缺精确输入时才准备有区分力的最小新采集，不照搬旧整套步骤。
- [ ] 为任务 4/5 写入确切代码任务单及现有证据链接。纯值行为可先实现；任何缺失的 native 证明只阻止依赖该边界的接入，不阻止独立设计/离线工作。

**通过条件：** 新方案有清楚的可实施边界与最小剩余验证清单；不再被旧“先把全部 M2 做完”的队列绑住，也没有把 C04/C05 或实际接管验收省略。此时才能针对具体未决问题恢复必要的验证。

## Task 4：完整局部几何与静态查询

**Files:** 按任务 3 任务单调整几何/查询模块，优先复用 `PortalTransform.cpp`、`PortalPlacementFloorSnap.cpp`、`PortalGroupGeometry.cpp`、`PortalGroupNative.cpp` 与现有 C02 fixtures；补充相应 `tests/` 行为用例。

**Interfaces:** 消费已审计 native adapter、不可变门对几何/版本与原几何提取；输出带明确来源及完整消费语义的局部查询结果和有所有权的模型资源。纯查询不直接提交玩家状态。

- [ ] 统一 render/collision frame、实际门轮廓与贴地校准来源；用斜面、门面内旋转夹具证明校准不把门无条件改回竖直。
- [ ] 先补能区分中心射线与完整 hull 的擦边/占位用例，再实现任意姿态下的几何查询；对 Portal 辅助函数已知 ray-only/AABB 限制显式适配。
- [ ] 覆盖承载面、孔径边界、入口/出口静态几何及目标场景中的 static prop/displacement；结果须满足内容、法线、表面、命中对象及 Ground/Position 实际消费合同。
- [ ] 使用支撑提前退出、Position 重叠/有效 handle、remote 最终获选、窄边界等阳性与反例验证，不能只用 all-clear 或计数相等作为通过。
- [ ] 保留准备失败注入、输入封存、poisoned 重试和所有权检查；复用旧失败路径时先解决适用缺口。生命周期失效后拒绝旧模型查询。
- [ ] 运行相关纯值、既有 native 查询及离线重放；接入现有 renderer 作为早期显示，保持原 BSP 写入次数为零。

**通过条件：** 新查询具备完整 hull、结果消费者和静态几何语义；失败/释放边界明确。此阶段通过仍不代表 movement 接管或 C04 通过。

## Task 5：玩家、动态阻挡与首个机制闭环

**Files:** 任务 3 确定的局部环境/玩家参与模块；现有 GameMovement、ServerPlayerRunCommand、ClientPrediction 边界及相关 tests。现有 probe 继续作为观察能力，不自动转为产品控制器。

**Interfaces:** 消费任务 4 查询与任务 3 的参与者/状态合同；提供真实玩家运动接入、两端动态阻挡、基本跨面提交和明确退出行为，仍保留原生普通运动。

- [ ] 覆盖实际 BBox、辅助 hull、Position/Ground、Step/Stuck、列表与 TraceEntity 消费路径；比较未进入门环境的普通运动与基线，禁止整类移植 PortalGameMovement 改变 L4D 手感。
- [ ] 实现并独立验证 C04 所需过滤、接触更新、target/feedback 和寿命；非参与者碰撞不受影响，下一物理步不能将玩家拉回原墙。无代理设计按任务 3 的等效行为证明执行。
- [ ] 接入固定/移动感染者和物理物体的正确阻挡，覆盖类型差异、必要响应、删除及索引复用；不要求它们自身传送，也不能以“没刚体”跳过角色。
- [ ] 接入最小必要的位置/速度/角度提交及已验证 fall/eye 能力，测试同命令重放只提交一次；新旧 BSP/相机路径不得同时驱动玩家。
- [ ] 离线和候选客观检查通过后，提供最小实机包：进入、停留、退回、完整穿越、出口静态/动态障碍、下一物理步与非参与者对照。候选身份、预期事件和停止条件必须具体。

**第一个机制验收点：** 原 BSP 不变；玩家可在门洞中停住、退回，完整 hull 受入口/出口几何及实体正确阻挡，穿越后不会被物理系统拉回。沿用现有门景和连续性能力，空门瞬移或静态射线成功不算通过。正常朝向组合后续仍须完成完整矩阵。

## Task 6：完整连续性、身体、武器与可见性

**Files:** 任务 3 固定的提交/预测/渲染接口；复用 `PortalFallWrite.cpp`、`PortalEyeContinuity.cpp`、`PortalViewReorientation.cpp`、`L4D2_Portal.cpp`、`CustomRender.h` 及现有视图/模型 Hooks；相应行为与场景测试。

**Interfaces:** 共用任务 5 的门版本、参与状态和提交身份；分别处理真实玩家、身体/武器渲染副本、viewmodel 和相机预测历史，不能以一个 ghost 概念替代所有责任。

- [ ] 迁移同命令状态生产/通知/读回和历史合同，复用第 27—29 轮证据；按新时机验证 signed fall、位置/速度/命令角、眼位和原生插值纠错。保留功能身份发现依赖，不为消除跳变关闭 ResetLatched。
- [ ] 补齐墙—墙、地—墙、墙—地、地—天花板、斜面及绕门法线旋转的双向、停留退出、高速与循环场景；记录实际速度/容差，不通过大推位或调宽阈值掩盖错误。
- [ ] 区分服务器 PVS/实体数据可得性与客户端 world lists/可见 leaf；验证远端动态实体既能正确阻挡也能正确显示。
- [ ] 实现身体和当前武器 worldmodel 的两侧表示与裁切，覆盖切枪、附件和骨骼；验证实际渲染消费者，不只实现一个未被调用的 clip getter。
- [ ] 验证第一人称 viewmodel 与主视角连续性，按 TERROR 活跃路径适配；递归视图、早退和资源重建后恢复 RT、clip、stencil/depth 与第三人称标志。

**通过条件：** R06—R08 的显示与连续性要求成立；“身体可见但缺枪”被实际解决。光照/HDR 观察限制不能豁免几何、眼位或武器跳变。

## Task 7：完整生命周期与退化场景

**Files:** 门管理、参与者、物理/渲染资源与 Hook 安装/解绑实现及对应测试；依任务 3 的所有权合同，按实际修改登记精确文件。

**Interfaces:** 覆盖任务 4—6 所有资源和状态，提供对门、地图、玩家实体换代一致的失效/释放规则；不允许旧 generation 继续访问 native 对象。

- [ ] 验证玩家占用期间重放、替换、关闭、断链和重配对，行为依据参考机制与目标适配；不得默认禁止操作或强推玩家作为完成标准。
- [ ] 覆盖换图、死亡/重生、实体删除/索引复用、部分初始化失败、模型创建失败与各层提前退出；分别记录碰撞模型、代理、渲染副本、材质/RT 及 Hook 的寿命。
- [ ] 非平整/重叠放置、梯子、水中、倒地/挂边/受控等非核心状态满足不崩溃；正常有效放置的出口障碍继续严格验收。
- [ ] 验证正常退出和卸载恢复；现有进程寿命 Hook、FreeLibrary/重复注入限制逐项处理，不因模型销毁平衡宣称 Hook 已解绑。

**通过条件：** R09/R11 及资源释放要求通过，生命周期缺口有真实闭合证据；不会在新路径失效时隐式启用 whole-brush 清空作为 fallback。

## Task 8：验收、旧路径退出与交付

**Files:** 更新新合同、SDK 审计、能力矩阵、阶段结论、README 与本计划；保留历史研究和回归入口。旧运行路径只在替代能力验证后按明确清单退出产品接线。

**Interfaces:** 输入任务 4—7 的构建/模块/配置/场景证据；输出 R01—R12 逐项结论、O01—O03 独立状态、已知限制、运行/回滚说明与可复核交付身份。

- [ ] 汇总下表对应的客观证据，检查原 BSP 零写入、完整 hull、普通运动、动态阻挡、重放、生命周期和视觉恢复；缺项不能以整体“感觉正常”覆盖。
- [ ] 提供简短主观验收包，由实施者负责自动采集与归因，用户反馈卡/跳/粘、速度、身体/枪支和半穿门手感；不要求用户选择 Hook/offset。
- [ ] 只在替代路径满足相应责任后移除旧 BSP 写入、重复物理写入和旧相机补偿接线；保留可恢复旧基线及必要证据，不按文件名前缀删除功能发现依赖。
- [ ] 对 O01 HDR、O02 手电、O03 投掷物分别记录观察/纳入/延期，不让其阻塞主线；交付记录真实通过项与限制，不承诺尚未验证场景。

| 需求 | 负责任务 | 必需验收内容 |
| --- | --- | --- |
| R01 局部碰撞 | 4、5 | BSP 零写入，孔径外碰撞，入口/出口完整几何 |
| R02 任意姿态 | 4、5、6 | 非轴对齐和门面旋转，所有正常组合双向通过 |
| R03 L4D 运动 | 2、3、5、6 | 普通参数/基线不变，局部辅助与传送变换单列 |
| R04 半穿门/穿越 | 5、6 | 步行、蹲伏、跳落、倒退侧入、停留退出、高速循环 |
| R05 实体阻挡 | 5、7 | 角色/物理物体、移动响应、删除和索引复用 |
| R06 连续性 | 5、6 | 同命令状态、眼位/角度/viewmodel、预测幂等 |
| R07 身体武器 | 6、7 | 当前武器、两侧表示/裁切、切枪与资源换代 |
| R08 渲染资源 | 4—7 | 保留门景/近裁剪，递归、早退、关闭/换图/卸载恢复 |
| R09 门生命周期 | 3—7 | 占用期间正常门操作、断链重配、旧版本失效 |
| R10 贴地校准 | 4、5 | 实际轮廓一致，墙根校准，斜面/roll 不被重置 |
| R11 退化场景 | 4、7 | 不规则放置、特殊状态、失效引用不崩溃 |
| R12 可演进/复核 | 0—3、8 | 接口/所有权清晰，实体扩展接缝，偏离证据与迁移记录 |

## 3. 验证恢复规则

每个新问题先查源码与现有证据。源码可以直接回答的语义不重复做探索性逆向；目标模块身份匹配的已证接口直接复用。只对仍影响新方案的差异发起 REA，缺失 VPhysics 后端时明确问题边界，不自制替代逆向工具。

需要运行证据时，先写清“待判问题—候选改动—正反场景—预期观察—停止条件”，再提出测试。用户实测按“开始 / 操作 / 停止”分段，所有游戏控制台命令以 `;` 结束，包含构建身份、配置、日志位置和恢复方法。旧部署回执不能证明当前进程加载身份。

C02 原生准备失败只在相关路径被继续采用时成为该候选的必需排障项；若换掉候选，应记录旧故障为何不再适用，并验证新路径的构建/失败/释放。C04 与动态实体门槛始终保留，不能靠替换实验名称绕过。

## 4. 检查命令与完成记录

以下命令是后续实施的验证入口，本次文档修订不执行构建或游戏检查。按影响运行对应 suite；每条分别检查退出码与断言输出，不能只看最后一条成功。

```powershell
cmd /c tests\run_engine_trace_bsp_probe_tests.cmd
cmd /c tests\run_portal_group_tests.cmd
cmd /c tests\run_portal_group_preparation_tests.cmd
cmd /c tests\run_portal_movement_probe_tests.cmd
cmd /c tests\run_portal_consumer_probe_tests.cmd
cmd /c tests\run_portal_physics_probe_tests.cmd
cmd /c tests\run_portal_transform_tests.cmd
cmd /c tests\run_portal_placement_floor_snap_tests.cmd
cmd /c tests\run_portal_eye_continuity_tests.cmd
cmd /c tests\run_portal_fall_write_tests.cmd
python -m unittest discover -s tests -p "test_portal*.py"
& 'D:\Program Files\Microsoft Visual Studio\2022\Community\MSBuild\Current\Bin\MSBuild.exe' 'src/l4d2_base.sln' /p:Configuration=Debug /p:Platform=x86
git diff --check
```

新行为需加入能够失败再通过的具体用例；现有 probe 测试不自动证明新产品实现。涉及 native 的验证记录模块 SHA、适配版本与场景；涉及主观体验的验证记录候选和配置。旧二进制/输出先保全，构建不等于部署。

**当前完成边界：** 源码原则、旧流程暂停与新计划已落实；任务 0 的保全、旧分支提交/推送和新分支建立已完成，见基线记录。任务 1—8 尚未执行，SDK 未修正，不提升 M2/C04 或产品验收状态。
