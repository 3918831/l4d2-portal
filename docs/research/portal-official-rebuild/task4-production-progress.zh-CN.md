# Task 4：生产入口与原生差异进度（2026-12-09）

**实采后的当前入口（2026-12-11）：** [蓝门对照分析/Task4验收表](task4-shared-render-ab-analysis.zh-CN.md)。本轮48/48基础、地形6/6语义对照、817/817模型；同机位三段在门后5.864单位，均未执行近裁剪补面，用户接受其不作为当前问题。无需补测或24点回退，开始[Task5离线身份与查询接线](../../superpowers/plans/2026-12-11-portal-task5-query-entry.zh-CN.md)。Task4静态/校准子项具备交付条件，实际消费者总项、C04和历史准备故障继续开放。下文保留历史实现/证据，不把已验证挂载、live assembly、地形和放门关联重新列为未做。

## 两个原生 miss 的结论

原始 shape、80 字节 ray/hull 及模型姿态取自保全的 2026-12-08 输入。独立调用原生 slot 37 仍能重现两个 miss；各自单独进程中只有一条查询，均产生 `CTraceSolver::SweepSingleConvex()` 未收敛警告，消除了原先缓冲输出不能对应具体查询的问题。轴对齐、反向、极小切向偏移为控制；提取并重建同形状仍失败。

REA 显示冻结 vphysics `0x100a6a50` 的求解循环限额为 100，耗尽后警告并返回；`0x100a7720` 仅在成功路径采用更小 fraction。slot 37 wrapper `0x10081400` 的参数转发与已验证 adapter 一致。证据不支持“SDK 多/少传参数”或“输入拓扑缺失”解释。详情见 [miss REA](evidence/task4-production-2026-12-09/miss-rea.json)。

采用的宿主适配：在 `PortalStaticQueryOwner::Prepare` 内把远端**静态**凸体/三角形预变换到入口世界空间，封存后以单位模型姿态查询，原始完整 ray/hull 不变。`querySpace` 显式记录空间；覆盖范围仍按来源侧判断。禁止调用者送入已预变换输入，保留命中矛盾拒绝与 poison 边界。门对变化需重建模型；没有改求解器、抖动查询或伪造 trace。

新旧 Portal 源码的 remote query 原本仍传模型姿态，本适配不冒称原版算法。两树 `TransformAndClipSinglePolyhedron` 的顶点/法线变换和索引保全合同支持值层处理。原始失败回放完整保留，不能由本适配推论所有原生退化均消失。

- 原始诊断：25 查询，17 hit / 8 miss，模型 3/3、poly 1/1；两个 single-query 进程分别重现原故障。
- 新表面回放：216/216 正确命中归属（108 point、108 hull），0 拒绝，432 native 查询，模型 4/4，未出现收敛警告。
- 既有组合：1,961 native 查询，Ground 值合同阳性 18、Position 重叠 12、remote 最终命中 9，模型 6/6；结果汇总不变。它们仍是重建模型与值消费者，不是游戏实际 movement 调用。

## 非空 displacement

源码路径：新树 `engine/engine_inc.vpc` → `engine/enginetrace.cpp:643–750`；Portal `PortalSimulation.cpp:1695–1700` 取局部 displacement 三角 soup。继续使用已验证的 `PortalStaticGeometryCapture` 全三角形 SAT 筛选，保留跨区域边界的完整三角形；未照搬宿主“至少一个顶点在盒内”的筛选或超预算泄漏路径。

冻结 vphysics 的新增接口如下，见 [polysoup REA](evidence/task4-production-2026-12-09/polysoup-rea.json)：

| slot | RVA | 合同 |
| --- | --- | --- |
| 10 | `83a00` | Create，零栈参数，EAX soup |
| 11 | `843d0` | Destroy(soup)，RET 4 |
| 12 | `827c0` | AddTriangle(soup, v0, v1, v2, material)，RET 14h |
| 13 | `83a20` | Convert(soup, false)，RET 8，返回同一 `15eee0` collide vtable |

`100c2cf0` 证明每次成功插入递增 soup `+1a` 的 ushort 数量；初始化 `100c2890` 清零。adapter 每次核对接收数，防止 void AddTriangle 静默漏三角形。上限 65,535，不猜厚度，不把三角形变成任意薄凸体。创建/添加/转换/释放异常保留 soup/model 证据并 poison，不猜测清理后重试。

`PortalDisplacement` 按 source、contents、完整表面属性和三角/树 flags 分批。native material 统一 0，实际属性在来源映射恢复，避免 7 位 native 字段截断；`surfaceBack` 仍是 blend property 1，按 `SURFPROP2=0x10` 选择。`NORAY=8` / `NOHULL=4` 分别控制查询；`NOPHYSICS=2` 不被混当为 movement 排除。owner 核对三角属性与 item 一致，并纳入同一所有权、版本、封存和远端预变换。

