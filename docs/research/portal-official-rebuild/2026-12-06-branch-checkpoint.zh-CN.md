# 官方机制分支检查点说明

日期：2026-12-06（Asia/Hong_Kong）。保存分支：`codex/portal-official-mechanism`。检查点提交前 HEAD：`bd6ae1b264807c3c0f820678dc6620caa3bdd53c`。本说明随检查点提交保存，最终提交身份以 Git 为准。

**定位：保存已有官方机制研究、只读诊断候选和连续性资产，作为新方案的可恢复起点。官方新穿越路径尚未完成，旧实测队列已暂停。** 本次提交是阶段性检查点，不提升 M2/C04 或首版验收状态。

## 1. 本分支已具备什么

- 已承接 signed fall、眼位/姿态连续性、既有门景、贴地校准及相关回归资产；第 27—29 轮等历史运行证据继续保留。
- C02 局部查询、五组几何、原生适配与离线重放已有代码和证据；包含真实地图分组、外层 Position/Ground 消费者观察及准备失败诊断。
- C03 已有服务器命令、客户端预测与 movement/trace 调用树关联，覆盖普通 BBox 之外的辅助查询研究。
- C04 已有模块/绑定身份检查、空 controller 基线观测和过滤/物理链的静态证据；空代理属于已观察配置，不是启用后的成功验收。
- 配套 C++/Python 测试、日志分析工具、REA 导出、成功/失败回执和阶段报告随检查点保存。此前尚未提交的其他项目调研文档也作为历史资料归档，不自动成为当前任务。
- 2026-12-06 新源码核实、工程级源码使用原则、SDK 修正前置任务及[新实施计划](../../superpowers/plans/2026-12-06-portal-source-guided-rebuild.zh-CN.md)已纳入。

## 2. 当前实现边界与未完成项

| 项目 | 当前状态 |
| --- | --- |
| 产品运行路径 | `src/Portal/PortalPhysicsMode.h` 仍为 `BspTraversal`，旧基线路径保留；不能把整个构建宣称为已完成“原 BSP 不变”的官方式穿越 |
| 诊断候选 | C02/C03/C04 探针用于显式启动后的观察、对照和诊断；其只读约束不等于整个旧产品路径已被替换 |
| C02 准备失败 | 真实 native 构建故障未解决；输入封存、firstFailure/cleanup 分离、poisoned 与重启要求继续有效 |
| C02 正式接管 | clear 路径和局部证据不能覆盖支撑/重叠/远端最终获选、完整几何与实体过滤等剩余关口 |
| C04 | 玩家代理启用、原墙过滤、接触刷新、target/feedback 和完整生命周期未闭合；自有模型创建/销毁平衡不能代替 |
| C05/C07/C08 | 出口动态实体阻挡、完整身体/武器呈现和新资源/Hook 生命周期仍需实现与验收 |
| SDK 修正 | 已确定审计方向与已知声明问题，尚未按新计划开展代码修正；不能将源码报告视为 SDK 已修复 |
| 旧游戏验证 | C02 准备诊断及旧 C02/C03/C04 待采集队列暂停；没有恢复游戏采集、部署或修改游戏配置 |

具体证据边界见[阶段结论](phase-conclusion.zh-CN.md)、[能力矩阵](l4d2-capability-matrix.zh-CN.md)和[源码核实报告](2026-12-06-l4d2-source-assessment.zh-CN.md)。旧报告中的“下一步采集”按暂停安排处理；历史部署回执不证明当前进程加载身份。

## 3. 提交与本地保全范围

提交前工作区有 25 个已跟踪修改和 337 个未跟踪文件。逐项归类后保存项目源码、测试/工具、计划和研究证据；`.gitignore` 新增 Python 缓存、测试输出及独立 Debug 构建目录规则，生成产物仍留在本地，未删除。研究目录的 JSON/JSONL/TSV/disasm 在 `.gitattributes` 中保留原换行和空白，按字节/哈希核验，不为消除导出文本的空白提示而改写原始捕获；代码与说明文档继续检查空白错误。

提交前的 362 个修改/未跟踪文件已写入本地恢复包并逐文件校验 SHA-256：

```text
.superpowers/backups/portal-official-checkpoint-2026-12-06/
  worktree-before-checkpoint.zip
  manifest.json
  retained-local-assets.zip
  retained-assets-receipt.json
```

工作区恢复包也包含 tracked diff 和原始 Git 状态，用于复核提交整理前的内容。另一个恢复包备份下述 734 个原始日志/归档文件，解包字节均与清单哈希一致。备份目录被忽略，不上传仓库。

以下资产继续本地保留，不包含在 Git 检查点中：

- `Reference Code/`：两份参考树及其他参考资产；新 L4D2 树固定于 `c6e36f88f0ce10ee115451060d56d3efe0b46c82`，`src/lib` 未初始化，VPhysics/IVP 后端实现缺失。
- `TestLog/`：检查时 186 个文件、620,835,784 字节的原始游戏记录。
- `.superpowers/artifacts/`：检查时 548 个文件、96,608,216 字节的本地候选/诊断产物；旧 C02 准备候选的 DLL、PDB、launcher 三份归档哈希与原回执一致。
- 其他忽略的构建输出、游戏安装与冻结模块。远端 clone 不会自动携带这些本地依赖。

源码、测试与工具本轮不作功能性修改。提交前检查使用独立构建输出目录，不覆盖旧部署候选，不启动游戏。

## 4. 检查点验证

本次实际检查结果如下，详见[验证摘要](evidence/checkpoint-2026-12-06/verification.json)。完整运行日志保留于 `.superpowers/verification/official-checkpoint-2026-12-06/`，摘要包含日志哈希、构建命令、产物身份及参考/目标模块身份。

| 检查 | 结果与边界 |
| --- | --- |
| Python | `python -B -m unittest discover -s tests -p "test_portal*.py"`：140 项通过 |
| C++ | 15 组 runner 全部退出 0，包含 trace、物理/movement/query/group/consumer、准备失败、日志、几何/贴地和连续性回归 |
| Debug x86 | 完整 solution Rebuild 成功，DLL 与 launcher 均生成；使用独立 OutDir/IntDir，编译警告另记于摘要，不宣称零警告 |
| 资产身份 | 旧候选三份归档产物匹配原哈希；当前四个游戏模块和新旧参考身份已记录；734 个本地日志/归档文件清单见[本地资产清单](evidence/checkpoint-2026-12-06/retained-local-assets.json) |
| 游戏与 native 接管 | 未启动游戏、未部署，也未重新运行加载游戏模块的 native harness；不提升任何运行验收门槛 |

构建和单元检查只证明检查点的可构建性及覆盖到的已有行为。它们不代表 C02 故障已修复、新源码 ABI 全面匹配或官方机制完成。测试重新生成了忽略目录下的准备诊断 receipt；原文件仍在提交前恢复包中，产品源码/测试源码/工具源码未被修改。

## 5. 后续分支与起点

本检查点推送到 `origin/codex/portal-official-mechanism` 后，在当前 checkout 基于该提交创建 `codex/portal-source-guided-rebuild`。保留官方机制和 `codex/bsp-portal-traversal` 分支，不重新迁入旧 BSP 写入方案。

新分支从新计划任务 0 的基线确认继续，随后进行源码/现有实现/证据映射、SDK 审计与必要修正、旧验证重评和接入合同设计。目标仍为 R01—R12；源码可以减少重复逆向，但不关闭 C04 或降低动态阻挡、连续性及生命周期要求。
