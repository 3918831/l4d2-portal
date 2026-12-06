# C02 第一轮：并列接触与 trace 语义独立核对

日期：2026-10-23。范围：`TestLog/官方原理复刻测试/C02/1/` 的三组只读采集；构建 `pe-6ADB7B95`。本记录只分析现有日志和本地源码，未改产品、解析器或部署。统计完整性和覆盖率以本轮主报告为准。

**当前两个 contents 差异可以追溯到局部模型聚合的明确选择过程；还不能证明原引擎的最终 brush 选择原因。即使其余样本通过现有几何比较，也不能把原生局部 trace 直接作为完整 movement trace 返回。** 材质、实体归属及平面距离语义仍有独立适配工作。

## 1. 两个差异是同一命令的两域观测

输入：第三组 `portal_movement_probe_20261023_153011_33380_3.c02.jsonl`，[第 506 行](../../../../TestLog/官方原理复刻测试/C02/1/portal_movement_probe_20261023_153011_33380_3.c02.jsonl:506)和[第 507 行](../../../../TestLog/官方原理复刻测试/C02/1/portal_movement_probe_20261023_153011_33380_3.c02.jsonl:507)。它们分别为服务端 `seq=17528`、客户端 `seq=17547`，共同 `cmd=6277`、`tick=6307`、`role=1` 辅助 hull、`kind=13` list 查询、`mask=0x02014A0B`。

两域的有效几何输入和结果相同：中心起点 `(-257.03125,-376.0148621,-66.46875)`，delta `(0.9298095703,-6.825836182,0)`，extents `(16,16,35.5)`，offset `(0,0,-35.5)`。Ray 的未使用填充字节不相同，不能用全字节比较否定有效几何相同。

| 字段 | 原查询 / world-only | 局部 nearest |
| --- | --- | --- |
| fraction | 0 | 0 |
| startsolid / allsolid | false / false | false / false |
| normal | (-1,0,0) | (-1,0,0)，部分零带符号位 |
| contents | `0x08000001` | `0x08010000` |
| plane.dist | 241 | 257.03125 |
| surface.flags | `0x0800` | 0 |
| surfaceProps | 0 | 0 |
| entity | 各自域 world 实体 | null |

原始查询和 world-only 的上述差异相关字段相同，因而这两例不支持“是原查询命中了额外动态实体”的解释。原查询输出和输入未变、guards 正常。

逐模型原始结果揭示如下顺序。其余九个模型全部 fraction=1，无起点重叠。

| 查询顺序（零起始） | brush | fraction | contents |
| --- | --- | --- | --- |
| 2 | 131 | `5.407691006098503e-08` | `0x08000001` |
| 3 | 17 | 0 | `0x08010000` |
| 6 | 117 | 0 | `0x08000001` |

`Reduction::Add` 使用严格 `t.fraction < nearest.fraction`，没有 epsilon 并列处理；因此先选 131，再由 17 替代，117 的相等 fraction 不再替代。日志 `selected=17` 与此完全一致。[聚合源码](../../../../src/Portal/PortalQueryComparisonPolicy.cpp:124)；模型按 candidate 顺序创建并依次查询，[创建](../../../../src/Portal/PortalQueryComparison.cpp:200)、[查询与归约](../../../../src/Portal/PortalQueryComparison.cpp:258)。当前 candidate 顺序来自区域 BSP 遍历和去重，并非声称复现原引擎逐 Ray 的访问顺序。[区域采集](../../../../src/Portal/PortalQueryComparisonPolicy.cpp:45)

按本地 SDK 常量，前者是 `DETAIL|SOLID`，后者是 `DETAIL|PLAYERCLIP`，本次 mask 同时接受两者。这不是 contents callback 丢失：callback 返回各模型的 brush contents，记录恰好反映被选模型。[contents 常量](../../../../Reference%20Code/portal-sdk-2013/src/public/bspflags.h:58)、[callback](../../../../src/Portal/PortalQueryComparison.cpp:52)。

**已证明**：本诊断 reduction 的并列/近并列选择直接决定了这两条 contents 差异。**尚未证明**：world 命中的是 131、117 还是另一 brush；各 brush 哪一侧面共面或略微错开；native 的微小非零 fraction 来自精度、模型编译或不同边界。日志未保存完整模型平面和 world 命中 brush/side 身份。因此不能直接制定“SOLID 优先”、放大 fraction 容差，或将全部 contents 做 OR。

## 2. plane.dist 的差异不能解释成模型整体平移错误

832 条查询中有 564 条 world/local 同时命中。直接解码原始 word，全部 564 条局部 `plane.dist` 与 `dot(local.normal, local.endpos)` 在 `1e-4` 内相等。局部减 world 的距离分布为：500 条 `0.03125`；54 条约 `7.18667..7.18670`；10 条 `16.03125`。本节是日志中的数值关系，不宣称已逆向证明 native 对所有输入的计算公式。

上述两例满足 `257.03125 = 241 + 16 + 0.03125`，同时两个 trace 的起终点相同。这支持“输出平面约定加 hull/接触偏移”的解释，而不支持仅凭 plane.dist 差值断定碰撞模型在世界坐标平移了 16 单位。构模时 plane distance 减去 region center 的法向投影，查询时传同一 center 作为 origin，代码亦有对应变换。[构模](../../../../src/Portal/PortalQueryComparison.cpp:205)、[查询 origin](../../../../src/Portal/PortalQueryComparison.cpp:102)

