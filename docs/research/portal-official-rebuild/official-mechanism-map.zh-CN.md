# M1：参考 Portal 单人机制图谱

日期：2026-10-11。本文是**参考源码事实及适配推论**，不是 L4D2 运行能力证明。版本、局部修改和文件哈希见 [M0](baseline-and-assets.zh-CN.md)。下文 `R/` 代表 `Reference Code/portal-sdk-2013/src/game/`，行号对应已冻结的工作文件。

## 结论与编译边界

参考机制不是改写整块 BSP，也不是碰到门后做一次 Teleport。它在同一物理世界中为参与者维护局部碰撞环境：只读提取并裁剪附近几何，加入门缘约束和出口侧表示；movement 查询与玩家物理代理必须使用一致的环境；真实跨面时移交归属、位置/速度/角度和物理代理，再通知客户端眼位与模型呈现。

`R/server/server_portal.vcxproj:1467/1471/1484/1491` 与 `R/client/client_portal.vcxproj:1440/1452/1454` 指向 **shared** movement、PortalSimulation、StaticCollisionPolyhedronCache。server 下同名副本不能与之混读。`CLIENT_DLL` 分支有查询/呈现环境，但创建物理对象、物理替身和若干远端实体查询是服务端分支。`portal_physics_collisionevent.cpp` 由物理宿主使用，不等同于客户端 renderer。

```mermaid
flowchart TD
  P[门放置/链接变化] --> G[只读原几何 → 裁剪局部几何和门缘 → 创建碰撞表示]
  T[Touch / 门环境准入] --> O[唯一归属与孔内标志]
  G --> Q[movement 组合查询：本地 / 门缘 / 远端 / 实体]
  O --> Q
  O --> F[玩家物理代理 / 碰撞过滤 / 必要替身与接触刷新]
  Q --> X[真实跨面判定]
  X --> C[变换、归属移交、物理代理与 Teleport]
  C --> E[客户端传送通知、眼位和角度历史]
  E --> V[最终相机 / viewmodel / 门景]
  O --> B[身体及当前武器副本和裁切]
  F --> Q
```

这是职责关联图，不表示所有节点在同一个 tick 依次执行。实际时钟见后表。

## 1. 环境生成和原几何

`PortalSimulation.cpp::MoveTo:200 → CreatePolyhedrons:1836 → CreateAllCollision:1606 → CreateLocalCollision:1624 / CreateLinkedCollision:1738`。

1. 根据门中心、法线、面内轴和链接变换更新两侧空间关系，保留本地侧世界几何，构造门户局部边界。不是按某条 brush 整体清空 contents。
2. `CreatePolyhedrons` 用门朝向构造采样盒，再取 AABB 枚举原 brush；mask 包含 solid brush、playerclip、monsterclip。参考最小采样尺寸 200×200×252 是范围策略，不是门洞大小。
3. `StaticCollisionPolyhedronCache.cpp::Update:130` 通过 `GetBrushInfo` 获取平面、生成多面体并汇总缓存。static props 在 `:294` 起经 `GetAllStaticProps → modelinfo::GetVCollide → GetConvexesUsedInCollideable → PolyhedronFromConvex`，变换到世界坐标，再按门环境裁剪。
4. `CreateLocalCollision` 生成世界 brush 碰撞、逐个静态 prop 的裁剪表示、局部 wall/tube 和 surface 等边界数据；部分生成受 VPhysics simulation 开关影响。prop 表面属性不能因合并碰撞丢失。
5. linked collision 使用另一端环境及门变换。movement 并非总把 hull 旋转后当成正确 AABB；原版辅助函数本身有适用范围与 TODO，见第 3 节。
6. 几何与碰撞主要随放置、链接、开关和地图生命周期更新；查询不能每次重新构建全图。`ClearEverything:593`、`DetachFromLinked:2292`、`Clear*Physics/Collision` 按依赖释放，**先物理对象，再其引用的碰撞数据，再多面体**。

这能解释“保留完整 BSP，门洞内仍能停住”的几何基础，但需要 C01/C02/C04 三项接入配合。它没有自动证明 L4D2 displacement、所有 prop solid 类型均已覆盖。

## 2. 进入、归属、孔内与退出

`prop_portal.cpp::StartTouch:1435 / Touch / EndTouch:1481 → PortalSimulation::TakeOwnershipOfEntity:669 / ReleaseOwnershipOfEntity:863`。

