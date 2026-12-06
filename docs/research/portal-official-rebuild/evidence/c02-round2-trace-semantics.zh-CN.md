# C02 第二轮：地面覆盖、trace 语义与下一步边界

日期：2026-10-24。输入为 `TestLog/官方原理复刻测试/C02/2/` 两组 `c02-live-query-2`，构建 `pe-6ADB8A12`、地图 `maps/ssv1.bsp`。本记录核对既有解析结果、少量原始事件与本地第一方参考源码；没有重跑总量统计、改探针/解析器/产品、构建或部署。codebase-memory 工具探测无可用项，使用 `rg` 定点检索。以下 Portal 源码描述官方参考语义，CSGO 引擎源码只解释可能的引擎机制；二者均不替代冻结 L4D2 二进制证据。

**本轮补上了四象限入口的只读空查询覆盖；没有补上可站立 ground 阳性或初始重叠语义。完整 trace 适配仍未闭合，而第二份的 world miss / local hit 已经要求先解释几何差异，不能只补材质后接管 movement。**

## 1. 四象限全部 miss 与官方流程并不矛盾

既有解析结果中，第一份每域 `ground-0..3` 分别抽样 `5/4/5/4`，第二份为 `7/6/6/7`；合计 88 条，`worldHits=0`。原始例子为第一份 [line 290](../../../../TestLog/官方原理复刻测试/C02/2/portal_movement_probe_20261023_172152_43880_1.c02.jsonl:290)至 line 293（server `cmd2734`、`seq10322..10325`），第二份 [line 98](../../../../TestLog/官方原理复刻测试/C02/2/portal_movement_probe_20261023_172237_43880_2.c02.jsonl:98)至 line 101（server `cmd4021`、`seq8630..8633`）：均 `fraction=1`、零 normal、null entity。统计来源为本次已有的 [第一份分析](../../../../.superpowers/sdd/2026-10-24-c02-round2-analysis/portal_movement_probe_20261023_172152_43880_1.c02.analysis.json)和[第二份分析](../../../../.superpowers/sdd/2026-10-24-c02-round2-analysis/portal_movement_probe_20261023_172237_43880_2.c02.analysis.json)。

官方 `CPortalGameMovement::CategorizePosition` 先向下 2 单位作完整 hull 查询，再在 `pm.plane.normal.z < 0.7` 时尝试四个子 hull。miss 的零 normal 也满足这个条件，所以“进入四象限”本身不要求先撞到墙，更不要求任一象限找到地面。[向下距离与入口](../../../../Reference%20Code/portal-sdk-2013/src/game/shared/portal/portal_gamemovement.cpp:515)、[fallback 条件](../../../../Reference%20Code/portal-sdk-2013/src/game/shared/portal/portal_gamemovement.cpp:533)

`TracePlayerBBoxForGround2` 依 `-x,-y`、`+x,+y`、`-x,+y`、`+x,-y` 顺序查询；每次成功条件是 **entity 非空且 normal.z>=0.7**，一旦成功便提前返回。它在入口保存完整 hull 的 `fraction/endpos`，成功与失败路径都恢复这两个字段。这样四象限负责找可站立面，而不会用子 hull 的落点错误地移动完整玩家。[保存与第一象限](../../../../Reference%20Code/portal-sdk-2013/src/game/shared/portal/portal_gamemovement.cpp:415)、[成功判定](../../../../Reference%20Code/portal-sdk-2013/src/game/shared/portal/portal_gamemovement.cpp:428)、[最后象限与恢复](../../../../Reference%20Code/portal-sdk-2013/src/game/shared/portal/portal_gamemovement.cpp:469)

所以 88 条支持“逐 caller 的真实输入、world/native 空查询、区域准入和采样已覆盖”，不支持“已验证地面支撑、ground entity、材质、早退或坡面选择”。而原日志是 L4D2 原调用，官方 Portal 源码只是解释这种现象为何合理，不能把参考函数名/上游逐字套到 L4D2。当前 caller 分类依据仍是已经记录的冻结返回地址，[分类表](../../../../src/Portal/PortalQueryComparisonPolicy.cpp:130)。

后续可先离线构造一个象限命中可站立面、另一象限仅陡面，以及全部 miss 的固定输入，验收 **normal/entity 的选择及主 hull fraction/endpos 的保留**。这能验证组合契约；不能追认本次实测已有 ground 阳性。

## 2. world-only 明确不含 static props；两条 original/world 差尚不能归动态实体