本地 CSGO 引擎参考 `CM_ClipBoxToBrush` 对 hull 用 `plane.dist + dot(abs(normal),extents)` 算接触，进入比例减 `DIST_EPSILON`，但返回时复制**原 brush 面**到 `trace.plane`；SDK 的 `DIST_EPSILON=0.03125`。[hull 展开](../../../../Reference%20Code/CSGO-Source-Code/cstrike15_src/engine/cmodel.cpp:1546)、[epsilon](../../../../Reference%20Code/CSGO-Source-Code/cstrike15_src/engine/cmodel.cpp:1588)、[返回原平面/材质](../../../../Reference%20Code/CSGO-Source-Code/cstrike15_src/engine/cmodel.cpp:1660)、[常量](../../../../Reference%20Code/portal-sdk-2013/src/public/coordsize.h:35)

这是合理的源码解释线索，**不能替代冻结 L4D2 二进制的实际代码核对**，也尚未确定本次 brush 走普通多面体还是 boxbrush 专用路径。当前两份 Portal/generic movement 源码未发现直接读取 `trace.plane.dist`；这不证明 L4D2 的所有下游消费者无需此字段，亦不能以减固定 16 或固定 epsilon 的方式统一修复。

## 3. 原生 trace 后面需要元数据适配层，官方也有

564 条共同命中样本中，`surface.flags` 全部不相同；`surfaceProps` 有 498 条不同。当前几何摘要没有比较这两个字段或 plane.dist。因此“仅两条差异”只能限定为当前比较字段/容差，不能表达完整 trace 等价。原始 surface name 只是进程内指针，本轮没有解引用，不能从地址差异推断材质名称。

当前自建模型只保存 brush id/contents；查询快照的 `BrushSide` 只有 planeIndex/hasPlane，BoxBrush 只有 bounds，没有面级 surface 索引或 bevel 元数据。仅靠当前局部 native 返回值，无法恢复完整的原 BSP 面材质与世界实体归属。[几何结构](../../../../src/Portal/PortalBspQuery.h:31)、[模型保存](../../../../src/Portal/PortalQueryComparison.cpp:213)

本地官方 Portal 源码在 `TraceBox` 查询 world、local wall/tube、变换后的 remote world 后，**显式回填**缓存的 `surface`、`contents`、`m_pEnt`，并非认为 `TraceBox` 已自动恢复 BSP 元数据。[官方查询与回填](../../../../Reference%20Code/portal-sdk-2013/src/game/shared/portal/portal_util_shared.cpp:611)（回填位于 652–658 行）。缓存来自门中心向背后射线；未命中时设 SOLID/default surface/world entity。[缓存建立](../../../../Reference%20Code/portal-sdk-2013/src/game/shared/portal/PortalSimulation.cpp:1698)；clipped static props 则保存并回填各 prop 的字段。[static prop 回填](../../../../Reference%20Code/portal-sdk-2013/src/game/shared/portal/portal_util_shared.cpp:704)

这给出了贴近官方的模块边界：几何 narrowphase、结果组合、game trace 语义适配应分开。它**没有证明**本次只读等价比较应一律改用门背墙材质，或者 L4D2 的可攀爬面、特殊摩擦等也能安全同化。Portal `TestPlayerPosition` 同时依赖 `startsolid`、entity 和 contents；generic `CategorizeGroundSurface` 用 surfaceProps 得到摩擦和材质，`OnLadder` 还读 contents/surfaceProps。[位置检测](../../../../Reference%20Code/portal-sdk-2013/src/game/shared/portal/portal_gamemovement.cpp:714)、[地面材质/摩擦](../../../../Reference%20Code/portal-sdk-2013/src/game/shared/gamemovement.cpp:920)、[梯子检测](../../../../Reference%20Code/portal-sdk-2013/src/game/shared/gamemovement.cpp:2820)。这些字段不能作为无关装饰清零；冻结 L4D2 的具体消费者仍需独立核对。

## 4. 建议的下一项有限实验

继续只读，先解决“真实 brush 几何的查询结果契约”，暂不替换 movement 返回值。

1. 为一次有界采集保存模型输入快照：各 candidate 的 id/contents、原始与转换后 planes、boxbrush/普通 brush 类型、plane/side 身份和安全复制的 surface 元数据，并保留遍历顺序、mask、Ray、world/native 原始结果。原始指针不能作为离线可调用接口。仅有本轮 JSONL 还不足以在独立进程精确重建这三个接触模型。
2. 围绕本例相邻表面，把 SOLID、PLAYERCLIP 及实际组合 mask 分开做额外诊断查询，并在接触边界两侧作小范围确定性偏移/反向 sweep，观察 131/17/117 的 fraction、命中面和材质。交换本地聚合顺序可验证并列敏感性，但不能独自决定官方应选谁；需要冻结引擎的 brush 遍历/命中面证据或明确记录的适配契约。
3. 将这一小份真实几何快照送入已有独立原生查询夹具，覆盖 standing/crouching 实际 hull、零长度、起点在内终点在外，以及对向平面/边缘。将几何阻挡、重叠标志、plane 字段、surface/entity 分别报告；任何适配值都与 raw 输出并存。

验收应是能解释并复现并列接触选择，且给出字段对 movement 消费者的明确映射，不能仅靠扩大摘要容差取得零差异。已有 start-inside/exit 的 native allsolid 差异仍是独立门槛；本次两个例子 startsolid/allsolid 都为 false，未提供消除该门槛的证据。**不清 allsolid，不改原 BSP，不启用原墙过滤。**