- 触碰体积负责发现参与者；“进入环境”“实体的一部分位于孔内”“中心实际跨面”是不同条件。
- 归属是单一的，变更同时维护 simulator 的 owned 列表/标志及 player 的 `m_hPortalEnvironment`（`prop_portal.cpp:1522/1528` 回调）。world、helper、shadow clone 等不能按普通实体重复认领；必要时递归处理子实体。
- `TakePhysicsOwnershipOfEntity:732` 根据实际物理对象和链接关系维护另一侧物理替身；`CollisionRulesChanged`、Wake、`RecheckContactPoints` 让既有接触重新求值。
- `RecheckEntityCollision:843` 遇到物理 callback 会排队，不能在错误阶段直接改接触/销毁对象。
- `PrePhysFrame:2383` 更新孔内标志并在变化时刷新碰撞；`PostPhysFrame:2438` 校验玩家环境与模拟归属，避免环境不同步导致穿地。
- `EndTouch` 不能简单等同“退出即清状态”：仍检查已经跨面的实体；天花板及蹲伏分支会影响释放时机。

`ReleaseAllEntityOwnership:906` 会先调用 `RemoveEntityFromPortalHole:578`，后者可能经 `FindClosestPassableSpace` 做局部脱离。**参考源码确实有占用时的脱离处理**；我们的要求是验证其条件和终态，不是禁止所有推出动作，也不是允许无条件推出掩盖错误。

## 3. movement 查询与任意朝向

`portal_gamemovement.cpp::ProcessMovement:120` 在原 PlayerMove/FinishMove 周围建立 portal 查询语义；ground (`:397`)、Categorize (`:494`)、CheckStuck (`:613`)、TracePlayerBBox (`:682`)、TestPlayerPosition (`:714`) 都需要一致的碰撞环境。

`portal_util_shared.cpp` 的主要层次：

| 入口 | 读/写及条件 | L4D2 必需能力 |
| --- | --- | --- |
| `UTIL_Portal_TraceRay_With:357` | 环境无效时原 trace；有效时比较 real/portal trace；force 标志改变选择 | C03 作用域与完整 trace 合成 |
| `UTIL_Portal_TraceRay:572` | 测试本地裁剪世界、tube/wall、变换后的 linked world、实体及 static props；保留过滤与命中语义 | C01/C02/C03/C05 |
| `UTIL_PortalLinked_TraceRay:795` | ray 转到另一端，结果法线/点回到查询空间，检查孔域 | 向量/点/法线和距离语义 |
| `UTIL_Portal_TraceEntity:838` | 原 SweepCollideable 和完整实体 hull，组合局部与链接模型 | 查询完整 hull，不能只测中心 |
| `CTransformedCollideable:35` | 包装远端实体的碰撞表示，变换空间但转发身份/固体规则 | C05 ABI、实体身份、过滤与预测一致性 |
| `TraceEntity:1040` 附近 | **服务端**枚举 linked simulator owned moveables，变换后 ClipRayToCollideable | 不会自动囊括所有出口 NPC，也不自动具有客户端等价物 |

两个直接影响架构的边界：

1. `TraceRay_With` 有 **只对 `ray.m_IsRay`** 做的 linked 补充路径；`RayTransform` 附近明确标记 extents 旋转后仍轴对齐的 BUGBUG。不能复制这个捷径就宣称支持任意角度的玩家 hull。候选适配是在查询空间中保持 L4D2 hull 语义，变换被测几何/实体；需要 C02/C05 证明，尚未写成既定接口。
2. 首版虽不传送感染者，仍要让出口应阻挡的感染者进入碰撞查询集合。必须把**远端查询资格**与**实体自身传送资格**分开。客户端也要得到足够一致的阻挡表示；不能照抄 server-only 分支后接受长期预测穿入。

普通移动继续由 L4D2 原 GameMovement 执行。整体替换为 PortalGameMovement 会顺带改变普通加速度等行为，不符合已批准范围。

## 4. 玩家物理代理与必要刚体响应

`R/server/physics.cpp:239/240` 分别安装 collision solver 和 collision event handler，两者不是同一接口。

`PortalPhysFrame:1650` 的关键顺序：

```text
CPortalSimulator::PrePhysFrame
→ CPhysicsShadowClone::FullSyncAllClones
→ BufferTouchEvents(true)
→ PhysFrame
→ PortalPostSimulationFrame（执行延迟工作）
→ BufferTouchEvents(false) / FrameUpdate
→ CPortalSimulator::PostPhysFrame
```

`portal_physics_collisionevent.cpp::ShouldCollide:17` 通过归属和孔内标志决定 owned 对象与原 world、模拟静态物、远端表示、shadow clone 的相容性，再保留基类游戏规则。效果是对应参与者由局部环境约束，**不是把地图的碰撞全局关闭**。`ShouldSolvePenetration:168`、`PreCollision:403`、`PostCollision:427` 和队列同样影响正确性，不能只接一个 bool 回调。

`physicsshadowclone.cpp::CreateShadowClone:919 → FullSync:143 / FullSyncPhys:595 / PartialSync:734`：克隆物理几何、状态与碰撞身份，在变换空间中模拟，按阶段同步接触造成的变化；不是一个只随位置变化的渲染影子。`FullSyncAllClones:1011` 的调用时机属于物理步。

