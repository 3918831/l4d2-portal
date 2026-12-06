# C02：真实地图官方分组只读候选

2026-10-25 实测更新：[官方分组第一轮](c02-group-round1-analysis.zh-CN.md)已完成分析。真实查询接线、限定范围的来源/表面、手动停止和门位失效释放符合预期；远端最终阻挡、外层消费、地面/占位阳性及 C04 仍保留。下文交付记录中的待实测状态保留为历史。

2026-10-25，`codex/portal-official-mechanism`。承接 [官方分组实验](c02-official-groups.zh-CN.md)，用户授权将分组接入真实地图、补齐来源/表面/生命周期。

## 本轮实现

`portal_group_probe start blue|orange;` 固定入口侧和本轮门位，读取未修改 BSP 快照，构建 world / wall / tube / hole / remote 五组。原 BSP、原查询返回和玩家代理不写入；关闭 BSP phase1 时原分支的 traversal simulation 本身也受 `ShouldRunTraversalForCollisionState` 限制。

- `PortalGroupGeometry` 是值模块，保留 brush、原 plane/side、box face 与生成裁剪面标签，输出闭合顺时针 polyhedron。仍采用已验证研究内核，不宣称与官方 float ClipPolyhedron 逐位相同；退化、不完整/超限输入拒绝建模。
- `PortalGroupNative` 复用已由 REA 核实的 frozen slot8/14/16/37。组内 convex 一次编译，明确空组。remote 保留出口世界模型，通过官方刚体 pose 查询；另外的变换值副本仅用于来源候选计算。
- `PortalGroupPolicy` 按官方环境选择规则处理 tube startsolid 例外、远端 hole 资格与入口 back-surface 元数据回填。raw native traces 与 candidate trace 分开，未实现 outer force/replacement 阶段。
- `PortalGroupProbe` 复用 C03 实际 direct/list 查询与辅助调用的上下文、重入抑制、按站点采样配额。hook 不建模、不写磁盘、不等待锁；每次采样后核对原 Ray80/trace84 未变。
- 入口/出口、客户端/服务端共四份原引擎 back-surface 查询，立即复制名称；主日志、`.groups.jsonl` 和配套 C03 `.jsonl` 一起保存。

## 碰撞来源与表面

原 `weapon_portalgun.cpp` 放置过程给视觉门位加了法线方向 0.5 单位。本轮保留 render frame，同时由原引擎沿门法线的真实命中点建立 collision frame；双域命中位置须相差不超过 0.125、法线匹配、距离门位不超过 4 单位。这个步骤只确定采集模型的平面，不更改游戏门位。

表面名/contents/surfaceProps/flags/entity 来自原引擎的 **入口 back-surface trace**，按已核对的官方选择合同回填，不冒称 native 每个裁剪面自带材质。每组的 native 字段完整保留。几何来源使用法线与 hull 接触面兼容性给出候选（距离阈值 0.125）；重合刷、bevel、startsolid/allsolid 不能强行归为唯一原面，输出多候选或 unavailable。候选是追踪证据，不是原引擎选择 brush 的确证。

brush-only 仍缺 displacement、static prop、活动实体；每个文件头明示。出口候选 clear 不能据此认定出口所有物体都不阻挡，也不能批准真实替换。

## 模型生命周期

显式 start 创建自有模型；stop、30 秒超时、容量、本地玩家变化、门移动/关闭、地图 generation 变化及换图结束观察，先释放再保存值记录。门位改变不热重建，需要新 start。保存失败保留 pending 缓冲，可 stop 重试。native fault/护栏破坏导致所有权不确定时隔离，不猜测释放，要求重启。

模型生命周期属于 C02；C04 的玩家代理/接触过滤/生命周期门槛独立保留。本轮不启用代理，不验证实体过门。

## 诊断与证据分级

每次 start 另有 22 条清楚标注 synthetic 的真实地图诊断 Ray（双域各 11 条）：中线穿门、门中占位、退出、四边阻挡、四条薄 tube。它们用于原墙与组环境的差异观察，**不算实际玩家移动覆盖或“已能在门中站住”**。每条查询另外记录 `coverageGaps`（1=入口 world、2=入口 wall、4=出口 world）与 `spatialCoverage`。对加 0.125 padding 的 sweep AABB 做半空间裁剪，验证相关部分位于官方各组的候选 AABB；出口先逆变换这个保守包围体。全程固定大小值计算，不在 hook 建模。覆盖不保证时仍保留原始观察，但分析器报 partial，不能把 clear 解释为已排除 BSP 障碍。该标记不替代 displacement/实体等类型覆盖。

