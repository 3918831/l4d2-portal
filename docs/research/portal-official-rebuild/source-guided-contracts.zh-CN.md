# 源码引导的实现合同

开发分支 `codex/portal-source-guided-rebuild`。[当前架构决定](#task5-design)与[执行队列](../../superpowers/plans/2026-12-06-portal-source-guided-rebuild.zh-CN.md#task5)于 2026-12-13 更新。[首版行为目标](../../superpowers/specs/2026-10-10-portal-official-mechanism-scope.zh-CN.md)保持不变。带日期的进度及候选记录供追溯。

## 1. 来源与活跃路径

`L/` = `Reference Code/left4dead2_src/src/`，快照 `c6e36f88f0ce10ee115451060d56d3efe0b46c82`。`P/` = `Reference Code/portal-sdk-2013/src/`，保留本地修改；精确来源见[身份基线](source-guided-baseline.zh-CN.md)和[核实报告](2026-12-06-l4d2-source-assessment.zh-CN.md)。冻结目标模块与既有证据继续使用[能力矩阵](l4d2-capability-matrix.zh-CN.md)，源码不是目标 ABI 的替代品。

| 路径 | 构建选择与含义 |
| --- | --- |
| L4D2 client/server | `game/client/client_left4dead2.vpc:11,51,192,300` 与 `game/server/server_left4dead2.vpc:9,17,101,239` 引入 base、CS、Terror movement；`CLIENT_DLL` / `GAME_DLL` 分域，`TERROR` 和 `CSTRIKE_DLL` 共同生效。 |
| Portal | `client_portal_base.vpc:16,145` / `server_portal_base.vpc:16,289` 单独选择 `PORTAL` 和 Portal movement；不是 L4D2 已内建可调用的 Portal 类。顶层 `vpc_scripts/projects.vgc` 的 Portal 项目条目还被注释。 |
| 活跃 BBox / hull | `L/game/shared/gamemovement.h:314–346` 为内联实现；同名 cpp:880–892 在 `#if 0` 中。缓存列表覆盖查询时走 slot 8，否则 slot 5。 |
| Portal 交叉核对 | 两棵树实际 shared `portal_gamemovement.cpp:682` 均有环境 trace 与后置 TraceEntity；新树多了 owner 一致性断言和实例尺寸。新 simulator:698/892 与旧 `P/game/shared/portal/PortalSimulation.cpp:669/863` 对应 Take/Release。两个 Portal solver 仍是四参数，不能覆盖 L4D2 六参数合同。 |

本项目真正的接口绑定在 `src/Entry/Entry.cpp:312–377`，不是只有 include 的 `SDK.cpp`：client Prediction、双域 GameMovement、EngineTraceClient003、VPhysicsCollision007、VSERVERTOOLS001。审计从实际消费者反查，见 [SDK 审计](sdk-audit.zh-CN.md)。

证据标签：**S** 源码事实；**B** 匹配 SHA 的目标二进制事实；**R** 运行观察（注明游戏或独立进程）；**D** 实现设计；**U** 主观反馈。下面的设计草案不自动提升 B/R 等级。

## 2. 需求到实现责任

| 需求 / 能力 | 生产者 → 消费者；失效边界 | 源码链与当前资产 / SDK 依赖 | 已有证据、剩余问题与下一判定 |
| --- | --- | --- | --- |
| R01 / C01,C02 | 地图几何快照、门对局部环境 → hull 查询；map 或门版本变化失效 | `L/engine/enginetrace.cpp` → simulator CreatePolyhedrons/分组；`PortalGroupGeometry/Native/Policy`，BSP 只读访问器，EngineTrace/物理 adapter | S+B+R：局部 brush、分组及原生模型；static prop/displacement、完整 surface 与准备失败未闭合。先固定 full-hull/覆盖合同，再补相应提取边界。 |
| R02 / C02,C03 | 门实际 pose、孔径 → 变换、局部查询、renderer；pose/尺寸换代失效 | simulator SetSize/MovedOrResized、portal_util_shared；`PortalTransform`、`PortalGroupGeometry` | S：工具函数有 ray-only/AABB 限制；纯值旋转夹具可复用。先证明完整 hull 对斜面/roll 的投影与孔径关系，不能用中心射线代替。 |
| R03 / C03 | 本域命令与 Terror movement → scoped 查询；命令退出/实体换代失效 | Terror WalkMove → UpdatePosition → helper hull；base Try/Step/Stuck、Position、Ground；`PortalMovementProbe`、`PortalConsumerProbe`、GameMovement/CMoveData | B+R：BBox→slot8 及辅助查询已见；保留 L4D movement 整体和参数。以实际 query 的 hull/mask/filter 选环境，禁止全局 TraceRay 无条件替换。 |
| R04 / C02,C03,C04 | 完整玩家 hull 与环境归属 → 半进入、退回、提交；门/entity/map 换代失效 | Portal movement/simulator ownership、L4D player physics；现有 transform/transition 与只读 probes | S/B/R 各有局部证据，实际接管无证据。先有纯值占用和 query 合同，再证下一物理步、停止/退回及高速场景。 |
| R05 / C05 | 两域中有效实体、当前 collision rules → 跨门实体查询及宿主响应；删除/serial 变化失效 | `enginetrace.cpp:1201–1295` 类型分派，Portal 后置 TraceEntity；EntityList/ServerTools/实体 adapter | S：owned moveables 不包含所有感染者；R：完整远端阻挡仍缺。实体资格按原 mask/filter/类型，后续分别证明角色、prop 的表示与响应，不能仅复制刚体名单。 |
| R06 / C06 | 唯一跨面提交者 → position/velocity/command angle、signed fall、eye/history；命令重放和版本变化分别处理 | server/client PreThink → shared fall → prediction comparison → ResetLatched；`PortalFallWrite`、`PortalEyeContinuity`、`PortalTransition`、Prediction | R：第 27—29 轮 fall 因果/回归可复用；S 解释双域写入不同。保留原生纠错；新路径需同命令幂等与读取回证，不能把旧路径成功当新时机成功。 |
| R07 / C07 | 玩家与当前武器身份、骨骼和门状态 → 两侧 body/worldweapon 表示，切枪/删除/门换代失效 | L4D2 的 `UpdateShadowWeapon`、Portal 的 `c_prop_portal` 筛选与 `c_portalghostrenderable`，复用现有渲染器 | [独立分支调研与实施顺序](evidence/2026-12-06-source-render-prediction.zh-CN.md#body-worldmodel)覆盖缺枪及 5E-12 斜穿闪帧。零售版手持模型状态和实体裁切路径待证，第一人称模型保持独立。 |
| R08 / C07,C08 | 递归视图与资源管理 → 门景和父视图恢复；关闭/早退/换图失效 | Portal stencil/RT/clip、ViewSetupVisEx/world lists；`L4D2_Portal`、`CustomRender`、`PortalRenderFixRenderer` | 既有门景可复用。服务端 SetupVisibility 决定数据可得性，客户端列表决定绘制；二者分别适配与验收。完整资源恢复仍需验证。 |
| R09 / C04,C08 | 门管理器发布新版本 → 环境/参与者/渲染观察者；占用中操作也触发换代 | simulator Take/Release → CollisionRulesChanged/RecheckContactPoints；当前 reset/cleanup | S 给出顺序，R 未覆盖新资源完整寿命。明确停止借用→释放引用→销毁自有资源，不能以禁用占用中开关门作为完成标准。 |
| R10 / C01,C02 | 放置与校准产出的实际 pose/轮廓 → render/collision 共用 | simulator 实例尺寸、当前 `PortalPlacementFloorSnap` / RenderFix / Transform | 当前默认尺寸存在 54、56 等不同用途值；都不能冒充最终模型实测值。纯值接口要求显式尺寸；校准只平移，不重置斜面/roll。 |
| R11 / C03,C08 | native 身份/覆盖检查与宿主状态 → 明确不可用/退出处理 | Terror 特殊状态分支、map/entity reset；现有 probes 的版本/poison 保护 | S/B/R 分别复用；未知状态保持原生处理、失败不输出伪 clear。正常有效放置的障碍场景不能归入退化豁免。 |
| R12 / C01—C08 | 可复用合同与证据登记 → 后续实现、审查和扩展 | 本文、SDK 审计、源报告、现有 fixtures | 后续新增 native 调用先登记依赖与证据；源事实无需重复泛逆向。非玩家自身传送只留接缝，本轮不加入需求。 |

## 3. 能力与接入草案

| 能力 | 当前可复用边界 | 尚不可调用/宣称完成的边界 | 下一具体动作 |
| --- | --- | --- | --- |
| C01 | 地图局部 brush 的只读快照、源平面/contents，已验证访问器 | 完整 static props/displacements、按所有模型类型提取与元数据 | 记录覆盖类型与 collection bounds；不完整区域返回 unavailable；在消费它之前核实具体 model adapter。 |
| C02 | polyhedron slot 8→compile14→query37→destroy16；五组选择和固定例 | 失败输入缺失的旧准备故障、任意姿态 full hull、游戏中寿命与完整 metadata | 保留输入封存和 poison 保护；只重放可用输入；不能从新源码猜 VPhysics 后端故障。 |
| C03 | 双域 scope、slot5/8、Position/Ground/SolidMask 已证 ABI | 未完整覆盖的正式替换、其他实体被推时的查询身份 | 分类实际消费者，包含辅助 hull、列表 fallback、mask 再读、handle 返回与 ground 恢复。 |
| C04 | player/controller/stand/crouch/solver 的冻结绑定与六参数转发 | cache 布局、代理启用/接触刷新/反馈/释放；空 controller 不是等效证明 | 默认保留宿主配置与创建生命周期；分别设计无代理和存在代理时的接入分支及证明，禁止为实验直接强开开关。 |
| C05 | 原生实体分类语义和已使用的实体身份接口 | 跨门 full-hull 动态实体查询、客户端缺失远端实体、必要物理响应 | 静态几何与实体结果分别求值后按实际消费者合并；source-owned moveables 只作参考名单。 |
| C06 | signed fall / eye 的生产、通知、读回与旧回归资产 | 新路径提交幂等、完整 native history 写法 | 单一提交者复用已证字段，client prediction replay 不复用 server 执行计数；ResetLatched 保持。 |
| C07 | 现有递归 renderer、近面 proxy、变换和视图调用 | body+当前 worldweapon 的裁切、viewmodel 连续、server PVS | 渲染只读共享门状态；后续单独证明实际 clip 消费者和双域可见性。 |
| C08 | 现有版本/线程限制、局部模型 guard、历史 cleanup | 全部新环境资源及 Hook 卸载、重复注入 | 新资源从创建起规定失效/借用/释放，最终以生命周期场景验收；进程寿命 Hook 限制不隐去。 |

草案分成六项职责：**不可变门对几何**、**只读局部环境与有所有权模型**、**查询消费者适配**、**玩家参与状态及物理联系**、**唯一提交者**、**只读呈现**。查询不写玩家；呈现不决定碰撞；命令记录不持有跨帧借来的 trace/filter/entity 指针。map、portal generation、entity serial 和域/命令执行身份必须显式携带。任务 3 将它们细化为代码任务单。

## 4. 不可被源码推断覆盖的差异

- Position：参考 `gamemovement.cpp:894–905` 用 contents/第二次 mask/有效 handle；冻结服务端还有 startsolid 差异。保留[外层消费者](c02-outer-consumers.zh-CN.md)与[双域 ABI](c02-consumer-readonly-candidate.zh-CN.md)证据，不统一成仅 startsolid 或仅 fraction。
- Ground：四象限顺序、提前退出和 fraction/endpos 恢复决定最终支撑；参考第三象限 0.7 不自动成为零售新写入常量。现有 wrapper 原样转发完整参数。
- 全 hull：`portal_util_shared` 中 ray-only/AABB 旋转限制和 BBox 的后置 TraceEntity 表明，五个静态组并非完整玩家碰撞实现。
- 六参数 solver 的最后两个参数在源码具有 cache 语义，但现有 adapter 继续 opaque；源级字段顺序不能用于游戏解引用。
- 非空模型、平衡 create/destroy、all-clear 对照、源中存在 Portal 类，均不能替代 C04/C05 或真实 movement 替换证据。

详细源链复用[物理/移动报告](evidence/2026-12-06-source-physics.zh-CN.md)、[渲染/预测报告](evidence/2026-12-06-source-render-prediction.zh-CN.md)；不重复复制原始日志或全部源码。

## 5. Task 3：接入决定与旧队列处置

| 旧工作 | 处置 | 保留的判定与理由 |
| --- | --- | --- |
| 普通命令、BBox→列表查询再采一轮 | **已证复用**，取消重复基线采集 | C03 基线已足够定位接缝；正式替换后才重测等价性及辅助路径，旧成功不等于替换成功。 |
| 泛查绕过 BBox 的原因、solver 末两参语义、fall 双域生产者、Portal 呈现职责 | **源码已回答，取消重复调查** | 使用 §1—4 及源报告；只对真正新增 native 边界补 REA，不重复逐函数逆向。 |
| 旧 planes 构建/错误 wrapper 候选、要求 raw native trace 每字段等于 BSP | **旧候选失去必要性，保留历史** | 已证 slot8 polyhedron 和 37 wrapper；验证最终消费者合同，保留 allsolid 反例与元数据责任，不以全字段相等作为通用门槛。 |
| C02 准备失败 | **仍需运行证明，重设计实验** | 继续采用同一 Build 路径，故障不能豁免。已有成功快照无法恢复失败网格/顺序，源码无 VPhysics backend。只需取得首次失败前完整 input 与 firstFailure/cleanup；不重跑全部走跳/三组采集。 |
| C02 ground/position/remote 阳性 | **已有离线阳性复用；产品路径仍需运行证明** | 在真实消费者接入后收集支撑、占位、出口更早命中，避免再收大量 all-clear。 |
| C04 空代理场景再泛采、直接强开开关 | **旧采样方式不继续**；等效行为/有效代理仍需证明 | 保持宿主配置；无代理分支证明普通实体交互、进入/退回/提交后下一物理步。存在代理时才验证接触/target/feedback 全链，不用 create/destroy 数量替代。 |
| 所有能力先通过完整 M2，再设计或做纯值实现 | **队列依赖取消** | 未证边界仅阻止其调用者。full-hull、门版本与状态规则可先实现；C04/C05 和最终验收均不降低。 |

**movement 接入：** 保留 Terror/CS/Base 的分派与普通参数。以已证双域命令 scope 为入口；BBox、辅助 hull、Position、Ground、Step/Stuck 的实际查询都进入一个环境查询服务。slot 5/8 是传输边界，不能仅凭“本线程正在 movement”便改写其他玩家/无关查询。每个请求携带玩家 serial、本域命令执行身份、调用者类别、原 hull/mask/filter；借用只在原调用期间有效。出口查询重新构造覆盖/实体集合，不复用入口 leaf list。调用者尚未匹配、几何覆盖缺失或 native 不可用时不启用该参与者的官方路径，绝不用伪 clear 掩盖缺口。

**消费者：** 普通 sweep、零长度占位与 Ground 的最终返回分开构造。Position 保留两次 mask/有效 handle 和双域差异；Ground 保留象限、支撑提前退出及原字段恢复；原生 trace metadata 指向本域有效对象。完整 static 查询后仍需两端实体查询，类似 Portal 的后置 TraceEntity，但不能照搬其 ray-only/旋转 AABB 限制。

**玩家物理：** 不新增一个强制启用的通用 player controller，也不更改 `sv_turbophysics` 等普通配置。参与者跟随宿主真实生命周期：无 controller 时走无代理接入并独立完成 C04 等效行为验证；有 controller/stand/crouch 对象时才允许相应参与分支，在已证过滤、接触刷新、目标、反馈、释放齐备前该分支不能启用。模型碰撞查询与物理接触使用同一门版本，原墙过滤只针对当前参与者与已替代的承载几何；旁人、孔径外与其他几何保持原规则。六参数 solver 保留末两参，未证 cache 布局不解引用。

**动态实体：** 以源 EngineTrace 的 custom/VPhysics/BSP/OBB/hitbox/BBox 分类和原 mask/filter 资格为依据。角色没有刚体仍是阻挡者；prop 的推挤/接触响应另由原生物理联系承担。查询代理只负责跨空间表示，不获得真实实体状态的写入权，不把障碍传送走。client 不具备的远端实体不能直接当不存在：需 server 可见性/数据适配后才能声称预测闭环。

**状态所有者：** 门管理器发布不可变 `mapEpoch + pairGeneration + calibrated frame/profile`；环境拥有自建模型，宿主拥有 BSP/实体/原物理对象。参与者键为 `mapEpoch + entityHandle/serial + domain`；每次命令另有 command number 与 execution/replay 身份。呈现只读同一门快照。命令完成记录要区分“已提交这次命令”与“预测重新执行需重建状态”，不能用一个全局 lastCommand 永久屏蔽 replay。

**唯一写入与失效：** 查询服务只产出结果；跨面提交器是 position/velocity/command angle/fall/eye 的唯一官方路径写入者，复用既有通知/读回。选择官方模式前关闭同字段旧 BSP/相机路径，禁止同时驱动。失效先撤销新借用，已在执行的命令结束后解除参与者/物理引用，刷新需要的原生接触，再销毁已知自有模型，最后释放呈现资源；未知所有权继续 poison 并要求重启。不能在查询回调中直接拆除仍被 native 持有的对象。占用中门操作的完整行为仍列 Task 7 验证，不能改成禁止操作。

<a id="task5-design"></a>

## 5.1　Task 5 架构复审与执行边界（2026-12-13）

当前排程只看[总计划 Task 5](../../superpowers/plans/2026-12-06-portal-source-guided-rebuild.zh-CN.md#task5)。以下决定适用于本地单人幸存者。早期允许只支持一个明确场景，未覆盖的情况保留原行为并记录局限。首版最终验收仍覆盖 R01–R12。

| 问题 | 决定 | 何时再扩展 |
| --- | --- | --- |
| 谁决定普通移动 | 由 L4D2 的 Terror / CS / Base 路径执行步行、抬步、蹲伏、解卡和落地。门环境只为已确认的本地参与者提供当前一次碰撞查询需要的结果。命令票据只证明调用身份。 | 真实差异指向某个消费者时，再检查对应的输入与返回。没有独立 StepMove 事件不能说明没有抬步。 |
| 从哪里拿阻挡信息 | 复用校准后的门对、完整玩家盒和同一环境的静态几何。出口使用自己的候选和有效过滤依据。原调用只执行一次，不能从最终命中反推未访问对象，也不能在返回后再次调用原过滤器。 | 先回答一个真实出口障碍能否被辨认。缺少成员、有效决定或当前身份时保留原结果，指出缺项，改查该缺项的来源。 |
| 客户端需要哪些信息 | 首先比较同室同一物件在服务端及本地预测时是否可用、可碰撞，按各自的身份与寿命判断。客户端缺失证据时标成未知。保留正常预测纠正。 | 看到两端差异再区分可见性、休眠、交付、时序与过滤。完整收发追踪和跨域同步证明只约束实际依赖该办法的实现。单个阳性也不能证明全量库存。 |
| 玩家物理怎样介入 | 保留实际配置。按 §5 的自然代理与无代理分支处理 C04。观察进门、退回和提交后的下一物理步，另看旁人是否受影响。 | 只有出现对应对象或真实反馈问题时才深入该分支。物理拉回、持续穿透或非参与者异常均应停用试验。 |
| 谁可以提交结果 | 查询和诊断不写玩家状态。实际穿越由一处提交位置、速度、命令角及既有 fall / eye 连续性。退回、受阻、同次重放不得重复提交。 | 在启用写入前核对旧路径已退出、作用对象和失效恢复。普通运动与未参与对象继续由原有路径处理。 |

**取舍依据**　[两套准备参数](task5-movement-command-progress.zh-CN.md)都能解释历史选路。[完整路径对照](task5-full-ray-progress.zh-CN.md)表明入口结果完全相同仍可对应不同的出口碰撞。[过滤检查](task5-movement-filter-progress.zh-CN.md)确认事后重调会多执行回调。继续拟合外层日志无法回答上述问题，优先用实机验证一个具体的出口差异。

**代码边界**　保留 `PortalParticipant`、`PortalProductionEnvironment`、`PortalQueryConsumers` 与共享场景的查询能力。移除没有产品调用的 `PortalMovementStep` 及其专用测试和单次回放辅助接口。静态 `portal_participant_probe` 保留限量、慢样本停止、原结果核对与资源清理。旧 `dynamic` 命令只提示已退役，不排队、不退回静态模式。旧日志可继续解析。

**实验与构建**　工程中 `Offline portal experiments` 分组保留顺序回放、动态提供者、双域清单和交付实验，默认不链接到游戏 DLL。独立脚本仍可直接编译。后续只在出现真实调用方时恢复需要的编译单元，沿用已核对的类型、浮点选项和寿命约束。历史离线用例不要求随每个候选重跑。

## 6. Task 4/5 的代码职责

| 子任务 / 精确文件 | 输入与输出合同 | 行为断言 / 调用前条件 |
| --- | --- | --- |
| **4a full-hull 孔径几何**：新增 `src/Portal/PortalApertureQuery.h/.cpp`、`tests/PortalApertureQueryTests.cpp`、`tests/run_portal_aperture_query_tests.cmd`，登记 vcxproj/filters | 复用 `PortalGroupGeometry::Frame` 的 forward/left/up 约定；输入显式凸孔径、origin 相对 mins/maxs 与平移段，输出 plane 接触区间及截面是否装得下。无默认 32/54/56、无 native 指针、无玩家写入。 | 先 RED 再 GREEN：中心可过而 hull 擦边；站立/蹲伏不对称 hull；斜面/roll；静止半进入；高速两端均不相交但途中穿面；斜向扫掠中间角点越界；凸孔径非矩形、无效数据拒绝。**Fits 仅表示孔径几何，不能当碰撞 clear。** |
| **4b 环境快照与准备**：`PortalGroupGeometry`、新的 `PortalLocalEnvironment.h/.cpp`，独立 tests | 消费显式校准 frame/profile、map/pair 版本、覆盖类型；拥有自建模型并提供只读借用。复用 GroupNative/Preparation 的已证 Build 和释放路径。 | 先完成尺寸/轮廓来源适配；旧记录格式保持可重放。prepare/publish/失效/借用释放失败用例；复用构建前封存，旧准备故障作为发布候选依赖。 |
| **4c 完整静态查询**：`PortalLocalEnvironment`、`PortalGroupPolicy`、按需新增已证 geometry adapter | brush/static prop/displacement 覆盖；远端模型变换到查询坐标系，保留原 full hull，不将旋转后 hull 简化为中心或较小 AABB。 | 提取缺失类型先定位所需 native 边界；阳性覆盖 remote 获选、Ground 支撑、Position 有效 handle/重叠、表面元数据；任一覆盖缺失返回 unavailable。 |
| **4d renderer/floor 适配**：`PortalTransform`、`PortalPlacementFloorSnap`、`PortalRenderFixRenderer`、`L4D2_Portal` | 从一次校准发布共用 frame 与轮廓；碰撞孔径与视觉扩张/动画参数明确区分。 | 现 54、56 等历史值不能直接统一成随意常数；实测/模型来源确认后接线；校准不改变法向/roll，renderer 早退恢复。 |
| **5B 查询消费者** · `Hooks/GameMovement/CCSGameMovement.cpp`、`Hooks/EngineTrace/EngineTrace.cpp`、共享环境服务 | 复用已有命令作用域与已核验接口，在本次调用内消费有效输入。纯查询不提交玩家状态。 | 作用域、玩家或门版本不匹配时保持原行为。逐步覆盖辅助 hull、Position、Ground、列表回退和实体查询。 |
| **5C–5E 参与者、物理与实体** · `PortalParticipant`、现有物理适配和环境查询 | 核对参与条件、自然代理分支、两端阻挡与宿主响应。 | 按实际场景检查非参与者和下一物理步。最终补齐 C04 与 C05 的过滤、接触、反馈、类型、删除和索引复用。 |
| **5D–5E 提交** · `PortalTransition`、`PortalFallWrite`、`PortalEyeContinuity`、ServerPlayerRunCommand 与 ClientPrediction | 从同一参与者身份和查询结果产生唯一一次位置、速度、命令角及连续性提交。 | 同次重放或重复调用不重复写入，退回不提交。检查下一物理步、原 BSP 零写入和正常预测纠正。 |

## 历史实施记录

以下“下一步”和“必须先完成”仅描述当时的方案。现行计划按实际采用的路径确定依赖。

**2026-12-07 进度：** 4a 已完成纯值实现和 8 组 RED→GREEN 行为验证；4b 的 `PortalLocalEnvironment` 资源核心已实现，11 组行为用例通过。后者深拷贝并先封存输入，分离 Prepared/Ready，拒绝未校准/不完整覆盖的发布，按版本和线程查询，在活动调用结束后释放，并保留首次错误与 poisoned 库存。两者均编入 solution，未接入游戏 Hook；4b 生产者和 4c/4d 尚未完成。4a 的 Fits 也不代表完整碰撞 clear。

本次[定向采集分析](source-guided-preparation-analysis.zh-CN.md)确认旧候选准备成功、旧故障未复现；精确输入在独立原生进程完成 1,056 次查询回放，20/21 个可比 DWORD 无差异，模型 24/24 释放。成功样本支持继续资源核心开发，不能关闭旧失败、完整几何、consumer 阳性或 C04 门槛。暂不要求用户重复采集；其他旧队列继续暂停。源尺寸/轮廓生产者未证实前不 Publish；原生依赖仍逐项证明。

4c 后续从[静态几何边界报告](source-guided-static-geometry.zh-CN.md)继续：双域 prop 枚举与 displacement 入口已定向核对，不重做全树/全接口扫描。补 prop 模型和元数据提取、容器释放及 displacement 保守覆盖；不能直接把源码的顶点入盒筛选当作完整三角形相交测试。

### 6.1 当前续作的具体接口

- `PortalGeometryCalibration.h/.cpp` 与独立行为测试：显式轮廓观察（身份、版本、证据类型）→共用 collision/render frame 与 convex aperture。模型 bounds 和扩张的 near-plane proxy 不得认证为实测孔径。贴地使用完整轮廓对实际 floor plane 的最低支撑点，沿承载平面内向上的方向平移；保留法向/roll，拒绝非有限值及超出校准距离。先测滚转后侧边成为最低点、斜面/斜地面、非对称轮廓、地面门不误校准、缺观察拒绝；旧生产路径在测得轮廓前不改为“已校准”。
- `PortalStaticGeometry.h/.cpp` 与独立行为测试：纯值 triangle/AABB 完整相交筛选及来源保留，供 displacement 提取器使用；覆盖三个顶点全在盒外但穿盒、AABB 相交而三角形不相交、面/边接触、退化和无效输入。完整类型、范围与截断状态由提取器显式提供，筛选器本身不认证原始收集完整，也不重写 native trace 语义。
- 模型/prop 原生入口仍先用 REA 定向核对。在调用前登记对象/槽位、参数、缓冲区、宿主分配释放与失败语义；只有具备这些证明后才加入采集候选。游戏测试仍需明确候选和开始/操作/停止步骤。

**续作状态：** 上述两个纯模块已完成；新增 `PortalStaticGeometryCapture`（verified runtime layout → owned values）、`PortalStaticNative`（borrowed collide → copied polyhedra → host destruction）和 `PortalStaticGeometryProbe`（明确启动的一次性静态提取/实际绘制模型 bounds），详见[实现与证据](task4-static-calibration-progress.zh-CN.md)。prop metadata 和实际轮廓仍未证实；这些采集结果不直接填充 AllStatic/calibrated 位，不接入 movement replacement。捕获器每次最多 2,048 个 native polyhedra，各侧最多 65,536 个 displacement 三角形，任何超预算均是显式缺口。

补充：已保全[实际模型的 24 点离线轮廓](task4-model-assets.zh-CN.md)，孔径值类型支持 32 点并有完整 hull/roll 贴地回归；仍缺运行时骨骼/模型/世界坐标映射，不能仅凭资源一致就 Publish。2,048 的累计预算按真实创建次数计入部分失败。采集 schema 2 声明每个 VCollide 的 solid 数量，分析器要求逐项 begin/shape 唯一对应并校验保存的 piece 总数与 created 一致；不能用 prop-begin 数量代替几何完整性。

### 6.2 实采后的静态物件元数据合同

本次 `pe-6B15A96F` 实采完整获得一个 prop 的 12 个凸体；已知几何不能替代未知的 contents/surface。新增 `PortalStaticMetadata.h/.cpp`：在已核实的 studio header 借用范围内复制 contents（`+0x14c`）与 surface lookup（`+0x18c` 低 16 位），缺读/未初始化/读取中变化返回 unavailable。源是新树 `portalsimulation.cpp:2037–2038` 和 `enginetrace.cpp:1201–1287`；后者零售 `engine+0x179ff0` 证实实际读写，不照抄源码布局。

纯值解析必须在 native 查询前支持 mask 排除；未初始化属性不能用 SOLID/default surface 填补。结果修饰保留完整 hull trace 的 fraction、法向、重叠状态，用当前域、当前 map 的 world 绑定和 prop index+1 填命中身份；不得使用保存的 prop 地址作 CBaseEntity。依据 engine server/client `SetTraceEntity` `0x177910/0x177880`，两域 world 的来源不同。HITBOX 查询不在此适配器合同中，明确拒绝。测试先覆盖未知/零 contents、掩码、表面读取失败、读取中变化、静止重叠、Ground 法向、错域/旧 map/空 world，再实现。该适配层本轮不接入游戏查询替换；真正的 world 绑定生产者、surface 名称指针物化、完整查询和消费者阳性仍需接线。

### 6.3 已有凸体变换与下一次观测

本次真实 prop 回放在旧 `Make` 的非零 contents 前置条件处停止，尚未进入 native 构建。按新树 `portalsimulation.cpp:2718`、旧树 `PortalSimulation.cpp:2663` 的变换阶段增加 `PortalStaticGeometry::TransformConvex`：复制并变换已有顶点/面法向，保留线/引用/面索引和来源，独立于未知属性；拒绝非刚体/无效输入，失败保留旧输出。3 组新增行为 RED→GREEN，实采 12 凸体完成 739 次 hull/占位比较；不改变 BSP `Make` 的合同，也不默认填 SOLID。

新增 `PortalModelPoseCapture` 只在主视图 DrawModelExecute 借用期间读取 studio 的单骨骼 count、modelToWorld 和 bone0ToWorld，保存原 float DWORD。零售 slot18/19 `0xda040/0xe0600` 已核对，骨骼数 `+0x9c`、矩阵 stride 48；原 SDK 的 DrawModelSetup 多一个参数，已依两方法 `RET 0xc` 中的 setup 证据单独修正，现无该 setup 方法调用者。

下一候选通过现有命令记录 `prop-studio` 与 `model-pose`，schema 2 用 features 声明扩展；属性仍与几何记录独立。缺记录、重复、非法字段或不完整 footer 均拒绝扩展完整性；旧采集没有扩展证据，不能补认。5 组 pose 行为和 5 组新增分析器用例 RED→GREEN。候选仍为只读采集，所有 query/calibration 认证位保持 false。只有取得实值后才决定模型坐标映射和生产者后续接线。

### 6.4 2026-12-08：实值已取得，继续使用映射生产核心

§6.3 的候选现已完成，见[实采与实现分析](task4-metadata-pose-analysis.zh-CN.md)。prop15 的 contents=1/surfaceProps=17 仅关联同 capture 的 side/index，不修改旧几何记录。两个实测绘制矩阵结合保存模型的单位 poseToBone，已完成 24 点的离线 model/bone/world 对应；这不是所有挂载/动画/姿态的运行时认证。

`PortalModelAperture::Map(Measurement, Sample, Context)` 消费 pose-space 单骨骼轮廓、模型名与 MDL/VVD SHA、测量 revision、采样/当前 map-pair-side-frame 和两个已复制矩阵。输出 `PortalGeometryCalibration::Observation`；未知输入、旧身份、非刚体/反射、非共面及无效轮廓均不能 Mapped。使用实际 `boneToWorld * poseToBone`，不把骨骼旋转硬编码为 90°，不降成矩形。12 组 RED→GREEN 包括非单位绑定和真实浮点样本，输出已进入完整 hull/滚转贴地的离线组合测试。游戏生产者仍须证明加载身份并填入当前版本，当前没有游戏调用者。

新增属性关联器 5 项 RED→GREEN；新采样的 860 次独立原生模型回放包含 258 次命中/重叠属性保留、19 次朝上命中。world 是离线合成 token，未执行 Ground/Position 或原游戏 trace，因此完整 4c 查询/consumer 门槛仍开放。接下来先接按来源的几何/属性与统一校准快照，不再要求重做两项已经取得的观察。

### 6.5 静态查询与轮廓组合接线（同日续作）

按[精确合同](task4-static-query-contract.zh-CN.md)实现查询协调层、同一 owner 的逐对象模型、Ground/Position 值消费者及 24 点轮廓几何。完整实现/限制/核验见[进度记录](task4-static-query-progress.zh-CN.md)。`Make` 的预算检查顺序已修正以排除有效凸体外的遥远交点，内部顶点预算与原合同未放宽；旧精确输入回放仍通过。

1,961 次新链原生模型查询已带来消费者**值实现**阳性；游戏原消费者和真实 world/surface 指针没有接线。当前 native owner 仅支持 convex 模型，模拟 displacement 返回与空库存不补齐非空三角形 backend。下次从真实 source-face 属性/完整静态生产、挂载身份和共用校准发布继续，不重复已完成的 pose/metadata 采集。

### 6.6 brush 表面生产与一致性边界（同日续作）

已实现[读取/绑定合同](task4-brush-surface-contract.zh-CN.md)，实际边界与 native 差异见[最新进度](task4-static-production-progress.zh-CN.md)。复用已证表面表、box 顺序与 bevel；不要再次从旧矩形 group-wide 材质方案开始。完整 live scene 组装尚未接入。

214 个原生表面阳性与 2 个拒绝的 miss 分开记录。中心线段/凸体一致性下界只拒绝矛盾的原生 clear，不替代 full hull、不合成命中、不关闭原生语义对应缺口。非空 displacement 与实际校准发布仍是 Task 4 前置依赖。

### 6.7 生产候选（2026-12-09）

上述切片已继续至[生产入口](task4-production-progress.zh-CN.md)：两个 miss 已独立归因并通过远端静态预变换适配；非空 terrain 的原生 soup/metadata/owner、两侧 production snapshot、mounted asset 与共享校准入口已实现，游戏调用保持有界只读查询，校准放置另行 opt-in。详见[已安装候选的操作](task4-production-candidate.zh-CN.md)。后续直接分析新生产日志，不重扫已有源码/ABI，不重做旧采集。真实地形占位语义、挂载/渲染对应及实际 movement 消费仍待验收；Task 4/C04 不由这次离线通过关闭。

### 6.8 首次生产实采与诊断合同（同日）

[DC3 实采](task4-production-capture-analysis.zh-CN.md)确认挂载四资源和两色绘制身份，用户贴地观感正常；[C5 定向采集](task4-production-surface-analysis.zh-CN.md)定位到 brush 84 元数据拒绝。已修正宿主 `-1` 属性误拒绝并原位保留 `0xffff`，不放宽独立 prop/terrain 合同。schema 2 增加失败面的原始字段；新 [pe-6B195EAB](task4-production-surface-candidate.zh-CN.md) 只需同门位一轮。旧失败记录不含原属性，因此因果匹配、完整生产/地形/consumer 合同仍未关闭。

### 6.8 生产实采与原始 trace 对照

EAB完整生产796/796、提取198/198，186brush与20地形三角形；实际36/48和12拒绝原样保留。静止Brush/源平面宿主适配后隔离回放48/48、44可比原始trace一致。有限地形六项请求保持原coverage和同一owner；深层语义与实际placement/draw待pe-6B196CDC实测。不得把非空提取、CompleteStatic或释放平衡当成C04/Task4通过。[分析](task4-production-runtime-analysis.zh-CN.md)、[候选](task4-terrain-calibration-candidate.zh-CN.md)。

## 2026-12-09：本轮续作入口

[地形/校准实采分析](task4-terrain-calibration-analysis.zh-CN.md)取代此前“待采两轮放门”的下一步。实际基础96/96、双门query/draw关联通过；地形解码/plane/静止hull适配与实采值消费者回放已完成。共享24点现在供近裁剪proxy使用，保留源码视觉扩张，开门动画留待Task7。下一次只执行[pe-6B197950近裁剪候选](task4-shared-render-candidate.zh-CN.md)的一次生产确认和两色近处显示；不重复源码/ABI映射或完成的双轮采集。完整Task4、C04和历史故障仍开放。

## 2026-12-11：共享轮廓执行通过，视觉结果待归因

实际48/48基础、6/6地形语义对照、811/811资源；蓝16/橙13次outline24补洞执行，见[本次分析](task4-shared-render-analysis.zh-CN.md)。用户确认门内只剩条状门景，不能当作显示通过。现有日志无同机位旧轮廓和图像，保留产品代码，下一步用[24→12→24有限对照](task4-shared-render-ab.zh-CN.md)区分新边界与原合成链。该决定保持R08，不用放宽孔径/zNear掩盖问题；Task4及后续实际movement/C04仍未完成。

## 2026-12-11：蓝门对照完成，进入Task5离线基础

[新分析与Task4验收表](task4-shared-render-ab-analysis.zh-CN.md)确认三段同机位在门后5.864单位、near proxy均未启用，用户接受该越界观察，截图另有菜单过渡限制。当前不要求补测、不回退24点；之前A/B待采指令转为历史。静态48/48（44可比+4开洞）、地形6/6语义/2精确、817/817模型。Task4静态/校准子项可交付，实际游戏消费者项与C04/历史准备故障继续开放。

按[Task5命令作用域与查询接入基础计划](../../superpowers/plans/2026-12-11-portal-task5-query-entry.zh-CN.md)先实现纯值玩家handle/serial、domain、map/pair、command/execution身份、失效与同步静态/消费者接线；原探针不转产品控制器。本单元不写玩家、不返回native trace、不改Hook。之后才按本文件既定5a/5b/5c闭合真实消费者、动态阻挡、物理和唯一提交；正常前侧/正式穿越显示仍须验收。

## 2026-12-11：Task5 身份/同步借用已实现，实际消费者候选待采

[进度与边界](task5-query-entry-progress.zh-CN.md)、[pe-6B1AF443 操作](task5-participant-candidate.zh-CN.md)取代上节“下一步仅离线”的队列。Gate/CommandScope/Ticket 已覆盖完整 handle、domain、map/pair、独立 invocation 和嵌套/replay/撤销；同步查询保留同一 owner，回调/逐模型检查失效，值结果无资格时拒绝。

首个真实接线仍是有限诊断：借用成功生产收集的不可变值输入，封存 post-bake 输入后准备模型，沿原双域命令和消费者观测点记录；canonical world-and-props 对照与实际 filter/list/trace 分开。Ground 初值来自原调用，Position 两次 mask 来自实际调用；新结果不写回 native trace。start/stop/status 同批顺序不会遗漏停止，map/portal/production 变化撤销输入，不确定所有权传播 restart。不能据此关闭动态阻挡、C04、正式参加/退出选择、跨面提交、Task4实际 native 消费者验收或整个Task5。

## 2026-12-11：实采完成与诊断减峰

[当前分析](task5-participant-capture-analysis.zh-CN.md)：148条有效值/原缓冲区保持、811/811模型，双域三类入口均有样本。保留14条Position全不重叠的限制和3条生成Tube差异，不关闭native消费者/动态/C04门槛。探针现每帧一条、完成后250ms间隔，单条达到50ms后完成并停止后续采样；不是原生调用硬超时。仍先封存输入、同步检查原身份与owner，不异步使用过期票据，不变更渲染预算。本轮没有新采集要求，下一步先离线处理保存的Tube案例。

## Task5 实采归因与独立输入发布（2026-12-11）

[后续证据](task5-tube-input-progress.zh-CN.md)：124/124静态回放，三条Tube近接触由15条隔离对照解释；没有修改几何/碰撞容差。`PortalProductionInput`将收集Ticket和消费者Lease分离，跨revision/Store/对象重建的旧值不可复活；Context只同步借用地图名，Store自行保存。实时地图/门姿态/线程需再次核对，纯shared_ptr存活不授予资格。游戏PortalInfo的float姿态与double校准回算按同一float值核对；门/地图版本与实际实时姿态变化仍严格失效。Poison保持，不增加native owner。输入仍由有限收集器提供，自动持续收集/入口绑定/动态与C04不可据此勾选完成。无新native ABI；pe-6B1BF347只离线封存，安装减负版不变，本轮不要求游戏测试。

## Task5持续来源与入口寿命（2026-12-11）

[本轮合同](task5-continuous-source-progress.zh-CN.md)：独立Source以真实门/地图换代驱动两侧纯值事务，连续模式不执行有限oracle批次。源版本与模型发布版本分离；Environment自己从Lease按entry调用Build，同一输入/入口复用，一个owner按唯一模型序号退休重建。同步静态/Ground/Position同时核对源Lease、真实入口、模型版本和原Gate/Ticket，query期间Select返回Busy，native失败保持restart。schema2将两种版本在Build前封存。10/14/9离线组及Debug x86通过不等于持续重建运行态通过，更不是动态/C04/trace物化授权；暂无新游戏请求。

## Task5两端动态协调（2026-12-11）

[接口与证据](task5-dynamic-query-progress.zh-CN.md)：`PortalDynamicQuery`同步取得已有静态结果，按完整swept hull在两端重新枚举动态候选，保留实际mask/filter与原80字节ray，分别校验map/domain/full handle和当前资格。获选结果再次检查实体寿命；错误/截断/未知类型不视为空间畅通。startsolid/allsolid/left按源规则合并，最终hull left清零，材质名复制为值，返回独立CompleteValue。19组离线行为、9组既有接线和Debug x86通过；没有游戏native提供者或movement调用点。

新增REA冻结engine slot4 ClipRayToCollideable、slot10 Box/slot11 Ray枚举与两域mask/slot12区别。重载槽不能按源码声明行序推断；不修改SDK声明次序。参考transformed collideable的custom/hitbox TODO不得直接继承为支持；BBox旋转后应保留完整盒体，新CenterBox仅提供八角等价重心变换，native按类型适配与原生缩短ray/响应语义仍需继续。本轮不重复旧游戏采集，不关闭C04/C05或整体Task5。

## Task5双域原生借用边界（2026-12-11）

[本单元](task5-dynamic-native-progress.zh-CN.md)交付engine枚举/clip包装14组、Client/Server完整实体表解析21组及Debug x86。只读解析返回Found/Missing/Unavailable；保持完整20位serial比较与独立域，验证返回实体自身handle，重读列表/表项识别变化。地址仅为当前调用借用；下一Backend必须在原filter和clip回调后重新解析，最终命中也再次核验。IServerTools网络serial桥不代替该合同。

原生包装固定线程、同步visitor和原ray副本，复制surface；异常/guard损坏造成sticky fault，不可重绑重置。Backend须将其传播到同一Source/Owner的restart，而不是另建owner。受控ABI测试不产生真实实体库存完整性、C05/响应/C04或movement资格。pe-6B1C0FD1只离线封存，安装减负版未变，无新游戏请求。下一单元按子计划Task8接实际filter、静态prop资格和按类型裁切，Source连续重建/完整消费者/参与提交仍保留运行门槛。

Task8[当前filter边界](task5-dynamic-provider-progress.zh-CN.md)新增同步FilterType/ShouldHit，包装24组通过；原filter和mask、回调后表项复核及共享native fault已实现。表项稳定不是filter仍存活的证明，调用方必须在原EngineTrace内部保持Source/Ticket资格；不能保存Position内部filter到外层返回之后。实际Backend未完成，pe-6B1C15F2仍离线，不以这项包装勾选整体门槛。

2026-12-12：[同步提供者](task5-dynamic-provider-progress.zh-CN.md)已连接实际EngineRay/ListRay借用、同一Owner、完整身份/prop重取与Source故障传播。局部原生clip保留引擎分派；远端类型和client出口完整性继续拒绝。宿主EntitiesOnly按已证引擎规则排除全部静态碰撞，Hole仅负责路由；旧Portal prop循环差异和原RED保留。受控提供者34组通过不授予C04或真实回填资格。

## Task5远端普通BBox（2026-12-12）

[新证据](task5-remote-box-progress.zh-CN.md)实现完整世界轴hull对远端旋转BBox。保持原ray/mask/model/handle、完整身份重读、SAME Source/Owner和故障边界。代理自己的custom callback仅提供归一化SAT几何，原实体custom/hitbox/root/其他solid未因此获得支持。原生OBB的33个失败输入、单变量容差控制及最终379变换/163对照保留；不声明全局原生修复。实际studio元数据、client库存、其他类型、缩短ray及C04/提交继续开放；未部署。

2026-12-12续作：[同一报告](task5-remote-box-progress.zh-CN.md)新增普通OBB3，按门变换乘原碰撞姿态，依旧保持原完整ray/hull和shape/identity/Owner合同。810变换/810原生零容差对照验证姿态组合，不恢复有缺陷的原生容差算法；BBox继续忽略视觉角度。VPhysics新增分派证据不等于实现，尤其需区分mask排除、物理资源缺失与实际查询miss；原逐凸体contents和Physics2整模型contents、模型缓存与无模型PhysicsObject路径分开处理。读取模型前后的相等性不能单独证明缓存借用寿命；客户端数据完整性仍未关闭。

[无模型VPhysics续作](task5-remote-physics-progress.zh-CN.md)已实现同调用期原PhysicsObject/Collide借用及原生消费确认，保留完整ray、合成姿态、原形状/过滤身份、表与值重读和SAME Source/Owner故障合同。产品不创建物理模型或写原生全局。纯无模型路径不涉及MDLCache，也不替代下一步studio/brush/Physics2缓存/元数据适配；运行态真实getter/寿命、client数据、C04和消费者回填继续分别开放。

## Task5 studio模型同步借用（2026-12-12）

普通studio solid6已接入[缓存引用+帧锁范围](task5-remote-studio-progress.zh-CN.md)。原ray/hull/mask、model/handle和native材质保持；形状在加载之后和释放之后复核，全部成功才发布值。模块/对象/方法绑定冻结，signed16引用饱和拒绝。partial native exception保留已知/不确定持有，日志明确标记并沿同一Source/Owner要求restart，不伪造平衡。Explicit Flush和异步寿命仍不受此保护。

这不是实际游戏库存或movement完成；model-backed BBox/OBB借用、BSP/custom/hitbox/root、client远端完整性、缩短ray、消费者和C04仍开放。原生396+396使用测试模型及受控cache/header；Physics2六例仅说明引擎分派，不证明其后端算法。离线pe-6B1C467E，installed未变，无新游戏要求。

2026-12-12补充：[带模型BBox/OBB](task5-model-box-progress.zh-CN.md)已与studio物理共享缓存范围；模型句柄及加载/清理后形状复核，原生metadata不补造。17模型盒体/53提供者、486+486模型对照和396+396物理回归通过。剩余BSP/特殊类型、client/消费者/C04/提交门槛不变。

2026-12-12 BSP合同补充：[调查与下一实现单元](task5-remote-brush-progress.zh-CN.md)。保持原完整世界轴hull；源/目标一致的旋转CM_TransformedBoxTrace不等于该合同的正确全体积查询。普通brush solid6先取得有界当前地图资源及原物理执行的正向凭据，缺失资源必须拒绝，不能用默认盒体或宿主BSP回退伪造完成。地图销毁会释放这些资源，studio引用/帧锁不能保护它们。点射线、SOLID_BSP层级/root/custom/hitbox独立开放；本轮只是研究，未发布新结果。

2026-12-12普通brush hull已按上述合同[离线实现](task5-remote-brush-implementation.zh-CN.md)：只接纳model-type1/solid6非点hull，双索引空间和物理选择前后有界核对，保持原完整ray/mask与原contents/归属。只有原物理路径返回已执行且消费参数一致才能发布，包括合法miss；缺资源不转入BSP。原生异常必须退出整个Clip，不能在内层吞掉后继续处理部分结果。地图资源复读不是卸载锁，实际地图寿命/混合contents/Physics2几何仍需运行或独立证据；点射线、SOLID_BSP/root及其他类型未完成。

2026-12-12 [BSP零体积点](task5-bsp-point-progress.zh-CN.md)按同一Source/Owner接入：固有solid1/6和root标记点保留原完整ray/mask，通过代理origin补偿保证几何中心与原端点约定一致。原生模型空间plane元数据与世界法线分开保真。小于Source阈值但extent非零的输入仍属于完整体积问题，不能由point flag绕过BSP hull缺口。真实root BBox/hull、custom/hitbox、地图寿命与实际消费者继续开放；1,344组受控原生对照不能替代C04或实际实体覆盖。

Task8[完整BSP模型值前置](task5-bsp-model-snapshot-progress.zh-CN.md)新增PortalBrushModelSnapshot：限定inline模型、完整头节点遍历、所有contents与原始面/树/叶归属，真实面拓扑不使用旧轴bevel；输出无地图指针，失败无部分库存。准备工作必须在同Owner/map代际内缓存并测成本，不能逐trace重建。33组/Debug通过，不授权native查询、运动替换或跳过叶solid/epsilon/root/其他类型/C04门槛。


## Task5 完整凸体区间合同（2026-12-12）

[PortalConvexSweep](task5-convex-sweep-progress.zh-CN.md)准备不可变真实面拓扑，查询完整原盒体，保留极小体积；面/盒轴/边叉轴均归一化。区间结果只证明几何，不授予最终trace、材质或native归属资格。box outward leave 与 general brush inward leave 分开保存；生成轴不可冒充原面。744独立几何/204原生对照和13个合并控制通过，不缩减完整BSP和C04门槛。

下一层必须保留原树/leaf/brush顺序和去重、mask全位、swept-only opaque/nodraw语义、unswept叶solid和原端点约定；不能排序求并集或只看凸体列表。准备缓存属于同Source/Owner/map，不得逐trace Capture；generated-axis材质策略、root/tiny适配、实时成本与失效仍待实现/验证。


## Task5 BSP树与合并值合同（2026-12-12）

[PortalBrushModelQuery](task5-bsp-query-progress.zh-CN.md)执行完整树/brush语义：swept近侧优先、unswept FIFO叶访问、原brush顺序与去重、mask全位/opaque例外、solid叶fallback与原端点。准备只复制值并验证完整性；失败无部分发布。零体积点只裁真实面，所有非零体积仍走完整轴；48个旋转点RED已修复。实体/surface指针保持0，后续在同Source/Owner和真实filter/身份范围归属。

生成轴明确继承第一个保存面的已知材质并标记generatedSurface。这是源码风格的适配规则，须在集成中核对实际材质响应，不宣称恢复未知编译器重排或原生面身份。31组/367原生对照通过不证明缓存卸载安全、实际消费者/C04或root路径；准备缓存和失效仍是下一依赖。

2026-12-12缓存/归属续作：[同Owner准备缓存与原生外层接线](task5-bsp-owner-progress.zh-CN.md)已完成非root solid1 hull/tiny的离线接线；原生实体由外层调用归属，生成面标记随最终命中保留。地图载荷不变是寿命前提，未认证并发卸载或实际游戏寿命。root/其他类型/实际消费者/C04及完整Task5仍开放。

## 2026-12-12：root 坐标框架续作

[root BBox/OBB 与 BSP hull](task5-root-frame-progress.zh-CN.md)复用已证 outer Clip slot17（ECX、无栈参数、EAX 可空矩阵）及 BSP150690。仅 BBox 非 isRay 借用/比较 root 矩阵；父级平移抵消，完整查询 hull 保留，`rootBBoxValue` 明示与 raw native co-rotated hull 的适配差异。原生 tiny 点分流、40 条 root hull 差异单列保存，不能算相等。root BSP hull/tiny 使用同一缓存/Owner；root solid6 物理 hull 仍未开放。源码、540 组几何/72 组直接 BSP/972 组同算法传递的具体范围见进度文档；当前没有游戏寿命或 C04/完整 Task5 认证。


## 2026-12-12 Task5 root 物理合同与 tiny 缺口

[root 物理报告](task5-root-physical-progress.zh-CN.md)是当前续作入口。普通 solid6 root/no-root 使用原 collision pose；后端不消费 root matrix，私有代理去掉root位且原对象不写。Source/Owner、完整handle/shape验证、模型cache持有与异常传播不变。

非零 isRay 体积不能当作点；仅在内部强制hull仍未通过独立旋转模型几何验证。因此物理/studio tiny明确Unavailable，精确点/普通hull和既有brush BSP tiny保留。无实验physicalHull字段或内部ray改写留在产品中。静态提取器已有native边界可复用，但动态形状内容/材质、变化与缓存寿命须独立成立，不能通过放宽分类完成度或数值容差关闭此项。


## 2026-12-12 Task5 顶点值几何及静态 tiny 前置缺口

[当前入口](task5-physical-value-progress.zh-CN.md)新增复制 float32 顶点的凸包准备和纯值 sweep 对照。精确符号只用于凸包拓扑，不将整个浮点求交宣称为精确算术；新面没有 native face/material 身份，.03125 BSP padding 不是物理后端合同。没有产品值几何调用点或第二 Owner。

静态孔径/生成模型也会经物理点分流丢弃 tiny extents，整条 Provider 现明确 incomplete-static，原输出/Source/Owner 保持；直接 BSP tiny 查询仍可用，但完整服务必须先补齐静态前置查询。该拒绝是未完成状态，不是范围缩减。下一步完成逐凸体属性、物理边距/最终 trace 与同 Owner 的准备缓存/失效；原始模型/矩阵/准备记录先持久化，再设计运行时采集。


## 2026-12-12 物理值 trace 与边界合同

[本轮报告](task5-physical-trace-progress.zh-CN.md)明确 raw 物理重叠、带 offset 的 plane distance 和普通接触回退；逐凸体 contents/material、原生编译面与Physics2仍未认证。几何层修正精确轴归一化及共面内部边，并保留真正棱边；共享 float 值转换在 DAZ/FTZ 下保留输入/输出，不改SDK ABI、native ray或线程控制模式。无新REA或产品原生边界。

17组值测试、2,816个精确slab/720个旋转斜向分类及367个BSP原生回归通过；136/11个原生分类差异独立保留。短/长ray同起点出现原生不同结果，后续消费者必须复用该证据而非假设可线性换算。值组件尚无Owner接入，tiny静态拒绝仍在；下一步同Owner准备缓存/属性/失效和原始输入持久化，不将纯值测试当作实际游戏寿命或C04证据。


## 2026-12-12 Task5 同 Owner 物理值缓存

[本轮报告](task5-physical-owner-progress.zh-CN.md)接入自有保存凸体的 tiny 值查询；没有新增原生 ABI 或 REA。原生点/正常 hull 路由保持，Source/Owner、候选持久化、退休和故障隔离共用。地形三角形及借用的动态模型仍未完成，不能宣称完整 tiny 查询可用。生成材质继承第一保存面且明确标记；材质解析只确定属性，不覆盖实际顶点凸包的接触平面。

保存顶点与 native compiler 输出有可观测差异，几何权威必须明确为保存 Snapshot，不能宣称逐位对应。14组 Owner/O2、15组分析、357个独立4D判定和946对普通原生路由检查通过；5个原生 tiny miss 单列。pe-6B1D04D1 未安装，C04/实际生命周期/Physics2/消费者仍开放。


## 2026-12-12 Task5 非空地形 tiny 值服务

[本轮报告](task5-physical-terrain-progress.zh-CN.md)将保存的三角形接入同一 Source/Owner，复用已有准备持久化/退休/poison；无新原生 ABI、REA或第二套模型。三角形是双面零厚度闭集，原 ray 的体积/flags/mask 保持；宿主 displacement 背面条件与物理 polysoup 分开，Portal TraceRay 和 TraceEntity 的 startsolid 规则也分别记录。静止地形保留既有空冲击面/left0适配。输入三角形索引、公共空间支撑平面和生成轴标记均不冒充原生 metadata。

7组/1,608个独立几何对照、5组值结果、3组Owner、17组分析与Debug x86通过。5,040条重放的独立命中/重叠判定通过，454条原生差异及接触字段差异保留；624对普通原生路由一致不是独立几何证明。静态自有模型 tiny 缺口已补齐，完整动态查询、真实Physics2/寿命/消费者/C04仍未完成。下一步动态物理复制/属性/缓存/失效及原始输入持久化；pe-6B1D0EAA未部署，暂无游戏要求。


## 2026-12-12 Task5 动态物理 contents 前置服务

[本轮报告](task5-physical-contents-progress.zh-CN.md)新增保存凸体与完整32位contents共同准备、mask先于几何/初始重叠及完整raw字回填。无新SDK ABI、原生调用点或REA；原静态统一contents路径保持。源码和冻结engine证明Legacy studio过滤取逐bone内容，外层命中再填header属性；现有几何提取器并未给出gameData对应。Set/Swap/Destroy、Flush及共享VCollide说明完整handle/指针相等不足以证明跨帧寿命。

11组普通/优化值测试、1,248种过滤组合（936进入独立4D，312无候选）通过。1,728原生控制的分类/contents/表面索引和flags一致，但均为实际gameData0、每模型常量回调；132条fraction差异单列，不能声称真实混合contents/Physics2/完整字段通过。pe-6B1D15DB、Debug0/0，未部署。下一步真实动态输入对应、同Owner缓存/失效/输入持久化及外层归属；原tiny保护和完整Task5/C04门槛保留，无游戏要求。


## 2026-12-12 Task5 原生凸体输入与混合过滤

[本轮报告](task5-physical-native-input-progress.zh-CN.md)增加冻结Legacy凸体的几何与原始gameData成对复制。新增已证slot5/RVA813d0只在低格式位为0时写+4；新读取在前后核对5/30/55，拒绝不支持格式和观察到的身份/字段变化。复用现有几何scratch/释放/poison；旧Copy不依赖新增字段。原始gameData不是contents/材质/bone合法性证明，复制结果没有原生指针。

原生凸体几何与原始gameData可成对复制；新增边界/格式校验、复制前后身份检查与失败事务。432种同模型混合contents原生对照的命中/重叠/完整字通过独立slab核对，优化输出相同；120条fraction及89条端点/距离差异保留，不称全部字段等价。旧提取189对、contents11/Owner14/Provider67与Debug0/0通过。离线pe-6B1D1CFD未部署，游戏仍为pe-6B1B8CFE。复制不是跨帧寿命证明；下一步真实studio内容边界、资源失效及同Owner缓存/输入持久化，动态tiny保护、完整Task5/C04/消费者/唯一提交仍开放，当前无需进游戏。

受控同模型混合过滤不等于实际游戏studio骨骼内容/资源寿命；真实Physics2、Flush/替换/原地更新与ABA必须分别验证。动态路径尚无该复制调用点，不在trace中全量提取，不把快照前后检查当作锁或永久资源代次。


## 2026-12-12 Task5 studio 内容与同缓存借用

[本轮报告](task5-studio-contents-progress.zh-CN.md)补datacache加载分支以+4c作分配/缓存/复制长度的证据；其余bone/属性offset复用已证映射。新Snapshot先校验长度、再读取字段与完整bone表，gameData只接受0或有效正索引；只复制值，不带指针/资源代次。WithContents使用同一AddRef/锁范围，在旧属性读取前校验，并在回调与再次GetStudioHdr后重查。保护页失败证据和修正保留；普通With语义保持。

新增有模型长度约束的studio内容快照与Legacy gameData解析，并接入同一缓存借用的前后复查。补冻结datacache长度证据；两层读取顺序RED均保留，最终保护页越界尝试为0。19组值/16组借用及优化、Cache20/Studio23/ModelBox21/Provider67和Debug0/0通过。原生studio回调驱动576条raw物理查询，339命中/138重叠的分类与完整contents通过独立slab；107条数值差异保留。header/cache仍是夹具，外层Clip未调用；192条raw命中会被外层header排除，72条HITBOX位输入不认证hitbox。离线pe-6B1D2356未部署。下一步真实资源输入、代次/撤销及同Owner缓存/持久化；动态tiny保护、完整Task5/C04/消费者/唯一提交仍开放，无游戏要求。

EndLock期间变化的控制证明：内容快照不等于清理后仍有效的资源。真实生产仍须同Source/Owner与实际资源撤销、准备缓存及输入持久化；不能把受控header/cache、原生回调或数值相等当作游戏寿命/C04认证。

## 2026-12-12：动态资源撤销合同

[本轮报告](task5-studio-lifecycle-progress.zh-CN.md)确认通知覆盖不足，不能把OnDataLoaded/OnDataUnloaded计数作为完整资源代次。活动SetCacheNotify为void，零售slot5仅替换单接收者；Flush重载为slot22(handle)/23(all)，cache-client通知使用this+0c。保留既有已证适配器，本轮没有修改SDK或产品源码。

Destroy先清loaded位再通知；Physics2-only Flush、header回收/解绑、Reload和共享绑定各有通知缺口。后续须在实际变化入口撤销，在同一Source/Owner帧间准备和持久化后、清理之后重新检查；不能覆盖原引擎接收者的bounds/flags职责。20场景/O2与39条冻结证据只证明这些受控路径，尚无实际游戏寿命、异步覆盖或完整动态缓存证据。

### 2026-12-12 同一 Owner 的资源撤销

[studio 资源撤销与清理后检查](task5-studio-revocation-progress.zh-CN.md)将查询版本和资源凭证绑定。观察者发出撤销，Owner 线程处理故障与退役。复制结果在 EndLock 和 Release 后再核验，实际使用时还须检查。覆盖缺失、变化未完成或凭证失效均拒绝发布。原生资源的同步保护须独立证明。

### 2026-12-12 动态首体、内容和归属

[动态模型几何与极小盒体查询](task5-studio-geometry-progress.zh-CN.md)将首体几何与原始 gameData 一起复制，清理后持久化。查询保留非零体积，分开记录凸体内容与外层模型头内容。冷读取先撤销旧凭证，已准备的值也须经最终枚举后复核。受控测试未为真实调用方报告覆盖。

### 2026-12-12 受保护读区间与最终模型复核

[动态模型的读取保护、后端选择与失效处理](task5-studio-writers-progress.zh-CN.md)将共享资源代次与单次同步读取分开。报告保护的调用方须先实际获得宿主保护，生产环境尚未报告。已使用的微小体积模型在枚举返回后逐个复核，包括未命中和被模型头过滤的对象。代次、准备记录与命中姿态可回放，受控后端结果只证明分派行为。

### 2026-12-12 写入订阅和普通玩家盒体

[动态模型读写保护与旧实机查询回放](task5-studio-access-progress.zh-CN.md)记录可推迟写入的资格、旧订阅失效和清理阶段对象替换。报告撤销无法保证宿主互斥。旧实机记录的 4 条出口请求均为列表查询，合并静态候选在 Tube 322 上的比例为零。现场日志未单独记录世界结果。保持完整请求，分别核实宿主普通、列表和回退路径再决定改动。

### 2026-12-12 世界结果与实体射线

[普通盒体、列表回退与实体射线](task5-entity-ray-progress.zh-CN.md)核实普通 startsolid、列表内零比例和列表越界回退的不同分支。门专用工具对实体使用原射线和严格更小的比例，当前重叠合并按宿主语义处理。保持完整请求，待真实移动消费者证据决定如何处理同分和起始重叠。

### 2026-12-12 客户端出口与可见性

[客户端出口实体与可见性](task5-client-inventory-progress.zh-CN.md)核实普通收包与本地快速路径都需考虑实际发送资格和延迟休眠。按交付与创建记录配对后，在受保护的相同出口范围核对双域阻挡成员，返回前复查。只在客户端过滤和碰撞。当前仅有离线输入，空枚举、网络序号低位、一次通知和门景均无法证明完整性。

### 2026-12-12 交付、休眠与双域保护

[本地交付路径和客户端更新](task5-client-delivery-progress.zh-CN.md)要求先撤销再进入预处理，捕获本次接收方的完整发送位，在客户端网络结束阶段返回且收包成功后核对全量活动集。全量重建可能提前清除旧实体，增量保留项可能没有更新字段。单棵树内的读锁会在遍历结束时释放。

### 2026-12-13 客户端全量清单

[接收帧与客户端网络清单](task5-client-population-progress.zh-CN.md)在成功接收且网络结束阶段返回后，独立核对帧位、客户端网络缓存与完整实体表。删除时最高序号可能偏大，空槽可能有旧休眠位。读完所有 2,048 个网络槽再发布。真实保护期、创建与删除记录、唯一配对均不可用地址或 tick 相等替代。

### 2026-12-13 发送快照与接收基准

[本地服务端快照与收发配对](task5-local-snapshot-progress.zh-CN.md)要求独立观察本地连接的实际提交与接收，交付编号由同一条记录发放并绑定连接代次。保留可用的较早基准。拒绝旧连接回调、重复 tick 和迟到的补记。保护期必须覆盖底层读操作，离线结果不能证明真实保护期存在。

### 2026-12-13 客户端网络对象寿命

[客户端实体登记、延迟删除与休眠](task5-client-lifetime-progress.zh-CN.md)要求受保护的真实列表事件和独立整帧核对。休眠保留创建记录。删除请求可能延后执行，发现待删除标记立即拒绝发布。真实提供方还须在标记、重入、断链或卸载时及时撤销已有凭证，并证明所有网络对象都经过已核实的回调。

### 2026-12-13 本地连接与首帧

[本地接收方、重连与首帧](task5-local-route-progress.zh-CN.md)要求在主客户端进入 SPAWN 前分配独立代次，返回成功后才绑定。重连、清理和卸载前及时撤销。首次全量可从 SPAWN 开始，交付须等普通流程返回后核对 FULL 与实际接收帧号。增量可使用已保留的较早基准。旧连接只能操作自己持有的记录。

### 2026-12-13 提交与独立接收

[本地实体提交与独立接收](task5-local-submission-progress.zh-CN.md)要求全量有实际复制、入队和传送结果，增量额外要求剩余空间严格大于写入长度。提交后保留待接收项，预处理前核对独立读取位置及内容，最后核对普通处理结果和清单。失败且已确定的 tick 在原连接内不得复用，观察中断后需要更新的全量。

### 2026-12-13 客户端移除与清单撤销

[待删除实体与已发布清单撤销](task5-client-removal-progress.zh-CN.md)区分允许排队、对象入队和清理中。最后一种状态即使对象标志清零也拒绝交付，移除登记仍遵循原有阶段和旧句柄。发布版本只允许一次撤销或交接。已撤销记录无法作为下一增量的创建依据，迟到的旧帧撤销不能影响后继帧。宿主仍须在即时删除及不可观察写入前提供保护。

### 2026-12-13 查询返回与客户端身份

[动态查询成本与身份一致性](task5-query-cost-progress.zh-CN.md)要求客户端玩家、世界和候选实体在读取删除状态前后保持一致。查询调用方在使用枚举结果前重新核验上下文，在使用过滤或碰撞结果前同时核验实体。过滤拒绝仍影响结果。不得把单页实验或前后值相同当成跨回调读取许可、释放保护或实机性能结论。

### 2026-12-13 原生遍历与动态结果

[空间分区遍历与动态碰撞顺序](task5-partition-order-progress.zh-CN.md)要求在本提供器的分区回调中仅采集身份并核验本地资格，原生返回且出口成员齐全后才执行过滤和碰撞。过滤器可使后续候选失效，仍须逐项重查。遍历期间的读锁、模型缓存临界区和同线程重入拒绝均不构成双域实体寿命保证。

### 2026-12-13 客户端出口与预测阶段

[客户端出口查询与宿主预测时序](task5-host-prediction-progress.zh-CN.md)要求服务端成员核验只在完整观测的正常预测阶段内借用，且必须是同一玩家命令和同一份客户端发布。收包重算、命令结束、发布撤销、开始异步提交或时序中断后停止借用。宿主须另行保证两端写入和直接释放与本次同步查询互斥。取消不能中断已开始的读取，丢失实体寿命覆盖需另行撤销发布。

### 2026-12-13 收包结束和释放时点

[接收结束、释放前通知和查询撤销](task5-packet-return-progress.zh-CN.md)要求保留同一批接收身份。单次实体处理成功只确认接收状态。后续还有更新时重新借用前一帧建立基准，外层成功结束后才交付最终清单。失败应在借用失效前撤销原接收。网络实体直接释放须在拆除前通知，移除入口仍须验证旧身份。逐次读取撤销不能取代宿主写入排斥。

### 2026-12-13 服务端写入和读取撤销

[服务端移除时序与命令撤销](task5-server-removal-progress.zh-CN.md)要求在首次影响借用的操作前通知。拒绝在物理待删、关联解绑或清理期间重新授予受影响的借用。跨线程信号只针对捕获的绑定。失去命令资格与失去网络覆盖分开处理。只有在宿主保护的读取结束、清理完成且所有相关写入静止后才允许重新建立绑定。

### 2026-12-13 分区交接

[分区预查询、重入和写入交接](task5-partition-writes-progress.zh-CN.md)要求将同线程重入限制延伸到回调副本释放。可延迟写入方须在任何变动前对每一条受影响的绑定申请交接，在回调之外等待所有读取结束，完成更新及后续工作后才允许重新绑定。仅撤销不能授予写入权限。隐式且不可推迟的更新须由宿主另外排除，重复枚举和一次主动刷新均不足以证明这一点。

### 2026-12-13 接地、位置和接触顺序

[移动命中顺序、接地和位置判定](task5-movement-order-progress.zh-CN.md)保留静态与动态合并原值。Ground 只在消费者副本中恢复比例和终点。Position 在第二个 mask 后核验所需的完整句柄。allsolid 后停止后续道具。道具数组顺序不能证明实际分区顺序，两个命中均为世界实体时还要检查 hitbox、表面及法线。

### 2026-12-13 原查询与本地候选对照

[候选顺序与原查询回放](task5-candidate-order-progress.zh-CN.md)要求同一请求、列表代次和嵌套回退关联。对照前先按实际顺序重建原始返回。界内列表的包围盒剔除发生在过滤后。原查询结束后的未知决定、缩短或舍入改变的射线及出口候选均不能沿用入口顺序。保留完整射线和原过滤结果。

### 2026-12-13 同场景逐件道具读取

[静态道具裁剪与同场景有序查询](task5-ordered-scene-progress.zh-CN.md)使用世界前平面在来源侧裁剪，保留裁空证据。原清单配对后，先读取世界与引导几何，再按原过滤决定逐件取值。部分访问的完成状态不可作为完整静态查询。回调有效性检查在防重入范围内，访问结束后不允许保留读取能力。未见过的后续决定和出口来源仍需独立证据。

[完整扫掠路径与过滤决定](task5-full-ray-progress.zh-CN.md)规定世界截短或舍入后必须绑定本次完整收集。相同预建列表保持原始顺序，直接收集绑定完整射线，回退还绑定内层调用和外层查询。过滤回调前缀须对应，拒绝有效，未见过的决定保留原返回。出口需独立证明对象、空间、顺序和寿命。

[双侧有序碰撞比较](task5-linked-order-progress.zh-CN.md)要求独立的出口顺序、成员、完整盒体与姿态。两侧同一对象分别裁剪，共享决定必须绑定实际过滤事件。前后扫描核对集合，客户端须使用同一次预测和发布。服务端成员只用于核验，不提供替代接触。

[移动查询和原始过滤决定](task5-movement-filter-progress.zh-CN.md)要求分别标记原查询、过滤器取得与变更、列表准备批次，按实际先后核对类型、世界、实体段、过滤起止、边界、裁剪和交还。相同地址可以连续用于多个请求，缺少原始决定时动态诊断不可用。移动层直接选路与列表内部嵌套回退分别核对。

[移动列表、直接查询与未命中表面](task5-movement-observer-progress.zh-CN.md)要求分别核对准备参数、插入顺序、两组数组、玩家和查询代次。归还、重置、丢失观测或重入时中止。直接选路和列表内部回退分别归属。世界截短能改变剔除与裁剪次数，即使最终命中相同也要保留中间证据。未连接模型缓存的独立引擎不能以空掩码进入直接分区遍历。

[直接查询、列表收集和落地判断](task5-direct-partition-progress.zh-CN.md)要求区分原短段与独立完整段。在受保护的分区遍历内只保存有界标识，退出后由同一份清单两次解出完整身份。进入、返回和交付前均核对服务。原始事件缺失时禁止补调过滤器。落地查询的原始命中和上层恢复的端点分开记录。

[移动列表的 BSP 准备与碰撞](task5-movement-leaves-progress.zh-CN.md)按列表的实际准备入参逐面扩展 1，分割时先走后侧，前侧按先进先出处理。保留首次访问的刷体及相交地形编号。非实心标志影响静止查询。每次核对关联独立地图代次、列表代次与分组前顺序，同地址同内容不能替代有效期证据。

[移动命令、准备范围与选路](task5-movement-command-progress.zh-CN.md)要求以本次 SetupMovementBounds 的输入、站立盒与原始盒调用绑定命令。进入 ProcessMovement 才允许原始查询，返回即退休。保留列表选择的接收者与结果，单独处理 Position。读取前后复核命令、票据、成员与原过滤事件，取消后不发布。