玩家还存在第二条反馈链：

```text
R/server/player.cpp::PostThinkVPhysics:4633
  保存 m_vNewVPhysicsPosition / m_vNewVPhysicsVelocity，处理站立/蹲伏代理与 step
→ PhysicsSimulate:3183（消费 usercmd 后）/ UpdateVPhysicsPosition:4707
  m_pPhysicsController->Update(position, velocity, arrival, onground, groundPhysics)
→ Portal 玩家 VPhysicsShadowUpdate:1134
  读取物理代理的新位置/速度，按接触和误差决定是否回写玩家
```

Portal 的 `VPhysicsShadowUpdate` 在没有门环境时调用 BaseClass；有环境时部分位置合法性判断改用 Portal trace，并维护 `m_oldOrigin`、接触与 ground。这解释了为什么只替换 TracePlayerBBox 可能仍被原墙的物理代理拉回。参考代码仍含普通 UTIL_TraceEntity 分支及卡住 fallback，需根据实际接触分支移植语义，不能把整个函数简化成“关闭物理回写”。原代码失败时还有伤害行为；本项目不借此增加伤害规则，god 1 也不豁免正常门的碰撞错误。

## 5. 跨面提交与局部辅助

`prop_portal.cpp::ShouldTeleportTouchingEntity:799 → TeleportTouchingEntity:924`。

先检查 active、linked、归属、平面/中心等条件；若物理回调阶段不宜直接执行，经 portal call queue 延迟。实际提交读取有效运动来源，必要时处理蹲伏/hull 中心，再变换。

玩家与普通刚体不同：参考玩家位置使用 `T(center) + (origin - center)`，速度使用旋转 `R·v`，眼/命令角使用完整朝向变换。玩家世界轴对齐 hull 的脚点不等于刚体原点，不可无条件使用 `T(origin)`。

提交协调释放入口/取得出口归属、清 ground、命令角与眼角、`UpdateVPhysicsPosition`、Teleport、动画与客户端通知。当前工程一次 server Teleport 只对应其中一个调用。

| 参考处理 | 源码依据 | 本版适配决策 |
| --- | --- | --- |
| 向上地门出口最低玩家速度 300、出口最大速度 1000 | `prop_portal.cpp:41/42` 及 Teleport 分支 | 列为穿越局部辅助；核对触发姿态和实际速度，再单独启用/验证。不能把普通 L4D2 speed/airaccelerate 改为 Portal 值，也不能同时承诺无条件保速和原版限速 |
| 部分地面/斜面组合强制 duck，中心补偿 16 | Teleport 玩家分支 | 机制需要研究；16 不是可直接搬到 L4D2 的人体常量，绑定实际 hull/duck 数据 |
| `FunnelIntoPortal:186` | shared movement，对下视、下落等特定条件施加辅助 | 与普通空中加速度分离，先作为有条件的兼容项验证，不全局改运动 |
| 门缘/tube | Simulator 几何及 TraceEntity | 必需碰撞机制；与中心吸附/自动推入无关 |
| stuck/depenetration | movement CheckStuck、RemoveEntityFromPortalHole、player shadow update | 保留有前置条件的恢复职责；不能掩盖正常出口障碍遗漏 |
| `FixTeleportationRoll:644` | client player，参考 rate 120、acceleration 400；ground 和近倒立分支不同 | 门姿态变换与逐步回正分别验收；现有自定义回正参数不自动成为官方基准 |

以上数值是参考版本行为，尚不是新的 L4D2 产品配置。

## 6. 客户端、身体和渲染

`c_portal_player.cpp::PlayerPortalled:1026 → DetectAndHandlePortalTeleportation:1098` 保存/消费传送矩阵；变换 Portal 自己的两份眼位状态，重置眼角插值、更新动画，并旋转 viewmodel `m_vecLastFacing`。这不等于“把 L4D2 全部原生 origin 历史乘矩阵”。

`UpdatePortalEyeInterpolation:1299` 先传递正常 eye 运动增量，再处理剩余眼位偏差；参考跟随 100 units/s、最大 lag 150。`CalcPortalView:1511` 在眼位跨面而身体还没提交时，按环境/孔径/姿态条件变换**本次呈现**。递归视图不能再次消费真实传送事件。详细对照见 [连续性链路](continuity-chain.zh-CN.md)。

`c_prop_portal.cpp:326` 附近管理附近渲染实体：排除本地第一人称 viewmodel，仅纳入 owner 当前选中的 weapon worldmodel；以 owner/实体位置和 hitbox 判断跨门，设置裁切，创建/更新/删除 `C_PortalGhostRenderable`。身体、held worldmodel、viewmodel 是三类表示。物理 shadow clone 与 render ghost 不可合并。