当前探针 `WorldFilter::GetTraceType()` 返回 1；官方 enum 对应 `TRACE_WORLD_ONLY`，其注释明确说明不测试 static props。`CTraceFilterWorldAndPropsOnly` 则返回 `TRACE_EVERYTHING`，通过实体过滤函数拒绝普通实体，是不同语义。[当前过滤器](../../../../src/Portal/PortalQueryComparison.cpp:36)、[官方枚举](../../../../Reference%20Code/portal-sdk-2013/src/public/engine/IEngineTrace.h:33)、[world-and-props](../../../../Reference%20Code/portal-sdk-2013/src/public/engine/IEngineTrace.h:89)

本地 CSGO 引擎同时给出执行证据：列表路径在 world BSP 查询后因 `fraction==0` 或 `TRACE_WORLD_ONLY` 返回，static props 遍历位于后面；普通 TraceRay 同样在 world-only 时于实体/props 遍历前返回。[列表早退](../../../../Reference%20Code/CSGO-Source-Code/cstrike15_src/engine/enginetrace.cpp:1836)、[列表 props](../../../../Reference%20Code/CSGO-Source-Code/cstrike15_src/engine/enginetrace.cpp:1894)、[普通查询早退](../../../../Reference%20Code/CSGO-Source-Code/cstrike15_src/engine/enginetrace.cpp:2834)

第一份仅两条 original/world 差是同一命令两域：server `seq2294`、client `seq2313`，`cmd2498`，`site=0 bbox-list`、`kind=13`，位于 [line 122](../../../../TestLog/官方原理复刻测试/C02/2/portal_movement_probe_20261023_172152_43880_1.c02.jsonl:122)和 [line 124](../../../../TestLog/官方原理复刻测试/C02/2/portal_movement_probe_20261023_172152_43880_1.c02.jsonl:124)。双方 fraction 都为 0、contents 都为 SOLID、重叠 flags 都为 false、各自域的 entity 指针相同、hitbox 为 0。original 选地面 normal `(0,0,1)` / dist `-120`，world 选墙 normal `(0,1,0)` / dist `-1521`，surfaceProps/flags 亦不同。

这里还有一个独立变量：original 来自列表查询，probe 的 world 对照固定调用完整 `TraceRay`。[world 调用](../../../../src/Portal/PortalQueryComparison.cpp:101)、[采样查询](../../../../src/Portal/PortalQueryComparison.cpp:237)；参考引擎两者分别调用 `CM_BoxTraceAgainstLeafList` 与 `CM_BoxTrace(ray,0,...)`，不能保证 brush 访问顺序相同。普通 brush 命中更新使用严格 `< trace.fraction`，同分结果保留先到者。[严格比较](../../../../Reference%20Code/CSGO-Source-Code/cstrike15_src/engine/cmodel.cpp:1660)

**已知**：本次两个结果均是零 fraction 的墙/地竞争，日志未记录新的实体身份。**较有根据的候选解释**：列表与完整 BSP 路径访问顺序改变了同分面。**仍未知**：冻结 L4D2 实际早退/访问实现和命中 brush/side。不能把全部 original/world 差直接写成动态实体，也不能凭相同 world entity 指针彻底排除 static prop；参考引擎会把 static prop 映射为 world entity，并以 hitbox 记录 prop 索引。[entity 映射](../../../../Reference%20Code/CSGO-Source-Code/cstrike15_src/engine/enginetrace.cpp:1301) 本例 hitbox=0 及零 fraction 的列表早退使静态/动态实体解释缺乏直接支持。

## 3. plane、surface、entity 是不同契约，官方没有统一的 plane.dist 补偿

既有分析分别记录 145 / 129 条共同命中的 planeDistance 和 entity 差；surfaceProps 差为 145 / 54，surfaceFlags 差为 97 / 129。plane/surface/entity 不在主几何差异计数内；本轮不能以 `13/346` 与 `2/355` 概括完整 trace 等价。[第一份分析](../../../../.superpowers/sdd/2026-10-24-c02-round2-analysis/portal_movement_probe_20261023_172152_43880_1.c02.analysis.json)、[第二份分析](../../../../.superpowers/sdd/2026-10-24-c02-round2-analysis/portal_movement_probe_20261023_172237_43880_2.c02.analysis.json)

