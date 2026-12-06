# C02 OUTER、环境拥有者与 ground / position 消费合同：本地源码核对

2026-10-25。承接 [C02 官方分组第一轮](../c02-group-round1-analysis.zh-CN.md)。本记录只读本地 `Reference Code/portal-sdk-2013` 主源及已有证据；不运行游戏、不修改 BSP、不替换运动、不验证 C04，不新增二进制分析工具。

**核心结论：现有 `with_environment()` 与 `ground()` 已表达各自局部选择规则，但不能代表完整玩家 consumer。** 仍须显式区分移动入口 ownership 快照、每次查询的当前 environment/readiness、BBox 的第二阶段 TraceEntity、ground 的直接内层分派，以及 position 的普通阻挡与 server proxy 分支。把每条分组结果都经过同一个 OUTER、或由门附近 Ray 推断玩家 ownership，均与这份源码不符。[移动作用域][M120]、[BBox / position][M682]、[ground][M397]

下文的“源码事实”只指本地 Portal 参照，不自动成为冻结 L4D2 二进制事实。主引用使用 `game/shared/portal`；`portal_gamemovement.cpp` 的 shared/server 副本 SHA256 相同：`93e543919d98c0d69afcbefb1afb613a5fbfdfc89c2d4577016d4d1910fd2dc9`。shared `portal_util_shared.cpp` SHA256 为 `d47337a890f68e228d102ea496a197571b2032d65bf5898b6856e41bef1b0606`。server util 副本文件 SHA 不同，本文不假定所有重复文件逐字相同。

## 1. force 的全部写入、作用域与终止行为

对本地 SDK `src` 的 `.cpp/.h` 搜索 `g_bAllowForcePortalTrace`、`g_bForcePortalTrace` 与 `m_bInPortalEnv`，除 shared/server 对应副本外，实际赋值只有下表；没有额外的 `CheckStuck` 临时禁用/恢复路径。

| 时点 | allow-force | force | 源码事实 |
| --- | --- | --- | --- |
| 文件全局初始化 | false | false | util `25–26`。[定义][U25] |
| `ProcessMovement` 入口 | `m_bInPortalEnv` | `m_bInPortalEnv` | `141` 只测试玩家 `m_hPortalEnvironment != NULL`；不检查 simulator ready。`143–144` 写入两个全局值。[入口][M120] |
| `_With` 采用 portal 路径 | 保持 | 若 allow 为 true，则置 true | `374–377` 的返回 real 分支不写 force；`380–382` 才可能置位。null/unready 普通 trace 分支也不写 force。[OUTER][U357] |
| `PlayerMove()` 返回后 | 保持 | 保持 | 继续执行 `FinishMove()`，force 覆盖它的执行期。[移动调用][M120] |
| `FinishMove()` 返回后 | false | false | `151–152` 直接清零，不恢复进入前的旧值。[退出][M120] |

因此正常移动入口只生成 `(false,false)` 或 `(true,true)`；现有 `with_environment(force=False, allow_force=True)` 默认组合是可测试的抽象状态，**不能自动称作官方 ProcessMovement 入口状态**。`CheckStuck` `613–663` 在 `BaseClass::CheckStuck()`、portal 修复、再次 BaseClass 检查之间没有任何 force 赋值；也没有暂存或恢复旧 force。[CheckStuck][M613]

作用域与每次查询使用的 owner 不是同一份快照：`ProcessMovement:141` 只在入口采样，`TracePlayerBBox:698` 每次读取当前玩家 handle。源码没有因中途 release/transfer 自动重算两个全局值；当前 handle 变 null 或 simulator 不 ready 时，`_With` 返回 real，但仍保留当时 force，直到函数尾清零。反过来，入口无 owner、稍后出现 handle 时，allow 仍为 false，不能自行把 force 锁成 true。[移动入口][M120]、[BBox][M682]、[OUTER][U357]

