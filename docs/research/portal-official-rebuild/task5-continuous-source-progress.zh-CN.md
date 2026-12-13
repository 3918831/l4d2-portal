# Task 5：持续静态来源与入口环境（2026-12-11）

本单元完成独立来源的代码接线和入口环境的离线验证。新 DLL **pe-6B1BFB87**（SHA `3db569ad0a1e36a9ba771822b6f91749fcd1a2b1a6c4e240b4328c74bb495f7c`）仅在 `.superpowers/artifacts/task5-source/pe-6B1BFB87/` 封存，**未安装**。游戏目录仍为减负版 pe-6B1B8CFE（SHA `37befde5a9adb7f118aa871e4e0623fef88a828b7cbbd3ccf863497ad430c055`）。本轮没有游戏启动/注入、提交/推送或新游戏测试要求；持续收集和新入口接线尚未取得运行态证据。

## 来源与寿命

新树 `src/game/shared/portal/portalsimulation.cpp:229–290` 的 `MovedOrResized` 在更新门位时清理本地/链接碰撞后重建；旧树 `MoveTo:200` 同样按变化更新。沿用[活跃编译路径与迁移合同](source-guided-contracts.zh-CN.md)：这是 Portal 机制参考，不是 L4D2 原生已实现的 simulator。新树仍为 `c6e36f88f0ce10ee115451060d56d3efe0b46c82`，本单元没有新增 native ABI 或 REA 地址。

- `PortalProductionSource` 接管实际 BSP/prop/displacement 读取、冻结模块检查、挂载身份、模型 pose、校准和输入发布。`PortalProductionProbe` 只保留控制台命令转发；frame、模型观察、门变更、placement/render 和 shutdown 调用已转到独立来源。几何收集主体沿用原实现。
- 持续模式默认关闭。显式启用后，在门对稳定且完全打开时收集；每帧最多推进一整侧，完成两侧才发布。真实门操作先撤销，即使新旧 pose 相同；实时 pose/map 检查作为额外保护。未变化时复用输入，失败不会对同一代逐帧重试，重新放门或显式请求才重试。换图停止模式并撤销输入。
- `PortalProductionJob` 保存纯值和发布 Ticket，不保存跨帧的 view、model、collide、reader 或 filter 指针。`Collect` 在当前调用内重新借用读取器；前后 live 检查及收集检查点拒绝变化。半完成、异常、撤销、未知校准和缺类均不发布；poison 不可通过新 Begin 解除。
- 连续收集不执行旧有限诊断的48条基础和地形 oracle 查询，也不准备 query models；需要模型的消费者通过下面的入口环境按需准备。有限诊断仍保留原对照路径和旧 `portal-production-2` 格式。连续来源日志使用独立 `portal-production-source-1`，不能拿零查询日志冒充有限诊断通过。
- 收集超时在帧间检查30秒；一侧或单次 native 调用仍同步执行，受既有几何/分配数量上限约束，**不是硬超时或已证帧时限**。尚未实测连续重建耗时；没有宣称消除了卡顿。文件保存失败撤销发布，native 失败传播 restartRequired。

## 模型与实际入口

`PortalProductionEnvironment` 内只有一个长期 `PortalStaticQueryOwner`。`Select(Lease,entry,current,persist)` 验证源输入后，自己调用 `ProductionSnapshot::Build(input,entry)`；调用者不能只改一个 entry 标签来冒充另一方向。源版本和模型发布版本分别记录；模型版本使用进程内唯一、单调的序号，同一源输入换入口时先退休、再封存 post-bake 值、再 Build/Publish。同一输入和入口直接复用，不通过重建 owner 绕过版本或 poison。

查询同时检查源 Lease、模型发布版本、真实入口及原有 Gate/Ticket、完整 handle、domain、command。持有旧输入只允许保留证据，不保持查询资格。回调中撤销会拒绝结果，native 查询栈内退休仍延后释放；同步查询内的 Select 返回 Busy。Ground/Position 继续调用现有值算法。成功仍最多是静态/消费者值，不是静态+动态的完整原生 trace。

有界 participant 观察器已经改用此环境，原参数/缓冲区保全、canonical 对照和减负节奏保持。新 `portal-participant-2` 在 native Build 前保存 `entry-binding`，明确 sourceMap/sourcePair 和 queryMap/queryPair；snapshot 使用后者。分析器兼容旧 schema，并拒绝缺失、错入口、错版本或顺序错误的新 binding。产品参与者进入/退出选择、动态阻挡、trace 回填仍未启用。

## 验证与保留

[机器记录](evidence/task5-continuous-source-2026-12-11/verification.json)列出构建、源码封存、旧证据和检查结果；原始输出位于 `.superpowers/sdd/2026-12-11-portal-task5-query-entry.zh-CN/continuous/`。

- Job：先缺模块 RED，后 **10组**通过，覆盖两侧事务、失效/异常/撤销/poison、重入和完成后不再收集。
- Environment：先缺模块 RED，最终 **14组**通过，覆盖实际入口与伪造票据方向不一致、复用/切换/A→B→A、跨实例唯一性、失败持久化零 native Build、查询中退休/选择、线程、源失效与 sticky native failure，以及 Ground/Position 接线。
- 分析器：新 schema 先 RED，后 **9项**通过；旧蓝/橙 JSONL 的68+80条记录仍无结构问题、清理平衡。它们没有新 binding 或新运行态证据，不把旧采集升级成当前 DLL 验收。
- Debug x86：**0错误、0警告**。首次提取时把旧文件换成LF/去掉部分BOM，导致编译词法错误；已恢复原文件编码/换行，仅保留预定的 ASCII 调用点替换，再通过构建。失败日志保留，不能归咎原工程。独立测试的已知 C4324 对齐提示单独保留。
- [Tube归因](task5-tube-input-progress.zh-CN.md)的124/124、15对照、811/811，以及更早所有 RED、raw、REA、包、安装备份继续保留；本轮未重复这些 native replay 或捕获。

## 后续 Task 5

下一项是两端动态实体查询/过滤及与静态结果合并：先复用 C05/EngineTrace 源码和已核验入口，逐类型处理 custom/VPhysics/BSP/OBB/hitbox/BBox，特别是没有刚体的感染者。新 native 边界仅在缺证时用 REA；原 filter/mask、完整实体身份、删除/serial复用、客户端远端数据不足与必要响应分别证明。随后闭合 C04、参与者选择、唯一跨面提交和原生消费者物化，再形成有明确操作的候选。**完整Task5、Task4实际native消费者项、C04、历史准备失败、地形深占位和正常穿越/R08均未完成**；不重复已完成的Tube/门后A/B采集。
