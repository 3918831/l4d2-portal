# Task 4 生产候选实采分析（2026-12-09）

**后续状态：** pe-6B1952C5 定向采集已完成，当前请读[表面属性分析](task4-production-surface-analysis.zh-CN.md)和[新的复测候选](task4-production-surface-candidate.zh-CN.md)。下文保留原记录，不再执行其中的旧采集安排。

用户反馈：“已完成，没发现问题，贴地正常。”本轮实际加载 **pe-6B183DC3**。两次采集均通过挂载资源 SHA 和当前绘制 checksum/骨骼观察，但在收集静态库存时以 `collection-unavailable` 结束，**查询数与模型创建数均为 0**。因此本轮新增的是挂载/绘制身份运行证据，不是完整生产查询或非空地形通过。Task 4、历史 preparation 故障和 C04 保持开放。

## 保全与身份

先复制再分析；源文件复制前、复制后与归档副本 SHA 一致。归档位于 `.superpowers/artifacts/task4-production-capture-2026-12-09/raw/`，见 [归档回执](evidence/task4-production-capture-2026-12-09/archive.json)。

| 原始文件 | 字节 | SHA256 |
| --- | ---: | --- |
| `PortalProduction_20261209_123730_30712_1.jsonl` | 1,339 | `b424588f600f7878cd2f4d473ed5e56974033c9f7426377f3df088e61ac41a26` |
| `PortalProduction_20261209_123841_30712_2.jsonl` | 1,339 | `775fed9096c173b8a589fa96742a8e5b62a81136f4b4e9813c0e9eba237f442b` |
| `portal_l4d2_traversal.log` | 866,030 | `67c65cd5c528c6950a9f548c695c970c11897a90bf3110c05e90105f764df9bd` |

DLL 文件、日志头和 traversal 加载记录一致：`pe-6B183DC3`，SHA `2e7d069e04d5640177a1c6d0e8192342981f72ab71139ee479b84533bf7e1f7c`。上轮文档仍写 `pe-6B183B9B`，那是交付前的中间构建，实际最终部署回执与本次进程均为 DC3；本轮纠正文档入口，不修改旧包/回执。当前地图为 `maps/c2m1_highway.bsp`、generation 5，BSP 查询缓存 ready，2053 brushes；这不是局部候选数量或预算超限证据。

## 已取得的运行证据

- 两次各读取蓝/橙 MDL 与 VVD，四个 SHA 均匹配保留的测量资源。`Reader::Hash` 的成功路径要求 Open/Size/Read/Close 成功，故这补上了冻结 `VBaseFileSystem012` 的实际 GAME 挂载读取证据。没有放宽文件白名单或引入新 ABI。
- 两次各有两个完整主视图 draw-pose：蓝 checksum `-2018962044`、橙 `332279197`，与实际挂载身份匹配。四组原始 12-word model/bone 矩阵完整保留，见 [解码值](evidence/task4-production-capture-2026-12-09/draw-values.json)。
- 实际仍是同墙、同法向的两扇竖直墙门。第一轮 render Z 都是 `-913.96875`，第二轮都是 `-914.03125`。24 点最低 Z 结合该骨骼姿态分别为约 `-967.917149` 与 `-967.979649`；没有同时保存地面 trace，不能把这些绝对坐标当作贴地误差。
- 两次 footer 均为 `collection-unavailable`、queries=0、created/destroyed=0/0、extracted/released=0/0、restartRequired=false。没有发布 movement，没有这次原游戏 trace oracle，也没有真实地形库存结果。零分配不能当作原生模型构造/释放验证。

源码可推得 `PortalSharedCalibration::Build` 在两次尝试中均成功返回：执行到 `Collect` 前必须先通过该分支。这是从日志路径和代码联合得出的结论。用户贴地观感作为独立主观证据保留；原日志未保存校准开关/放置消息，尚不能把某次新放置、其 gap 与随后 draw 逐项关联。

## 故障定位边界与已修复项

复用已核验的 BSP/metadata/prop/displacement readers，定向对照新源码 `engine/enginetrace.cpp:569–633` 的候选筛选，以及两树 `PortalSimulation.cpp` 的 world/wall 收集入口。没有新增未核验 native 调用、重复开展 REA 或自制 BSP 文件解析器。

当前 `Collect` 的 brush inventory、geometry、metadata、凸体生成、承载面选择、prop inventory 和地形采集等多处失败原先统一返回 false。旧 JSONL 仅在全侧成功后写 inventory，无法定位具体失败分支。零 extraction 只缩小范围，不能认定就是 brush、属性数量或承载面错误；生产失败根因仍待下次区分证据。

已确认并修复的独立问题是日志路由：`PortalFileLog::ShouldCapture` 没有接纳 `[PortalProduction]` 和 `[PortalSharedCalibration]`。回归用例先以“生产/校准消息未入文件”失败，再通过；同时保留控制台可见性。

新 `portal-production-2` 保留原采集/查询行为与预算，并补充：

- 开头记录 map/version、两个 render frame；共享校准成功后立即保存 collision/render frame 与完整 24 点轮廓。
- 每阶段先刷盘 checkpoint；记录 side/source、具体下层 reason、全部选中 brush 编号、Make 前的原始面数据及 Make 结果、逐面表面属性与承载面候选。
- prop 库存/源、studio 属性、提取前输入与提取后原始凸体、地形库存与完整选中三角形在进入下一阶段前保留。
- footer 和 `status` 显示最后结果与失败阶段；生产/校准开关/放置消息进入 traversal 日志并在关键边界刷盘。

这些改动修复诊断缺口，**不声称修复 `collection-unavailable` 本身**。没有跳过问题 brush、把未知库存视为空、放宽原生/几何预算或绕过 poison。

## 核验与下一步

分析器分别输出 [第一次](evidence/task4-production-capture-2026-12-09/attempt-1.json) 和 [第二次](evidence/task4-production-capture-2026-12-09/attempt-2.json)：mountedIdentity/drawPosesComplete=true，executionComplete=false，queryCount=0。新增 8 项回归覆盖提前退出、伪完成 footer、身份缺失/重复、查询缺失/重复、nonempty 与空地形、unavailable 以及 poison/释放不平衡；不会把“完成执行”提升为几何等价或 C04。

完整隔离 Debug x86 构建与最后增量构建通过（完整构建保留 5 个既有 convar C4355 警告）；167 项 Python 测试、文件日志策略、生产/共享校准 7 组通过。未改动 native 查询算法，未重跑无关的旧原生批次。详细身份见 [核验清单](evidence/task4-production-capture-2026-12-09/verification.json)。

下一步是一次[定向诊断候选](task4-production-diagnostics-candidate.zh-CN.md)，复现刚才的两个门位。候选 **pe-6B1952C5** 已安装，旧 DC3、launcher/PDB 和 9 份日志均备份；未启动游戏/注入、未提交/推送。保留所有旧证据；不恢复 C02/C03/C04 旧队列。