这份源码没有 RAII、异常处理或嵌套作用域恢复。离线模型可以用上下文退出保证自身清理，但应标明这是模型的防误用机制；源码可确认的终止点只有 `PlayerMove` 和 `FinishMove` 正常返回后的 `151–152`，不能声称异常退出也已获源码证明。[ProcessMovement 全函数][M120]

建议作用域输入至少包含 `domain / player_identity / movement_execution_id / entry_environment_handle`；查询另带 `current_environment_handle / simulator_ready / query_kind / sequence`。这些是离线接口建议，不是已恢复的 L4D2 ABI。仅 `cmd/tick` 不能自动充当唯一 execution，分组第一轮已明确保留预测重复。[第一轮身份与双域关联](../c02-group-round1-analysis.zh-CN.md)

## 2. 玩家何时确实拥有 environment

server 的权威链是 simulator ownership → callback → player handle；Ray hole 命中只是碰撞几何条件，并不建立 ownership。

| 链路 | 明确条件 / 操作 | 主源 |
| --- | --- | --- |
| `StartTouch` | 门 activated 且 linked；实体通过 `IsEntityTeleportable`；world AABB 中心严格在门前；通过 `SharedEnvironmentCheck`；释放其他 owner 后 TakeOwnership | `prop_portal.cpp:1453–1475`。[StartTouch][P1435] |
| 共享环境竞争 | 无 owner 或 owner 就是本 simulator 时通过；否则只有该实体中心到本门中心的平方距离严格小于到旧 owner 门中心时通过；相等不抢占 | `1534–1548,1558`。[SharedEnvironmentCheck][P1534] |
| 已在 Touch 内补 ownership | 不 active / 不 linked 先释放并返回；未拥有时通过 shared 检查，且中心在门前或是 `UTIL_IsSpaceEmpty` 判断的 stuck player，才 acquire | `1320–1328,1389–1427`。[Touch 前置][P1320]、[Touch acquire][P1389] |
| simulator TakeOwnership | 需要 local data 已 ready（Assert）；拒绝 null/world/shadow clone/vehicle，重复 owner 直接返回；mark owned，更新 hole flag，调用 callback，按配置接物理 ownership，刷新碰撞规则 | `PortalSimulation.cpp:669–705`。[TakeOwnership][S669] |
| handle 建立 / 撤回 | player take callback 置 `m_hPortalEnvironment=this`；release callback 只在 handle 仍等于本门时清空 | `prop_portal.cpp:1522–1531`。[callbacks][P1522] |
| transfer | 传送路径先旧门 `ReleaseOwnershipOfEntity(pOther,true)`，再 linked simulator `TakeOwnershipOfEntity` | `1161–1165`。[transfer][P1161] |
| 普通离开 | EndTouch 可先触发传送；向下门、中心在背面、duck-jump 的特殊情况延迟 release；其余 release；不是每个 EndTouch 都无条件立即清空 | `1488–1507`。[EndTouch][P1481] |
| 清理 | ReleaseOwnership 只处理本 owner，释放物理 ownership、清 hole flag、mark released、移除列表、必要时 recheck、callback、递归子实体 | `PortalSimulation.cpp:863–903`。[Release][S863] |
| 门移动 / 关闭 | NewLocation 先 ReleaseAll；deactivation/linkage loss 路径 detach + ReleaseAll；ReleaseAll 对普通 owned entity 调用移出洞与 release | `prop_portal.cpp:2062–2066,1960–1985`、`PortalSimulation.cpp:906–920`。[移动][P2062]、[linkage][P1960]、[批量释放][S906] |

`TakeOwnership` 的“general ownership”不等于物理 ownership；前者独立存在，并由 `IsSimulatingVPhysics()` 决定是否继续接入物理模拟。这是 C04 继续独立的源码理由之一，不能用自有碰撞模型 create/destroy 计数代替。[TakeOwnership][S669]

客户端 `m_hPortalEnvironment` 是 `RecvPropEHandle`，server 对应 `SendPropEHandle`。因此可以把“有权威 handle”作为 consumer 输入；不能在离线重放里由距离、hole 命中、candidate clear 或 `FirstAlongRay` 发现一扇门来代替这条事实。[server 网络字段][SP168]、[client 网络字段][CP283]