官方 `UTIL_Portal_TraceRay` 在 world → tube → local wall → remote world 的固定顺序查询模型，通常仅在更小 fraction 时替换，tube 另拒绝 startsolid。随后显式回填缓存的 surface、contents 和 entity；static props 命中则回填各 prop 自己的元数据。[模型组合](../../../../Reference%20Code/portal-sdk-2013/src/game/shared/portal/portal_util_shared.cpp:606)、[brush 回填](../../../../Reference%20Code/portal-sdk-2013/src/game/shared/portal/portal_util_shared.cpp:652)、[prop 回填](../../../../Reference%20Code/portal-sdk-2013/src/game/shared/portal/portal_util_shared.cpp:704)

这个缓存来自门中心沿背墙方向的一次 world-and-props trace，未命中时用默认 SOLID/surface/world entity，服务端存在 portal collision entity 时又可覆盖归属。[缓存来源与默认值](../../../../Reference%20Code/portal-sdk-2013/src/game/shared/portal/PortalSimulation.cpp:1698) 外层 `UTIL_Portal_TraceRay_With` 还在条件满足时保留 RealTrace，并在最终命中时复制 RealTrace 的 contents/surface。[外层选择](../../../../Reference%20Code/portal-sdk-2013/src/game/shared/portal/portal_util_shared.cpp:368)、[外层回填](../../../../Reference%20Code/portal-sdk-2013/src/game/shared/portal/portal_util_shared.cpp:417)

这些地方并没有把 plane.dist 统一改成“原 BSP plane.dist”，也没有固定减 16 或 epsilon 的修正。相反，参考引擎普通 BSP hull trace 用 brush plane 加 hull 投影求接触，再把原始 leadside plane 和面材质放入结果。[hull 展开](../../../../Reference%20Code/CSGO-Source-Code/cstrike15_src/engine/cmodel.cpp:1546)、[原平面/面材质](../../../../Reference%20Code/CSGO-Source-Code/cstrike15_src/engine/cmodel.cpp:1667) 因此“忠实重现官方 Portal 合成结果”与“和原 BSP 完整 trace 逐字段相等”必须分别定义验收；直接复制门背墙材质也不能让本次纯 world-brush 对照自动等价。

当前几何快照已经保存真实 planes、nativePlanes、plane/side 索引和顺序，但 `BrushSide` 仍只有 planeIndex/hasPlane，boxbrush 只有 bounds，输出明确 `faceMetadata=unavailable`。[结构缺口](../../../../src/Portal/PortalBspQuery.h:31)、[快照变换](../../../../src/Portal/PortalQueryComparisonPolicy.cpp:38)、[输出声明](../../../../src/Portal/PortalQueryComparisonCapture.h:66) 仍需区分原始 narrowphase 输出、候选选择和 movement 适配输出；原始 surface.name 指针不能作为离线可解引用材质名。entity 为 null 的 raw native 结果也不能直接满足官方地面支撑条件。

## 4. 第二份 brush118 大差异：mask 与 bmodel 解释的证据限度

第二份 [line 318](../../../../TestLog/官方原理复刻测试/C02/2/portal_movement_probe_20261023_172237_43880_2.c02.jsonl:318)，server `seq15583/cmd4218`，`bbox-direct`、`kind9`：original 与 world 都 miss；local 选 brush118，fraction 约 `0.38967764`、负 Y 法线，终点明显提前。这个例子不属于上一节 original/world 差，且不是仅元数据差。

它的 `mask=0x22004A0B` 相对常见 `0x0200420B` 新增 `CONTENTS_LADDER(0x20000000)` 与 `CONTENTS_TEAM1(0x800)`，仍含 SOLID；brush118 contents 为 `0x08000001=DETAIL|SOLID`，交集是 SOLID。[本项目常量](../../../../src/SDK/L4D2/Includes/const.h:744) 参考普通 brush 筛选也是 `brush.contents & mask`；IGNORE_NODRAW_OPAQUE 特例只适用于 OPAQUE 相关交集，此 mask/brush 不符合。[参考筛选](../../../../Reference%20Code/CSGO-Source-Code/cstrike15_src/engine/cmodel.cpp:1978) 所以**目前没有证据**仅因新增 LADDER/TEAM1 就排除该 SOLID brush，不能把 mask 当根因；L4D2 是否有特有调用语义需要独立验证，不能臆造 ABI 或过滤规则。

brush118 的 [geometry line 9](../../../../TestLog/官方原理复刻测试/C02/2/portal_movement_probe_20261023_172237_43880_2.c02.jsonl:9)保存普通七面 brush，side498..504、plane17/76/331/334/329/332/88：轴界为 x `[-241,-177]`、y `[-350,-334]`、z `[-96,-88]`，另有斜面 normal `(0,0.44721359,-0.89442718)`、dist `-70.6597443`。Ray 中心 start `(-221.8628235,-385.2876587,-61.9096451)`、delta `(91.1879883,49.4162598,3.5828476)`、extents `(16,16,27.5)`、offset `(0,0,-27.5)`，这些足以先作确定性几何重放。

