# Task5：无模型 VPhysics 远端查询（2026-12-12）

已实现普通 `SOLID_VPHYSICS=6` 且 `GetCollisionModel()==nullptr` 的远端裁切，并接入现有同步提供者。BBox/OBB继续使用上一检查点的完整hull实现。带studio/BSP模型的VPhysics、其他类型、客户端出口库存和实际movement接入仍未完成；本轮没有游戏部署或采集要求。

## 实现合同

新增 `PortalDynamicPhysics.cpp`；`Adapter::ClipTransformed` 根据原solid分派：2/3进入既有Box适配，6进入无模型物理适配，未知类型明确不可用。输入ray/pose先复制，保留80字节原ray、完整hull和32位mask，不缩减或旋转原hull。

物理适配读取原handle、flags、碰撞origin/angles、PhysicsObject以及GetCollide返回值。用 `portalTransform * originalCollisionPose` 合成姿态；原实体、物理对象和CPhysCollide均不修改。调用期栈上collideable代理给零售引擎提供合成姿态和一个只暴露已证slot74的物理视图；后者返回借用的原CPhysCollide，实际TraceBox、surface和entity归属仍由引擎执行。产品查询不创建、复制或持有新物理模型，不把引用带出本次调用。

查询前后核对原collideable表及slots、solid/flags/model/handle/pose、PhysicsObject表/slot74和CPhysCollide。原PhysicsObject/getter的异常、原生裁切/守卫失败沿现有Adapter → SAME Source/Owner传播restart；借用变化或数据不足拒绝本次结果，失败保留调用者输出。提供者继续核对同域完整handle、Source/Ticket和最终命中身份。

仅fraction=1不能证明查询完成。冻结无模型原生分支要求读取physics、collide、angles、origin，再调用TraceBox；代理必须看到这四项各一次且没有其他分支被调用，才接受结果。因此真实miss可以成功返回，未消费物理资源的分派不能伪装成空场景。缺失PhysicsObject/Collide、非空model、custom/root/hitbox和未知类型分别拒绝。

这种同步借用仍依赖实际调用者scope和对象寿命；前后指针相等不是异步寿命保证。带模型缓存的路径尚未借用，不能因为无模型分支通过就推断其锁/引用计数已解决。

## 源码及目标依据

复用[上一页VPhysics分派表及完整REA](task5-remote-box-progress.zh-CN.md)：L4D2源 `engine/enginetrace.cpp:904–1050,1201–1295`、`public/vphysics_interface.h`，交叉参考两树 `portal_util_shared.cpp` 的变换职责。目标engine RVA178d70确认collideable slot18 → PhysicsObject slot74（均ECX=this、无栈参数、EAX指针），slot8/9给出原碰撞姿态；物理slot36接原ray/mask和空convex-info。

零售 `ClipRayToVPhysics` 的AL表示“执行了物理查询”，与“命中”不同。外层engine继续完成默认surface/entity归属。无需重做这些地址、BBox/OBB或实体列表映射，本轮没有新REA会话；57条关闭快照保留。SDK没有全量替换。studio/Physics2/brush及逐凸体contents的新事实继续作为下一类型适配依据。

## 验证

| 检查 | 结果与范围 |
|---|---|
| 受控物理边界 | 17组；原ray/mask/姿态/模型/归属、执行后的clear、未执行拒绝、缺失模型/槽、非支持类型、变化、异常、线程/rebind及输出保持 |
| 提供者 | 47组（原44+3）；物理成功、CPhysCollide变化、异常向同Owner传播及资源平衡；既有BBox/OBB/静态过滤/完整身份回归保持 |
| RED | 新API不存在的编译失败和提供者未接线时的断言失败分别保留 |
| 独立进程原生几何 | 396次变换查询 + 396次预变换模型对照，360命中（含144重叠）、36 miss，命中/startsolid/allsolid分类差异0 |
| 原生字段 | fraction最大差 `2.68220901e-07`，start/end坐标 `6.10351562e-05`，normal `3.24845314e-06`，plane distance `0.000595092773`，left差0；contents一致 |
| 测试模型 | 1个原模型+12个预变换模型，共13/13释放；每个模型由两个分离凸体组成，能区分实体物理模型和包围盒替代 |
| Debug x86 | 0错误 / 0警告；独立runner的C4324对齐提示单列保留 |

原生测试覆盖4种原碰撞姿态×3种门姿态、point/小hull/完整玩家hull、双向3轴扫掠、从内部退出、静止重叠及明确miss。对照把原凸体依次施加原姿态和门变换后建立本地测试模型，保持同一完整ray，不用生产Compose生成期望。几何/字段比较容差在测试中明确：fraction、坐标、normal、distance为0.001，left为1e-5；最大误差如上，不声称位级一致。

helper单独加载冻结engine/vphysics和依赖库，临时在自己的engine实例注册真实碰撞接口并在退出时恢复；仅helper这样设置，全无产品全局写入。实际CPhysCollide/TraceBox和模型释放执行了冻结库代码，PhysicsObject getter和entity attribution是受控替身，未加载client/server，未连接游戏。测试不证明真实PhysicsObject寿命、实际模型缓存/PVS、任意动态实体覆盖、性能、C04或历史准备故障已闭合。

## 身份与后续

离线 **pe-6B1C3AE2**，SHA `7885c69681178a110b1d903728648d41fc63527357116644f43b553e05277258`；包 `.superpowers/artifacts/task5-remote-physics/pe-6B1C3AE2/`，[机器核验](evidence/task5-dynamic-provider-2026-12-11/verification-remote-physics.json)包含本轮源码、旧检查点和原始日志。工作记录为 `remote-physics/`，原生首次及字段扩展两轮结果都保留。游戏仍安装 **pe-6B1B8CFE**，未启动、注入、部署、commit/push。

下一步是带studio/BSP模型的远端VPhysics：明确实际MDL缓存/物理资源的调用期寿命，保留宿主Physics2选择、逐凸体mask筛选和最终trace元数据；缺失资源与合法mask排除分开。继续补BSP/custom/hitbox/root等所需类型及客户端出口数据，再核对缩短ray/消费者字段、C04、参与者选择和唯一提交。完整Task5、Task4实际消费者及正式穿越验收仍开放；出现需要实机回答的具体问题后才给候选与开始/动作/停止步骤。

## 后续studio检查点

普通studio solid6已在[后续实现](task5-remote-studio-progress.zh-CN.md)接入缓存借用并完成限定离线检查。当前离线pe-6B1C467E；本页无模型结果和pe-6B1C3AE2包保持原始记录。model-backed BBox/OBB、BSP/其他类型、实际游戏缓存寿命与完整Task5仍开放。