Readiness 也须独立：`IsReadyToSimulate()` 精确表达式是 `localDataReady && linkedSimulator && linkedSimulator.localDataReady`，不是只看 activated/linked handle。`DetachFromLinked` 最终清空 simulator link；它与 player handle 清理通过不同链路完成。[ready][SH457]、[detach][S2292]

## 3. 查询入口不能合并成一种 OUTER

| 入口 | environment 由谁给出 | 实际分派 / 限制 |
| --- | --- | --- |
| `UTIL_Portal_TraceRay_With(portal,...)` | 调用者明确给 portal；BBox 给当前玩家 handle | null / not-ready → 普通 real trace；否则 real + inner，再 OUTER 选择。[U357] |
| 无 portal 参数的 `UTIL_Portal_TraceRay(ray,...)` | `FirstAlongRay` 选几何相交门 | `fMustBeCloserThan=2`，然后普通模式调用 `_With`；bullet flag 走独立 bullets 路径。只返回相交门，不 acquire owner。[U535] |
| 显式 portal 参数的 `UTIL_Portal_TraceRay(portal,...)` | 调用者必须保证可用 | **只有 inner**。没有 null fallback；`577` Assert 中及 `592` 实际路径均会解引用 portal。unready 仅 Assert，release build 不会自动回退 real。[U572] |
| `TracePlayerBBox` | 当前玩家 handle | 玩家 mins/maxs 构造 hull → `_With` → 可选 `TraceEntity` 补查。[M682] |
| `TestPlayerPosition` | 经 BBox 当前 handle | `TracePlayerBBox(pos,pos,MASK_PLAYERSOLID,...)`，然后消费结果；零位移不会把非零 extents hull 变为 point ray。[M682]、[Ray Init][R85] |
| `TracePlayerBBoxForGround2` | helper 入口读取玩家 handle | 每个象限直接调用显式 portal **inner** 或普通 trace；不经 `_With`，也不经 BBox 补查。[M397] |

`FirstAlongRay` 只接受 active+linked、交点 `>=0` 且严格小于当前门 fraction、门法线 dot delta `<0` 的门；几何探测与 ownership 含义分开。零 delta 不通过该方向条件。`UTIL_DidTraceTouchPortals` 对 swept 先按 `trace.fraction + .0001f` 找门；找不到且为 hull 时才对 `trace.endpos - ray.startOffset` 做 box/portal 相交，多个候选按距离选择。它不会设置 player handle。[FirstAlongRay][U182]、[touch 检测][U435]

**ground 的 server/client 差别不能抹平：** server 在 helper `407–410` 将 not-ready portal 局部置 null，走普通 trace；client 没有这个分支，会继续调用显式 inner。对于 client “有 handle 但 not-ready”，源码要求的 inner precondition 未满足，离线应报告 unavailable / violated precondition，不要伪造安全 real fallback。[M397]、[U572]

filter 也不是各入口相同：BBox client 使用 `CTraceFilterSimple`；server 把相同 base filter 包在 `CTraceFilterTranslateClones` 中。clone wrapper 对 shadow clone 先找原实体与 owner，只有原实体在 portal hole 时才把原实体交给 actual filter，否则拒绝；普通实体原样交给 actual filter。ground 使用的 `ignore,collisionGroup` 显式 inner 重载仅构造 `CTraceFilterSimple`，没有这个 wrapper。当前 world-only 分组不验证这些实体过滤差异，仍属于独立接入条件。[BBox filter][M682]、[clone filter][SC1067]、[ground 重载][U781]

## 4. OUTER 选择与 BBox 第二阶段

`_With` 的顺序如下；下列 PortalTrace / linked trace 均应是已经查询及变换后的输入，不意味着本记录执行了 native collision。[U357]

