# C02 真实地图官方分组只读对照实施计划

> **For agentic workers:** 用 superpowers:executing-plans 在当前分支执行，最后一次独立审查。用户已批准上一轮报告§6及本轮范围，不重复请求目标批准。

**Goal:** 用当前门位和完整原 BSP 的只读快照构建官方分组，将双域真实 movement Ray 输入自有模型，记录碰撞来源/表面与生命周期，原查询返回不变。

**Architecture:** 独立 PortalGroupGeometry 值模块移植已验证的分组/显式 polyhedron 规则；PortalGroupProbe 复用 C03 上下文与抑制重入机制，通过已验证 slot8/14/16/37 构建与查询；PortalGroupCapture 序列化持有值、PortalGroupPolicy 处理选择/生命周期与表面来源。仅显式 portal_group_probe start blue|orange 启动。

**Tech Stack:** C++17/v142/x86、Python 分析器与离线对照；已冻结 L4D2 接口及本地 Portal 源码。

**Spec:** `docs/research/portal-official-rebuild/c02-official-groups.zh-CN.md` §6和当前用户指示。

## Global Constraints

- 原地 `codex/portal-official-mechanism`；BSP ref `f32267b7a16ce56b4505305fb97f44d4b25584e9` 保持。变更前源码/policy 已复制到本计划 scratch baseline；保留所有既有 dirty 资产，不混合提交/清理。
- 不写原 BSP、不替换原 trace、不启用代理/碰撞过滤。C04 单独保留。
- C++ 初版承接已验证的有界 halfspace/topology 内核；明确不是官方 float ClipPolyhedron 数值逐位移植。异常/退化/容量溢出应拒绝，不作为空组。
- Native ABI 必须已有目标证据；如需新增逆向，用 REA，不另写分析工具。该要求写入 AGENTS.md，并由 CLAUDE.md 引用。
- 门位冻结到本次采集；门改变/关闭、map generation、玩家身份改变、timeout、stop 均停采集、释放自有模型、保存值记录。native fault 所有权不确定时隔离并要求重启。
- 表面由原引擎 backbrush trace 取得，名字即刻复制；记录入口/出口两域、brush/plane/side来源及生成面标签。无法确认的映射显式 unavailable/ambiguous。NPC、static prop、displacement 覆盖不能静默宣称完成。
- 仅准备测试者可审阅的候选及明确步骤；构建验证后按既有部署授权检查游戏进程、封存并部署，测试者从主菜单重启。游戏命令均带分号。

## Task 1：C++ 几何、来源与值合同

Files: `src/Portal/PortalGroupGeometry.h/.cpp`, `PortalGroupPolicy.h/.cpp`, `tests/PortalGroupTests.cpp`, runner。
Interfaces: frame/plane/brush/piece/group值；`BuildGroups(brushes,frame)`、`Link(exit,entry)`；每片保留 source brush/plane/side 和 cut-kind。`Select` 消费真实组 trace 和 backbrush metadata；`Lifecycle` 明确 prepared/active/pending/poisoned。

- [x] RED：四类朝向、四片墙/tube/hole尺寸、Source左右变换、空组/无效拒绝、闭合顺时针拓扑和来源；tube startsolid例外、remote资格、元数据保持、失效/保存重试/线程关口。
- [x] 实现并交叉对照上一轮 numeric fixtures；同一 C++ 核心用于 DLL 与离线 native 验证。
- [x] GREEN：新 C++ runner 及原 query/movement 相关 runner 通过；必要实际 native 对照沿用冻结接口。

## Task 2：真实地图只读接线与生命周期

Files: `src/Portal/PortalGroupProbe.h/.cpp`, `PortalGroupCapture.h`；最小修改 MovementProbe、BspCommands、vcxproj/filters。
Interfaces: `Prepare(side,originalTraceRay,serverEngine,clientEngine)`、`Begin(file,epoch)`、`Observe(event,originalRay,originalTrace,engine)`、`Finish(reason)`、`InvalidationReason/Busy/Faulted/Report`。

- [x] 显式新命令，复用既有双域上下文；与旧 C02/C03/C04 采集互斥；模型/日志容量受限，hook 不等待 mutex，不在查询中重建。
- [x] 从 BSP 自有快照采集入口/出口候选并构建分组；原引擎查询验证 backbrush，复制表面名和字段；保留每组原始 trace、选择组、来源候选及原返回不变检查。
- [x] 采集结束/门位改变/关闭/换图/本地玩家改变统一结束；先关观察，再释放，再保存；故障隔离与写失败保留重试。
- [x] 单元/序列化测试、Debug x86 构建通过。未覆盖几何和双域差异显式日志报告。

## Task 3：分析、证据与实测候选

Files: `tools/analyze_portal_group_probe.py`、测试、研究报告/游戏步骤、证据/封存包；phase/matrix。

- [x] RED→GREEN：严格 schema/计数/逐查询身份/护栏/释放平衡/metadata来源/不完整采集不可通过；未知覆盖不提升为碰撞完整。
- [x] 一次完整相关回归与独立审查，修复阻塞问题；验证 BSP ref 与非本轮源码未变。
- [x] 封存构建和源码身份；检查游戏未运行后部署；给出墙门/地门/出口障碍、stop/restart、门重放/关闭、换图的分阶段指令与预期。等待用户实测，不宣称游戏已通过。

## Review Focus

1. 无效/不完整地图几何不能编译成“空通道”；退出侧实体缺口不能被 brush-only clear 掩盖。
2. model origin/link 与世界 AABB hull 一致；所有来源/表面字符串是值副本，保存不解引用旧游戏指针。
3. 门或地图失效后不再查询旧模型；故障与保存失败不得导致双重释放或无声丢日志。
4. 与 C03 线程/epoch/重入协调，原 Ray/trace/filter 不变；不在 hook 中执行阻塞构建或磁盘 I/O。
5. 真实来源可追溯且不伪造唯一 brush/face，官方合同 metadata 与 native raw 字段分开；离线/只读/产品通过分级明确。

执行完成：2026-10-25，只读候选已封存部署。随后用户完成四段实测，见 [首轮分析](../../research/portal-official-rebuild/c02-group-round1-analysis.zh-CN.md)：本轮接线/来源/入口表面/手动及门位失效释放符合预期，剩余远端获选阳性、外层消费、地面/占位、完整生命周期与 C04 不由此提升。下一阶段先离线准备，不重复普通走动；本计划实现清单完成不等于正式玩家替换通过。