隔离原生验证：6 个直接查询覆盖 point/hull、miss、静止 overlap/clear 和反向 hull；另有 2 个真实 owner 查询，保留完整 surfaceProps=300、dispFlags=3、contents=1；模型共 3/3。11 组值/失败行为测试通过。

**边界：** 这是 Portal 局部三角网格的 native backend。宿主 `CM_TestInDispTree` 在简单三角形重叠外还有全 BSP 的 Stab 体积判定；不声称三角 soup 等价于整个地图的地形内部判定。原始 trace 对照用于识别这一差异，尚未允许 movement 消费。

## 生产快照与共享校准

`PortalProductionSnapshot` 将两个来源侧的 brush（含逐面 metadata）、world-space prop、非空/确认为空的 terrain、校准 frame/24 点轮廓和明确 coverage 合成不可变输入。入口使用 World/Wall/Tube/Hole；远端使用出口 front-world 和独立 prop/terrain。逐面原始属性保留，生成面使用已查明的承载面属性；缺来源/歧义/超预算拒绝。每个方向使用一个 owner，不发布任何 native 指针。

`PortalProductionProbe` 在现有主线程 frame/draw 回调运行，收集两侧各中心 ±256 的有界库存，复用现有 readers/extractor；全输入与所有 face/triangle/flags/model 空间在 Build 前写盘。抽取临时 poly 前也保存源 prop/solid/transform。每方向 24 条查询包含原游戏 world/props trace oracle；最终模型释放、失败 stage、保留 soup 与计数写入 footer。两方向不是一次玩家移动提交，`CompleteStatic` 也不是整张地图或动态实体支持。

`PortalSharedCalibration` 复用 `PortalModelAperture::Map` 与 `PortalGeometryCalibration::Resolve`。当前模型绘制姿态、贴地轮廓、实体/renderer 的位置及后续碰撞快照共享一份值定义；保留 `.5` render normal offset，不抹平 pitch/roll。候选 `calibrate` 后的新放置按轮廓在重力方向的最低支撑点探测地面，沿承载面修正中心；停止可关闭，默认不启用。

资源身份新增只读边界：

- 冻结 filesystem SHA `0f8b9982b423f6aa447f7bfe66bb0b50abfe0eff497d40538af0beb5c0929638`，`VBaseFileSystem012` 是对象 +4 的 secondary interface，vtable RVA `47dfc`。槽 0/2/3/7 为 Read/Open/Close/Size(handle)，RVA `1a30/1a00/2ae0/2de0`；不能把源码声明顺序的 Size(handle) 槽 6 直接拿来用。`GAME` 搜索路径与 MDLCache 加载来源对应。见 [filesystem REA](evidence/task4-production-2026-12-09/filesystem-rea.json)。
- 当前 GAME 路径实际读取的 MDL/VVD SHA 必须匹配保留的测量资产，单文件最多 4 MiB；每个 handle 关闭，原生异常禁止重试。
- 冻结 datacache SHA `adca3059d214ddddaaf575a38c9035898400a7e28c80718d4b2bbcd5700b8044`，`1000b5d0` 核对 VVD checksum 与 studio header `+8`。现有 Crowbar 读取器补取两份已保存 MDL 的 checksum：蓝 `-2018962044`、橙 `332279197`；再与当前 draw header 核对，避免只凭文件名/磁盘目录认定正在绘制的模型。见 [MDLCache REA](evidence/task4-production-2026-12-09/mdlcache-rea.json) 与 [Crowbar 输出](evidence/task4-production-2026-12-09/crowbar-checksum.json)。

首次候选交付时这些连接尚未经游戏运行。后续实采已补上 mounted SHA 与 live checksum/骨骼身份；完整生产在 collection 阶段退出，校准开关/放置事件未入旧日志。不得把挂载通过、编译或离线 fixture 当作完整生产或 live aperture/贴地关联认证，具体边界见顶部实采分析。

## 验证与下一步

完整隔离 Debug x86 构建通过；最终候选增量构建通过；原有 5 个 convar C4355 警告保持。159 项 Python 测试通过；owner 16、query 17、terrain 11、生产/共享校准 7 组通过。一个新 include 顺序触发的 Windows max 宏编译问题已修正，失败日志保留。相关回放见上文，未扩展为无关的全量反复验证。

按用户“先跑通再修复”原则，将真实地图表面歧义、地形深层占位差异、查询 unavailable、模型挂载或绘制不一致作为下一轮分辨问题；不以放宽验收为由猜原生参数或绕过 poison。停止点是具体候选需要游戏验证。未提交或推送，分支仍为 `codex/portal-source-guided-rebuild`；旧基线、原始日志和输入均保留。见[最终核验清单](evidence/task4-production-2026-12-09/verification.json)。