1. null/unready：只要 real，force 原值保持。
2. ready：分别求 RealTrace 与显式 inner PortalTrace。
3. 若 `!force && !real.startsolid && portal.fraction <= real.fraction`，返回 real。包含同 fraction；**不是取最近**。
4. 其余情况采用 portal；若 allow 为 true，则 force 置 true。
5. 仅 true ray（`m_IsRay`）才有 linked point trace 补查。swept 要求 normalized delta dot portal forward `<0`；unswept 使用初始 dot=-1，方向 gate 通过。linked 必须严格更近且 `DidTraceTouchPortals(ray,linked)` 为真才覆盖。
6. 此时胜出结果 `fraction<1`，只把 `contents` 与整个 `surface` 从 real 覆盖回来；entity、normal、distance、startsolid/allsolid 等保持胜出结果。`fraction==1` 时不做这次回填，即便其他标志不正常也不擅改。

point linked helper 本身先做坐标变换并 assert isRay；无 linked portal 或 `RayIsInPortalHole==false` 时返回带入口元数据的 clear，否则查 linked 的 inner 并把 start/end/plane 变换回入口空间。因此调用接口中的 `linked` 必须表示这一步已完成的结果，不能把 raw remote group trace 当成它。[linked helper][U795]

BBox 的后置步骤容易漏掉：`pm.fraction==1 && DidTraceTouchPortals(ray,pm) && sv_player_trace_through_portals` 才运行 `UTIL_Portal_TraceEntity`；该 cvar 本地默认 `1`。只有 `temp.DidHit() && temp.fraction<pm.fraction && !temp.startsolid && !temp.allsolid` 才整份覆盖 pm。覆盖发生在 `_With` 之后，**不会再重新执行 OUTER real surface/contents 回填**。DidHit 精确定义为 `fraction<1 || allsolid || startsolid`。[BBox][M682]、[cvar][M31]、[DidHit][GT86]

不要把现有五组 `environment()` 输出冒充 `TraceEntity` 输出。后者 server 从 `GetSimulatorThatOwnsEntity` 查 owner，client 从 player handle 查；owner 为 null 则采用 `SweepCollideable` realTrace。其 brush 顺序是 local world → remote world → wall → tube，world/remote/wall 还可由 startsolid 覆盖，remote world gate 包含 `sv_portal_trace_vs_world` 且这一段没有 `RayIsInPortalHole` 条件；这些都不同于当前 inner Ray 五组归并。后置消费者可以先以“已提供的 TraceEntity 结果”做纯值建模；没有该结果时必须单列 unsupported，不能复用五组结果补齐。[TraceEntity 入口][U838]、[TraceEntity brush][U915]

## 5. ground：提前退出只是中间结果

helper 保存输入 full-hull 的 fraction/endpos。四象限顺序为 `--, ++, -+, +-`；XY bounds 用 `MIN(0,max)` / `MAX(0,min)` 切分，Z bounds 保持。每次以“entity 非 null 且 normal.z >= 0.7”决定提前返回，未检查 fraction、startsolid 或 allsolid。成功时其它字段来自该象限；全失败时来自最后象限；无论结果如何仅恢复原 full fraction/endpos。[M397]

`CategorizePosition` 的消费顺序另有合同：[M494]

1. 先 CheckWater；observer 返回。
2. `velocity.z>140` 或向上爬梯直接 clear ground，不执行这组向下探测。
3. full BBox 查询 `origin → origin-(0,0,2)`，mask 为 `MASK_PLAYERSOLID`。
4. 只有 full `normal.z < 0.7` 才运行四象限 helper；不因 entity null、fraction=1 或 startsolid 单独决定跑 helper。
5. helper 后仍只看 `normal.z < 0.7`：太陡 clear ground（向上且非 noclip 时 friction=.25）；否则 `SetGroundEntity(&pm)`。helper 的“找到支持”bool 不是实际 C++ 返回值，不能代替此 consumer 判据。
6. `SetGroundEntity` 再用 `pm ? pm.entity : NULL` 决定真正 ground；有 entity 才分类地面 surface/material/friction、处理 touched entity，并清垂直速度。即使最后象限 normal 足够平而 entity null，最终也仍无 ground。[Base SetGroundEntity][G3591]、[surface consumer][G921]
7. 若真正 ground 存在，且 water level<waist、`!pm.startsolid && !pm.allsolid`、fraction 非零，则 snap 到 pm.endpos。该 endpos/fraction 是**原 full-hull**值，不能换成支持象限自身更远的终点。[M494]