`PortalRender.cpp:596/646/795` 调度 stencil/backbuffer/RT 路径；`portalrenderable_flatbasic.cpp::RenderPortalViewToBackBuffer:420 / RenderPortalViewToTexture:524` 变换完整视角、出口 clip plane、自定义可见性和递归深度，并恢复 frustum、视图、clip plane。`portal_render_targets.cpp::InitClientRenderTargets:183 / ShutdownClientRenderTargets:210` 成对管理 Portal、水和 depth-doubler 纹理。

这些语义用于审核现有 renderer 的状态边界；不要求先丢掉已可用的 L4D2 递归图像。保留视觉基线从 M3 开始，M6/M7 分别补齐相机及身体/武器一致性。

## 7. 生命周期与时钟/写入责任

| 状态 | 主要写入者与空间 | 触发/消费者 | 失效处理 |
| --- | --- | --- | --- |
| 门位姿、链接、矩阵 | prop_portal NewLocation/UpdatePortalLinkage；世界/两门变换 | 放置/链接事件，查询和呈现读取 | detach、重新生成，不能让旧查询对象留到新门 |
| 静态多面体/碰撞模型 | Simulator、StaticCollisionPolyhedronCache | 门变化/level；movement 和 physics 读取 | 物理对象先于其模型释放 |
| 唯一 owner、孔内标志 | Take/Release ownership、PrePhysFrame；实体身份 | touch/物理步；过滤、player env | release/recheck；移交不等于普通删除 |
| movement origin/velocity/ground | 原 movement 与真实传送提交；当前世界 | usercmd/tick；后续玩家物理更新 | 不让旧命令结果覆写新空间 |
| player shadow target/result | PostThinkVPhysics/UpdateVPhysicsPosition/ShadowUpdate | usercmd 到 physics step 双向交接 | 玩家实体/站蹲代理更换时失效 |
| shadow clone 状态 | Full/PartialSync，两个变换空间 | 物理前/回调/物理后 | callback 中排队，脱链释放 |
| 客户端 Portal eye 与 pending 事件 | PlayerPortalled、DetectAndHandle、UpdatePortalEyeInterpolation | 通知/客户端视图更新；CalcPortalView | 消费一次、实体失效清理 |
| 主视图、viewmodel、ghost | 相机/模型呈现，各自职责 | render frame；递归视图读同一结果 | pop/restore，去掉过期副本 |

`NewLocation:2062` 在移动前释放旧归属；`FizzleThink:620` 使门失效并 detach/release；`UpdatePortalLinkage:1830` 根据双方 active/link 状态重新 MoveTo/Attach 或清链接；`Pre/PostUTILRemove:2727/2761` 处理实体移除。源代码使用自己的实体/通知体系；新项目的 epoch、命令内序号和幂等事件契约属于 M3 适配设计，不能伪称原版已有同名结构。

## 8. 五个场景走读及交给 M2 的问题

| 场景 | 参考机制链 | 必须在 L4D2 判定的问题 |
| --- | --- | --- |
| 半穿门停住并倒退 | touch 取得环境 → 孔内过滤/局部 trace 与 shadow 一致 → 尚未跨中心不提交 → 退出时释放/recheck | C03 ground/stuck 等是否绕过局部查询？C04 原墙接触是否仍拉回？ |
| 出口被感染者或 prop 占据 | 远端实体碰撞表示参与 query → 命中带回查询空间 → movement 被阻挡；必要物理响应经替身同步 | C05 查询集合不能仅含已获 portal owner 的实体；角色与刚体分别验证，包含客户端预测 |
| 地门高速落入转墙门 | 准入/hull 门缘 → 跨面 → duck/center 规则 → R·v 及局部速度辅助 → 代理/归属移交 → 通知/眼位/viewmodel | C06 旧 origin 选样问题仍在吗？C04 后续物理步是否覆写？C02 任意旋转 hull 是否真实正确？ |
| 占用期间重放或关闭 | NewLocation/Fizzle → 孔内脱离、释放旧归属、detach → 新几何/链接；清旧接触及呈现 | C08 能否在 callback 外完成释放，旧实体和门版本是否失效？不能默认禁止重放 |
| 物体横跨门面 | 原实体唯一归属 + 另一侧 shadow clone + Full/PartialSync 接触，render ghost 分开 | 物体自身传送延期；为玩家阻挡必需的表示/接触不可延期。C04/C05 需要证明响应回到正确对象 |

M1 已形成目标相关主链、边界和依赖图谱；没有运行参考游戏作零售体验比对。L4D2 仍缺的 ABI、自然调用和行为证据集中到 [M2 矩阵](l4d2-capability-matrix.zh-CN.md)，不据此提前宣布可完全复刻。