玩家实际查询必须能通过 seq/command/tick/域/调用点/Ray/trace 与配套 C03 文件关联。

`tools/analyze_portal_group_probe.py` 验证格式、模型拓扑/来源引用、元数据回填、每组选择、原记录、配套 C03 身份、采样计数、模型释放平衡。报告永远 `replacementApproved=false`。模型 clear 与原墙命中是此实验的预期差异之一，不要求所有结果相等。

## 离线验证与交付

- C++ 几何与上一轮 9 个冻结场景的顶点集合交叉比较（固定 0.0002 阈值），通过。
- 使用同一 C++ 几何和 DLL 原生适配器隔离执行：63 模型、157 样本、1,099 原生查询、383 判定全部通过；创建/释放平衡。输入 digest `8d25b63e88707f09a0687f516f143347013b74b34a3b43761ead130e6fac2620`。
- 源码/冻结模块/API 证据继承前轮，不重复编写逆向工具。新策略已写入根 `AGENTS.md`，`CLAUDE.md` 引用；需要新二进制分析时使用 REA。
- 首次整包构建由于多项目相对中间目录解析失败，保留失败日志；后续用绝对目录串行构建。最终构建/回归/审查/部署身份另附交付记录。

下一步是 [第一轮游戏采集](c02-group-shadow-game-capture.zh-CN.md)。先验证真实地图上的分组、表面和停止/释放行为，再决定是否进入最小查询替代原型；不因本轮离线通过而宣布 C02/M2 或官方物理复刻完成。

## 独立审查与决定

一次独立审查指出旋转采样立方体可越出官方构建范围（45° 门、(-80,90,0) 附近障碍）；已用 C++ 失败例及 Python 分析器误报 complete 失败例验证，加入逐条空间覆盖证明后转绿。不扩大官方几何范围，不忽略潜在漏检。无另列 minor。

保留决定：使用现有 official checkout 并保留未提交资产；REA 策略针对逆向分析，正常实现和验证代码仍需编写；门位改变结束采集而非热交换；研究裁剪内核不宣称官方数值逐位同构；碰撞 frame 取原引擎表面，视觉 frame 单独保存；构造诊断与真实 movement 严格分开。代价分别为不混合提交、REA 不可用时无自制替代、需重新 start、数值边界仍需后续验证、非平面/双域不一致时拒绝、不能用构造 Ray 证明真实穿越。

审查未判断项：实机换图/门重放/线程/性能留给本轮实测；冻结 ABI 沿用既有 REA 证据且启用前核验模块；C04 与真实 replacement 明确后续；创建/释放计数相等仅证明调用平衡，不证明 native allocator 无泄漏。

## 最终交付记录

- 候选 build：`pe-6ADCDD46`；DLL SHA-256：`cb2f180a9f4133dc5dc3e43696eb441d044c90b8f0a9a7a126b3c29b0e3be9eb`。
- 9 组相关 C++ runner、91 项 Python 测试通过；同一内核原生复核 1,099 查询/383 检查通过。独立审查的 1 项空间覆盖问题已完成失败例→修正→通过，无另列 minor。
- Debug x86/v142 solution 构建成功；最终 DLL 单独链接到 `src/DebugC02GroupsCandidate/`，保留其对应 PDB，Launcher 使用已通过的 solution 产物。构建保留 MSB8028 共享中间目录提示；最后关闭增量链接另有 LNK4075，均未作为通过证据忽略错误。
- 已于 2026-10-25 00:32（UTC+8）确认游戏未运行后部署 DLL/EXE/PDB，目标 SHA 全部一致；未启动游戏或注入。需重新启动并从主菜单加载。
- 封存包 `.superpowers/artifacts/c02-group-shadow-2026-10-25/` 的 `manifest.json`、`deployment.json` 和 `evidence/` 保留源码身份、目标哈希、回归及 native 输出。319 份既有源码/策略基线无丢失，仅本轮授权接线/策略的 9 个旧文件发生变更；BSP ref 仍为 `f32267b7a16ce56b4505305fb97f44d4b25584e9`。未混合提交或清理既有成果。
- 游戏实测未进行；本轮交付是只读候选，C02/M2/C04 总门槛不提升。