由此，支持、接地身份、材质、允许下贴是不同输出，不能压缩成 `grounded = ground_helper.accepted`。例如一个有 entity、normal.z=1、startsolid=true 的象限满足 helper，但禁止本段 snap；一个最后象限 normal.z=1、entity=null 的全失败结果会走 `SetGroundEntity(&pm)`，而 base 最终清 ground。[M397]、[M494]、[G3591]

阈值源码写作无 `f` 后缀的 `0.7`。真实 float32 normal.z 的 `.7f` 约为 `0.699999988079071`，提升到 double 后仍小于 `0.7`；纯值 fixture 应至少固定这一边界，不能把 Python 的字面 `.7` 当成引擎存储后的 `.7f`。本段是由源码比较和 C++ 数值类型导出的离线边界，不声称已观察该边界的游戏事件。[M397]

## 6. TestPlayerPosition：实体、contents 与副作用顺序

这是零位移的**玩家 hull**，经 BBox 包装后才消费结果；`is_swept=false` 不意味着 `is_ray=true`，二者分别由 delta 和 extents 决定。[M682]、[R85]

| 顺序 | 条件 | 源码输出 |
| --- | --- | --- |
| 1 | `startsolid && entity != NULL && (contents & MASK_PLAYERSOLID)` | 返回该 entity 的 handle，表示普通位置阻挡 |
| 2（仅 server） | 前项未进入，且 `startsolid && entity != NULL && IsPortalSimulatorCollisionEntity(entity)` | 设置 `m_bStuckOnPortalCollisionObject=true`，返回 INVALID |
| 3 | 其余 | 返回 INVALID |

出处是 `portal_gamemovement.cpp:721–742`。[M714] 普通分支优先：proxy entity 若 contents 命中玩家 solid mask，也会先返回 handle，不会进特殊分支。allsolid、fraction、非零 contents 本身都不够；例如 `allsolid=true,startsolid=false` 不进入这两项。entity 必须保留 null/非null 语义，不能以“world 的符号 ID=0”误判为空。

server 特殊分支不是“确认安全无碰撞”：它返回 INVALID 的同时请求后续恢复；`portal_player.cpp:664–669` 读取该 flag，使用当前 environment 的 previous forward 做 Teleport，再清 flag。这是实际运动副作用，当前离线工作只报告 `would_set_proxy_stuck`，不执行，也不据此关闭 C04。[flag consumer][SP664]

`_DEBUG` 普通阻挡分支还有一次相同 `TracePlayerBBox(pos,pos,...)` 调试重查（`723–726`），随后按第二次 pm 的 entity 返回 handle；源码注释说明用于追踪 stuck。这会增加一次真实查询，可能触发已有 OUTER 状态逻辑。离线按生产语义建模时应注明未模拟这次调试重复；若重放 Debug 的精确调用序列，就不能把重复当噪声删除。[M714]

Base CheckStuck 将 INVALID handle 解释为本次无普通 stuck 并 ResetStuckOffsets/return 0；它没有代替 proxy 专门的恢复请求。因此位置 consumer 应返回至少“阻挡 handle / 是否设置 proxy flag”，不能只有单个 clear 布尔量。[Base CheckStuck][G3377]

## 7. 对已有契约的补齐点与重放边界

核对入口时 `tools/portal_trace_contract.py` 已有 `with_environment` 与 `ground`。下表记录其已有范围及不能外推的地方；不要求把 native ABI、ownership 机制或 TraceEntity 内部实现塞入纯值函数。