一个可以直接验证的源码候选是边缘进入/离开区间。参考 `CM_ClipBoxToBrush` 对每面求 hull 展开后的 `d1/d2`；进入时取 `max(d1-DIST_EPSILON,0)/(d1-d2)` 并保留最大进入值，离开时取 `(d1+DIST_EPSILON)/(d1-d2)` 并保留最小离开值，最后严格要求 `enterfrac < leavefrac`。`DIST_EPSILON=0.03125`。[进入与离开公式](../../../../Reference%20Code/CSGO-Source-Code/cstrike15_src/engine/cmodel.cpp:1587)、[严格相交条件](../../../../Reference%20Code/CSGO-Source-Code/cstrike15_src/engine/cmodel.cpp:1660)、[常量](../../../../Reference%20Code/CSGO-Source-Code/cstrike15_src/public/coordsize.h:35) 应先核对这一输入是否已经从 z 顶面离开才进入负 Y 面，再比较 native convex 的边缘处理。公式得到相符结果只能建立参考算法解释；不能声称已确认 L4D2 的实际二进制执行路径。

同一命令客户端 [line 319](../../../../TestLog/官方原理复刻测试/C02/2/portal_movement_probe_20261023_172237_43880_2.c02.jsonl:319)的 `seq15603` 也走 bbox-direct、相同 mask/起点/extents，但 delta 不同。因此它即使命中并与 local 相符，也不能描述成“同一 Ray 在客户端命中、服务端 miss”；双端相同 command 并不自动意味着每条内部查询输入相同。

“当前误扫 disabled func_brush / bmodel”也只是待证候选。收集器从根节点走区域相交的树和 leafBrushes 引用，再去重和按 plane 剔除，**不是遍历全 brush 数组直接全部建模**；QueryStorage 的树 root 为 0。[收集路径](../../../../src/Portal/PortalQueryComparisonPolicy.cpp:60)、[树视图](../../../../src/Portal/PortalBspData.cpp:333) 当前 sidecar 没保存 leaf 路径、submodel headnode/brush membership 或实体启用状态，无法从 brush ID、DETAIL 位或某一面朝向断定它属于 func_brush，更无法断言运行时已关闭。需先检验七平面 swept-hull 与 native convex 结果，再决定是否需要补归属证据。

## 5. 下一步最小可验证工作

1. **用已有 schema2 快照做离线反例重放。** 优先第二份 line318 的 brush118，其次零 fraction 墙/地竞争及两份 server-loop 边界例。按原 planes、nativePlanes、region center、顺序、mask 和真实 Ray 重建；分别保留逐模型 raw 结果与 reduction。对照解析 halfspace sweep，并检查斜面边缘的 hull 展开、plane/side 是否为 bevel、编译凸体与原 BSP 平面的契约。不能用加大容差解释约 0.39 与 1 的差别，也不能仅交换候选顺序解释只有一个模型命中的大差异。
2. **先写结果字段契约，再写适配层。** 按 world/local/remote/tube/prop 分别规定 fraction、plane、contents、surface、entity、startsolid/allsolid 的来源。对同分竞争，当前 reduction 严格 `<` 留先者，官方模型组合也有明确顺序，但这不代表区域收集顺序已经复现引擎遍历；不能新增“地面优先”“SOLID 优先”或 contents OR 来追求零差异。[当前 reduction](../../../../src/Portal/PortalQueryComparisonPolicy.cpp:175) 如纯几何重放仍不能解释，才补最小的 leaf/submodel/命中面元数据；面级字段应以冻结版已证实的布局为依据。
3. **把 ground 阳性与初始重叠作为独立离线契约。** 现有两份 overlapSamples 均为 0；零长度位置查询本身不等于 startsolid 阳性。已有“内部起点、终点在外却 native allsolid=1”的严格失败仍成立，[已知反例](../c02-local-query-validation.zh-CN.md:44)。至少分别覆盖单/多候选的 start-inside exit、零长度在内/在外、象限可站立面及主 hull 落点保留；端点空查询不能取代整段 sweep。此步骤不要求用户重复原测试。

完成上述反例解释、元数据来源和重叠/ground 契约前，C02 仍不能关闭；C04 生命周期/物理代理协调也不由本次 native 模型创建释放平衡替代。本记录未改原 BSP、原返回或任何 allsolid flags。
