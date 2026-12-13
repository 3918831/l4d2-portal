# Task 5 实采与卡顿分析（2026-12-11）

## 结论与处置

pe-6B1AF443 两轮都完整结束；已归档原始 participant JSONL 两份、生产 JSONL 和 traversal 四个文件，并逐一核对哈希。用户报告靠近两门时明显卡顿和频繁 `Scene too complex. Exceeded threaded render data budget!`。采样路径确有很大的额外工作与集中执行问题，不能仅以“诊断版本”将明显卡顿视为无须处理的正常现象；本轮只做采集调度减峰，保留渲染预算与产品运动行为。

**用户于2026-12-11补充确认：停止采集后恢复流畅。** 这是针对旧候选 pe-6B1AF443 的体验反馈，与采样路径已确认的集中开销相吻合，支持将本次明显卡顿优先归为采集期性能问题。它不是帧耗时测量，也没有说明警告是否随停止一起消失，不能据此认定该警告就是卡顿的原因。本次没有新的 condump，traversal 不接收引擎此类 Warning，旧候选又没有每条采样的帧号/耗时。此反馈不构成新减负版的实机验收，无需为确认停止后的表现重新进游戏。

## 客观采集结果

| 项目 | 蓝门入口 | 橙门入口 |
| --- | ---: | ---: |
| 完整记录 / 有效值 / 原始缓冲区不变 | 68 / 68 / 68 | 80 / 80 / 80 |
| Server / Client 记录 | 40 / 28 | 47 / 33 |
| Static 记录 | 57 | 67 |
| Ground-value / Position-value | 4 / 7 | 6 / 7 |
| 模型创建 / 释放 | 400 / 400 | 411 / 411 |
| 结束原因 / restartRequired | timeout / false | timeout / false |
| 报告的 model-query 计数下界 | 21,428 | 28,478 |
| 单次根命令执行最多记录 | 8 | 8 |
| 同 command number 双域合计最多记录 | 15 | 15 |
| 同 command number 双域计数下界峰值 | 4,740 | 5,384 |

计数下界合计 **49,906**：Ground 四象限值消费者仅在结果里保存最后一个子查询的计数，因此没有把它冒称完整原生调用总数。单次根命令执行的 8 条是实际观察；按 command number 合并双域的 15 条没有帧号证据，不能直接宣称位于同一渲染帧。

生产输入另完成48/48基础静态查询和6/6地形查询，811/811模型、198/198提取资源；挂载身份和两色draw-pose成立。这是当前输入和采样执行证据，不自动闭合几何等价、实际 native trace 替换或 C04。

两域 static/Ground/Position 均有记录，但14个 Position 返回均为 INVALID handle，属于**不重叠**证据；不能当作正向占位阻挡。实际原结果与 canonical 原 trace 在本分析选择的 fraction/contents/solid/left/surface/entity/hitbox 字段一致，未声称每个 scratch 字段逐位相等。

完整结果：[归档清单](evidence/task5-participant-capture-2026-12-11/archive.json)、[统计与三条待查输入](evidence/task5-participant-capture-2026-12-11/capture-statistics.json)、[蓝门](evidence/task5-participant-capture-2026-12-11/participant-0.json)、[橙门](evidence/task5-participant-capture-2026-12-11/participant-1.json)、[生产结果](evidence/task5-participant-capture-2026-12-11/production-analysis.json)。

## 警告的证据边界

复用[之前的渲染警告分析](task4-shared-render-ab-analysis.zh-CN.md)：旧 Task4 的三份 condump 包含同一历史中的100条警告，早于本轮 Task5 观察器；不是三批300条独立事件。

参考树 `materialsystem/materialsystem.vpc:83` 将 `cmatrendercontext.cpp` 纳入目标；`CMatRenderContextBase::MarkRenderDataUnused` 在帧开始判断当前渲染数据栈超出期望预算，`ExecuteNTimes(100, Warning(...))` 后继续交换并清理栈。该分支没有直接停止游戏、丢弃场景或报告分配失败。参考阈值 `1600*1024` 与四倍虚拟保留是**源码事实**，未重新认证为当前零售数值，不据此修改预算或关闭多线程渲染。

当前观察器没有新增 RenderView/动态渲染网格分配代码；已证开销是同步模型查询、重复身份/上下文检查和输入/结果的 `_commit`。各部分耗时占比尚无测量，不能把警告归因于某一个步骤，更不能保证下一次绝无 freeze。

## 轻量缓解及其限制

在 `PortalParticipantProbePolicy` 和有限观察器内实现：

1. 所有类别/双域共享每帧一条上限；采样**完成后**至少间隔250ms，再保留原类别/近远/hull限额。
2. 优先轮换两域；若另一域没有合格请求，1秒后允许回退，避免整个采集停滞。冷却期跳过非根作用域的昂贵检查，同时保留无效嵌套作用域遮蔽，不能借用外层票据。
3. 记录每条 frame、开始/完成毫秒、输入刷盘、查询与输出、保持性检查与刷盘及总微秒。单条达到50ms后，**完成该条并停止后续采样**，随后正常退休 owner；原因 `slow-sample`，不等同于 poison。
4. 补充 `[PortalParticipant]` 文件/控制台摘要白名单。此前该前缀只在控制台可见，导致本次 traversal 缺少开始/停止摘要；不是采集 JSONL 缺失。

仍保留每条输入和完整 post-bake 模型在原生工作前的持久化、原缓冲区保持性及全套身份/owner检查。原生查询和磁盘提交在进入后**不能被此机制中断**，50ms是完成后的停采阈值，不是硬实时执行上限。新代码也不消除一次400余模型准备所需的启动成本。

针对性验证：原跨域同帧接受问题先复现 RED；新11组帧上限/间隔/轮域/限额/慢样本停止/时钟回绕/命令规则通过。摘要白名单 RED/GREEN 通过；分析器7项通过，兼容本次无timing的原格式。Debug x86 完整增量构建通过（触发既有 convar.cpp 的5条C4355警告），最终源码增量构建0错误/0警告。未重新跑无关原生回放或完整旧测试集。

减负版 **pe-6B1B8CFE**，SHA `37befde5a9adb7f118aa871e4e0623fef88a828b7cbbd3ccf863497ad430c055`，已准备到 `.superpowers/artifacts/task5-participant/pe-6B1B8CFE/` 并安装；[交付核验](evidence/task5-participant-capture-2026-12-11/verification.json)、[安装备份](evidence/task5-participant-capture-2026-12-11/deployment.json)。agent 没有启动/注入游戏、提交或推送。**运行态改善尚未复测，本轮无需重采。** 后续真正需要新运行数据时，使用新候选顺带查看 timing 和停采原因；原三阶段操作仍适用，`slow-sample` 时不要立即反复 start。

## 后续 Task5 队列

本轮124条 static 对照中，22条只有 clear/Position trace 的表面元数据差异；另有橙门3条需保留的 Tube/contact 差异：seq41（server BBox）、seq49（client BBox）fraction为0与约0.0283286；seq42（server-loop）候选命中而原 trace clear。三者选中 item/model322，group=Tube、kind=Generated，不能直接当成已预期的门洞差异或扩大容差忽略。完整 native 输入已封存，下一步先按现有 Tube/owner 证据做离线定向回放/归因，无需用户重做整轮。

原始缓冲区148/148不变，所以上述差异**没有用于本次玩家移动**。Task4实际 native 消费者项、Task5整体、动态阻挡/C04、历史准备故障及正式穿越/R08继续开放。旧广泛采集队列保持暂停。