| 已有部分 | 确认 / 待补 |
| --- | --- |
| OUTER real 门槛、force 单次返回、point linked 门槛、fraction<1 仅 contents/surface 覆盖 | 与本地 `_With` 一致。`ready` 目前聚合了 portal 存在/ready，数据层最好分开，以免产生已观察 owner 的错觉。[U357] |
| `allow_force=True, force=False` 默认 | 函数可接受，但不是本版移动入口初始状态；需显式移动 begin/end 模型并保留每次当前 handle。[M120] |
| `ground(full, four_results)` | 选择和字段保留与 helper 一致；缺 per-quadrant inner/real 分派、client unready precondition，以及后续 CategorizePosition/SetGroundEntity/snap 顺序。[M397]、[M494] |
| entity 用 Python truthiness | 模型使用 `None` 表示 null 时应比较 `is not None`，或要求所有非空符号均 truthy；否则合法符号 `0` 会被误解成 null。此项是纯值表示问题，不是 native 指针安全结论。[M397]、[M714] |
| BBox 后置 TraceEntity、position、proxy flag、Debug 重查 | 原契约未建模；需单列已提供结果/不具备结果，保留分支优先级。[M682]、[M714] |

可先新增纯值接口：`movement_scope(entry_owner)`、`outer_query(current_owner,ready,real,environment)`、`bbox_consumer(outer,touch,enabled,trace_entity_result)`、`ground_dispatch(domain,owner,ready)`、`categorize_ground(full,quadrants,velocity,water,observer,move_type)`、`position_consumer(trace,mask,domain,is_proxy)`。名称仅是接口建议；输出应同时含分支原因、trace、force 前后、字段来源与未满足前置条件，且查询数据不应自行造出 ownership。

本轮组日志已证明只读内层候选、Ray 与 C03 事件关联；没有记录官方玩家 environment handle、force 完整生命周期或全部 BBox 后置结果。故对 1,060 个真实 Ray 跑 `owner absent / owner present+ready / owner present+unready` 是有价值的**反事实矩阵**，但不能选一个“最像穿门”的状态宣布真实 OUTER 已复现。ground 的单条象限事件也不能直接当作拥有 full trace 与四象限先后关系的完整调用。[第一轮已知边界](../c02-group-round1-analysis.zh-CN.md)

已有冻结 L4D2 证据还明确了两个不能混用的边界：ground helper 在 bool 参数要求时才恢复 fraction/endpos，而 Portal helper 无该参数、总是恢复；L4D2 position helper 是独立 slot5 查询，已有记录只明确 contents/entity 与 handle 返回，不能因 Portal 参照就给 L4D2 追加 `startsolid` 判据。进一步冻结 L4D2 的确切消费者须使用 REA；本记录没有对此作新二进制断言。[既有辅助查询证据](c03-round2-auxiliary-query-research.zh-CN.md)

优先有区分力的离线例：force 入口 TT/FF 与中途 owner 变动；null/unready OUTER；portal 更近/同分/更远及 real startsolid；BBox fallback 严格门槛与独立元数据；ground 第 1/2/3/4 象限成功、全失败、无 entity 平面、支持但 overlap 禁止 snap、float32 .7 边界；position 普通 mask 命中、proxy mask 不命中、proxy mask 命中、只有 allsolid、clear 带入口 contents。它们固定消费者，不代替出口 remote 胜出的 native 阳性、真实地面支撑、游戏 position overlap 或 C04 验收。

[U25]: <G:/Code_Project/Visual Studio 2022 Project/3918831/Github/l4d2-internal-base/Reference Code/portal-sdk-2013/src/game/shared/portal/portal_util_shared.cpp:25>
[U182]: <G:/Code_Project/Visual Studio 2022 Project/3918831/Github/l4d2-internal-base/Reference Code/portal-sdk-2013/src/game/shared/portal/portal_util_shared.cpp:182>
[U357]: <G:/Code_Project/Visual Studio 2022 Project/3918831/Github/l4d2-internal-base/Reference Code/portal-sdk-2013/src/game/shared/portal/portal_util_shared.cpp:357>
[U435]: <G:/Code_Project/Visual Studio 2022 Project/3918831/Github/l4d2-internal-base/Reference Code/portal-sdk-2013/src/game/shared/portal/portal_util_shared.cpp:435>
[U535]: <G:/Code_Project/Visual Studio 2022 Project/3918831/Github/l4d2-internal-base/Reference Code/portal-sdk-2013/src/game/shared/portal/portal_util_shared.cpp:535>
[U572]: <G:/Code_Project/Visual Studio 2022 Project/3918831/Github/l4d2-internal-base/Reference Code/portal-sdk-2013/src/game/shared/portal/portal_util_shared.cpp:572>
[U781]: <G:/Code_Project/Visual Studio 2022 Project/3918831/Github/l4d2-internal-base/Reference Code/portal-sdk-2013/src/game/shared/portal/portal_util_shared.cpp:781>
[U795]: <G:/Code_Project/Visual Studio 2022 Project/3918831/Github/l4d2-internal-base/Reference Code/portal-sdk-2013/src/game/shared/portal/portal_util_shared.cpp:795>
[U838]: <G:/Code_Project/Visual Studio 2022 Project/3918831/Github/l4d2-internal-base/Reference Code/portal-sdk-2013/src/game/shared/portal/portal_util_shared.cpp:838>
[U915]: <G:/Code_Project/Visual Studio 2022 Project/3918831/Github/l4d2-internal-base/Reference Code/portal-sdk-2013/src/game/shared/portal/portal_util_shared.cpp:915>
[M31]: <G:/Code_Project/Visual Studio 2022 Project/3918831/Github/l4d2-internal-base/Reference Code/portal-sdk-2013/src/game/shared/portal/portal_gamemovement.cpp:31>
[M120]: <G:/Code_Project/Visual Studio 2022 Project/3918831/Github/l4d2-internal-base/Reference Code/portal-sdk-2013/src/game/shared/portal/portal_gamemovement.cpp:120>
[M397]: <G:/Code_Project/Visual Studio 2022 Project/3918831/Github/l4d2-internal-base/Reference Code/portal-sdk-2013/src/game/shared/portal/portal_gamemovement.cpp:397>
[M494]: <G:/Code_Project/Visual Studio 2022 Project/3918831/Github/l4d2-internal-base/Reference Code/portal-sdk-2013/src/game/shared/portal/portal_gamemovement.cpp:494>
[M613]: <G:/Code_Project/Visual Studio 2022 Project/3918831/Github/l4d2-internal-base/Reference Code/portal-sdk-2013/src/game/shared/portal/portal_gamemovement.cpp:613>
[M682]: <G:/Code_Project/Visual Studio 2022 Project/3918831/Github/l4d2-internal-base/Reference Code/portal-sdk-2013/src/game/shared/portal/portal_gamemovement.cpp:682>
[M714]: <G:/Code_Project/Visual Studio 2022 Project/3918831/Github/l4d2-internal-base/Reference Code/portal-sdk-2013/src/game/shared/portal/portal_gamemovement.cpp:714>
[P1161]: <G:/Code_Project/Visual Studio 2022 Project/3918831/Github/l4d2-internal-base/Reference Code/portal-sdk-2013/src/game/server/portal/prop_portal.cpp:1161>
[P1320]: <G:/Code_Project/Visual Studio 2022 Project/3918831/Github/l4d2-internal-base/Reference Code/portal-sdk-2013/src/game/server/portal/prop_portal.cpp:1320>
[P1389]: <G:/Code_Project/Visual Studio 2022 Project/3918831/Github/l4d2-internal-base/Reference Code/portal-sdk-2013/src/game/server/portal/prop_portal.cpp:1389>
[P1435]: <G:/Code_Project/Visual Studio 2022 Project/3918831/Github/l4d2-internal-base/Reference Code/portal-sdk-2013/src/game/server/portal/prop_portal.cpp:1435>
[P1481]: <G:/Code_Project/Visual Studio 2022 Project/3918831/Github/l4d2-internal-base/Reference Code/portal-sdk-2013/src/game/server/portal/prop_portal.cpp:1481>
[P1522]: <G:/Code_Project/Visual Studio 2022 Project/3918831/Github/l4d2-internal-base/Reference Code/portal-sdk-2013/src/game/server/portal/prop_portal.cpp:1522>
[P1534]: <G:/Code_Project/Visual Studio 2022 Project/3918831/Github/l4d2-internal-base/Reference Code/portal-sdk-2013/src/game/server/portal/prop_portal.cpp:1534>
[P1960]: <G:/Code_Project/Visual Studio 2022 Project/3918831/Github/l4d2-internal-base/Reference Code/portal-sdk-2013/src/game/server/portal/prop_portal.cpp:1960>
[P2062]: <G:/Code_Project/Visual Studio 2022 Project/3918831/Github/l4d2-internal-base/Reference Code/portal-sdk-2013/src/game/server/portal/prop_portal.cpp:2062>
[S669]: <G:/Code_Project/Visual Studio 2022 Project/3918831/Github/l4d2-internal-base/Reference Code/portal-sdk-2013/src/game/shared/portal/PortalSimulation.cpp:669>
[S863]: <G:/Code_Project/Visual Studio 2022 Project/3918831/Github/l4d2-internal-base/Reference Code/portal-sdk-2013/src/game/shared/portal/PortalSimulation.cpp:863>
[S906]: <G:/Code_Project/Visual Studio 2022 Project/3918831/Github/l4d2-internal-base/Reference Code/portal-sdk-2013/src/game/shared/portal/PortalSimulation.cpp:906>
[S2292]: <G:/Code_Project/Visual Studio 2022 Project/3918831/Github/l4d2-internal-base/Reference Code/portal-sdk-2013/src/game/shared/portal/PortalSimulation.cpp:2292>
[SH457]: <G:/Code_Project/Visual Studio 2022 Project/3918831/Github/l4d2-internal-base/Reference Code/portal-sdk-2013/src/game/shared/portal/PortalSimulation.h:457>
[SP168]: <G:/Code_Project/Visual Studio 2022 Project/3918831/Github/l4d2-internal-base/Reference Code/portal-sdk-2013/src/game/server/portal/portal_player.cpp:168>
[SP664]: <G:/Code_Project/Visual Studio 2022 Project/3918831/Github/l4d2-internal-base/Reference Code/portal-sdk-2013/src/game/server/portal/portal_player.cpp:664>
[CP283]: <G:/Code_Project/Visual Studio 2022 Project/3918831/Github/l4d2-internal-base/Reference Code/portal-sdk-2013/src/game/client/portal/c_portal_player.cpp:283>
[G921]: <G:/Code_Project/Visual Studio 2022 Project/3918831/Github/l4d2-internal-base/Reference Code/portal-sdk-2013/src/game/shared/gamemovement.cpp:921>
[G3377]: <G:/Code_Project/Visual Studio 2022 Project/3918831/Github/l4d2-internal-base/Reference Code/portal-sdk-2013/src/game/shared/gamemovement.cpp:3377>
[G3591]: <G:/Code_Project/Visual Studio 2022 Project/3918831/Github/l4d2-internal-base/Reference Code/portal-sdk-2013/src/game/shared/gamemovement.cpp:3591>
[R85]: <G:/Code_Project/Visual Studio 2022 Project/3918831/Github/l4d2-internal-base/Reference Code/portal-sdk-2013/src/public/cmodel.h:85>
[GT86]: <G:/Code_Project/Visual Studio 2022 Project/3918831/Github/l4d2-internal-base/Reference Code/portal-sdk-2013/src/public/gametrace.h:86>
[SC1067]: <G:/Code_Project/Visual Studio 2022 Project/3918831/Github/l4d2-internal-base/Reference Code/portal-sdk-2013/src/game/server/portal/physicsshadowclone.cpp:1067>
