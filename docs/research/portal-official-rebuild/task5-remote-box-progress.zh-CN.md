# Task5：远端 BBox/OBB 与原生碰撞分派（2026-12-12）

本页保留远端普通 BBox/OBB 的 **pe-6B1C3445** 检查点及VPhysics分派映射；后续无模型物理实现见[当前VPhysics进度](task5-remote-physics-progress.zh-CN.md)。下文先保留前一 BBox 检查点，再记录 OBB 续作与当时的新证据。仅离线构建、受控测试及独立进程原生对照，没有安装、启动/注入游戏或新的游戏操作要求。完整 Task5、C04、实际 movement 回填与提交仍未完成。

## 前一 BBox 检查点：实现与范围

`ClipTransformedBox` 同步读取原 collideable 的 solid、flags、model/type、handle、mins/maxs/origin，返回前重读表与值。BBox 原碰撞轴是世界轴，不叠加实体视觉角度；经门变换后保留全部八角、完整原 ray/hull 和32位 mask。缺失、变化、非当前身份均拒绝结果；getter/native 异常沿现有 adapter → SAME Source/Owner 传播 restart。

栈上代理仅给自己的 flags 增加 custom ray/box 位，在自己的 `TestCollision` 中调用 `TraceBoxGeometry`。原实体 flags/模型/位置及引擎对象均不修改，不转发原实体 custom callback。引擎继续负责原模型 contents/mask、studio 材质和原 handle 归属。输入仍限普通 SOLID_BBOX；原 custom、hitbox mask、root、brush model、其他 solid 明确拒绝。客户端出口库存未证时继续拒绝，不能借服务端数据冒充预测完整性。

值几何采用完整15轴 SAT（双方各3面轴和9条边叉积轴），将轴归一化后使用世界距离 `0.03125`。先检查未扩张真实交集，再按宿主 BBox 的容差、startsolid/allsolid、left、start/end 和未膨胀目标支撑面合同生成几何字段。不把旋转盒体扩大成 AABB，不旋转或缩减原 hull。几何成功没有 movement 权限。

## 原生差异及归因

最初的重心 OBB 适配通过20组受控边界测试，但冻结 engine 的378个基础输入中有33个几何差异，包含漏碰撞和错误 allsolid。手工构造的同尺寸重心 OBB 复现差异，轴对齐等价 BBox 正常。旧实现、可执行文件、失败输入生成器和输出保留在 `remote-box/obb-only/` 及同目录诊断文件。

源码 `public/collisionutils.cpp:1469–1690` 和完整汇编 `10157930` 显示：原生 OBB 对未归一化叉积轴直接使用固定容差。同一 yaw90 输入仅将容差 `.03125` 改为0，就由 miss 变为 fraction=`0.388888896` 的命中；支持近退化分离轴的容差归因。未修改引擎容差。非零局部重心案例还保留了原生 OBB 外接球拒绝差异。

最终参考宿主 `engine/cmodel.cpp:945–1110` 的 BBox 字段合同，不继承 scalar OBB 已注释的 left fraction 缺口。这是宿主适配，不是全局原生 OBB 修复，也不关闭历史 VPhysics 准备失败/不收敛问题。

## 可复用证据

源码快照仍为 `c6e36f88f0ce10ee115451060d56d3efe0b46c82`。宿主相关文件：`engine/enginetrace.cpp`、`engine/cmodel.cpp`、`public/collisionutils.cpp`；Portal两树 `portal_util_shared.cpp` 的变换/custom/hitbox限制作交叉参照。

- [getters ABI](evidence/task5-dynamic-provider-2026-12-11/remote-box-obb-getters-abi.json)：slot1/2/8/9，ECX=this、无栈参数、EAX返回引用；slot7/11/12沿用已证分派。
- [client归属](evidence/task5-dynamic-provider-2026-12-11/remote-box-client-attribution-abi.json)及[server归属](evidence/task5-dynamic-provider-2026-12-11/remote-box-server-attribution-abi.json)：slot0返回handle；client还调用handle slot6，server直接使用。完整身份检查保留。
- 既有[Clip汇编](evidence/task5-dynamic-2026-12-11/clip-collideable-abi.json) `1017a111–1017a120` 已证代理slot4的ray/mask/trace参数。[新增OBB汇编](evidence/task5-dynamic-provider-2026-12-11/remote-box-hull-abi.json)确认固定容差和六参数独立诊断边界；没有从伪代码猜ABI。
- REA逐轴动态观察因本机Frida绑定缺失不可用，[错误保留](evidence/task5-dynamic-provider-2026-12-11/remote-box-native-tolerance-observation.json)。未另写分析器或安装依赖。之后用已证ABI进行独立进程单变量测试，不写成逐指令观察。REA已关闭，46记录快照为 `remote-box/engine-hull-analysis-snapshot.json`。

## 验证与封存

| 检查 | 结果 | 范围 |
|---|---|---|
| BBox适配 | 20组 | 原参数、八角、model/handle、借用变化、异常/线程/输出保持 |
| 提供者 | 41组 | 含7组远端成功、形状/身份失效、故障传播及client拒绝 |
| 动态值查询 | 26组 | 含7组解析几何、重叠退出、容差不制造假碰撞及无效输入 |
| 原生包装 | 24组 | filter/clip/枚举、guard、线程、sticky fault |
| 冻结engine独立进程 | 379次变换、163次直接对照 | 337命中（含84重叠）、42 miss，几何分类差异0 |
| 直接BBox可比字段 | 162例 | fraction/start/all、start/end、normal、distance、left；left差异0 |
| 独立几何oracle | 最大fraction差 `0.000168551144` | 精确交点与容差命中有区别，不宣称位级相同 |
| Debug x86 | 0错误/0警告 | standalone C4324对齐提示保留 |

原生测试涵盖14姿态、point/小hull/完整hull、双向、静止重叠、退出及miss；另有非零重心控制和两次内部容差对照。引擎确实执行裁切，但 entity attribution 是受控替身，原生测试模型为空。studio metadata保持仍只有源码/ABI与受控边界测试，尚不是实际游戏模型验证；不证明客户端库存、任意实体类型、性能或C04。

离线 **pe-6B1C2F6C**，SHA `555bfa85cf4b327b1ff1d5d6f5683752f8ab81d994756ac66f9c41a7ee9ecde3`，包 `.superpowers/artifacts/task5-remote-box/pe-6B1C2F6C/`；[机器核验](evidence/task5-dynamic-provider-2026-12-11/verification-remote-box.json)记录源码、旧证据及失败/成功产物。游戏仍为 **pe-6B1B8CFE**，未部署、未commit/push。

## 当前 OBB 续作

普通 `SOLID_OBB=3` 读取原 `GetCollisionAngles`，按 `sourceToQuery * originalCollisionPose` 合成旋转和平移，再使用同一个重心盒体和归一化 SAT。`PortalGroupGeometry::Compose` 复用已有矩阵乘法和 Euler 提取；没有改变原 `Link` 的计算合同。原 BBox 继续忽略视觉角度，即使其 slot9 缺失或返回 NaN，也不额外依赖该无关数据。

源码依据是宿主 `enginetrace.cpp:1135–1145`、`game/shared/collisionproperty.cpp:618–635` 与 `collisionproperty.h:351`，并交叉核对两树 `portal_util_shared.cpp` 的姿态乘法顺序。所用 angles slot9 ABI 已在前一检查点冻结，本次不重复映射。`SOLID_OBB_YAW=4`、原 custom/root/hitbox、brush model 和其他类型仍明确拒绝。

OBB 的原 angles 和原形状一起在查询后重读；getter 异常沿同一 Adapter/Source/Owner 传播 restart，变化、坏引用或缺失只拒绝本次值，失败不覆盖输出。新增测试不靠生产 `Compose` 生成期望角点；对原始非对称 bounds 的八角依次执行原姿态和门变换，独立检查合成。

| 本次检查 | 结果 | 范围 |
|---|---|---|
| 盒体适配 | 26组（原20+6） | 30组姿态组合、非对称 bounds、±90 pitch、缺失/坏/NaN角度、回调内变化与SEH |
| 同步提供者 | 44组（原41+3） | OBB成功、角度变化、异常导致同Owner重启和资源平衡 |
| 动态值查询 / ProductionEnvironment | 26 / 16组 | 姿态辅助变化后的相关回归；原生包装24组沿用前次证据 |
| OBB冻结engine对照 | 810次变换 + 810次零容差内部对照 | 30组原/门姿态 × 3种hull × 9条轨迹，720命中（含180重叠）、90 miss，分类差异0 |
| OBB独立SAT oracle | 最大fraction差 `0.000200947964` | 生产结果含世界距离容差；内部原生零容差与精确oracle非重叠fraction差小于 `2e-6` |
| 原BBox回归 | 379次变换 + 163次直接对照 | 原337命中、84重叠、42 miss和left字段结论保持；另保留两次内部容差控制 |
| Debug x86 | 0错误 / 0警告 | 日志与本次源码一起封存 |

新原生测试仍使用空模型和受控 entity attribution。810个零容差控制用于区分原生 OBB 的容差差异，产品没有把引擎容差改为0；这些结果不能证明实际 studio 模型、实时实体库存、客户端PVS或C04。

最新离线 **pe-6B1C3445**，SHA `3d6f09b909a1b776499fd442aada91c83c3d6462bd6b51e80698231ec4f9aa60`，包 `.superpowers/artifacts/task5-remote-obb/pe-6B1C3445/`；[机器核验](evidence/task5-dynamic-provider-2026-12-11/verification-remote-obb.json)保存513份源码、8个预期变更、前一检查点与本轮证据。原生helper的输入库/可执行文件哈希、RED和各次日志在 `remote-obb/` 中保留。游戏安装版仍为 **pe-6B1B8CFE**，没有部署、commit/push。

## VPhysics：新冻结事实，尚未实现远端适配

本次先读宿主 `enginetrace.cpp:852–1050,1201–1295`，然后仅补缺失的零售函数证据。目标仍为 engine SHA `677bbdc3430879a3c2bf25bd3a181791f2286e540260c946425746456cd3ce2f`。以下不是新游戏运行观察：

| 零售边界 | 已证语义 / 实现影响 |
|---|---|
| [ClipRayToVPhysics完整汇编](evidence/task5-dynamic-provider-2026-12-11/remote-physics-clip-abi.json)，RVA `178d70` | 五个栈参数 ray/mask/collideable/studioHdr/trace，`ret14h`、AL为是否执行物理查询；不是是否命中。伪代码将返回值误推成void，不能照抄其签名。 |
| 无模型路径 `178dca–178e35` | collideable slot18取PhysicsObject，后者slot74 (`+128h`) 取Collide；均ECX=this、无栈参数、EAX返回指针。以slot8/9姿态调用物理接口slot36 (`+90h`)，传原ray/mask、空convex-info、原collide。缺失对象/模型返回false，不能写成成功的空场景。 |
| studio原物理路径 `179000–179074` | model+`134h`为16位studio句柄；MDLCache slot12取VCollide，检查低15位solidCount、solids+4，使用solids[0]和原studio convex-info。原模型/缓存的借用寿命仍须明确。 |
| VPhysics2 `178f4f–178ff8` | 零售确实保留MDLCache slot13(handle,true)、Physics2 slot23(0)支持级别和物理slot32分派；studio支持级别≥3直接采用Physics2，较低级别继续旧物理。不能只按源码条件编译推断它未参与；本次没有观测实际开关/缓存。 |
| [studio逐凸体contents](evidence/task5-dynamic-provider-2026-12-11/remote-physics-studio-contents-abi.json)，RVA `177780` | gameData=0取header+14c，否则取对应bone内容（boneindex+0a0、stride d8、bone contents+b4）。这参与mask筛选；外层Clip命中后仍会按源码/已证汇编填写header contents及studio材质，不能混淆过滤数据和最终trace contents。 |
| [VPhysics2 contents入口](evidence/task5-dynamic-provider-2026-12-11/remote-physics-studio2-instruction0.json)，RVA `1777b0` | 经3条REA逐指令解码确认只取header+14c、`ret4`，忽略gameData；[后两条](evidence/task5-dynamic-provider-2026-12-11/remote-physics-studio2-instruction1.json)及[返回](evidence/task5-dynamic-provider-2026-12-11/remote-physics-studio2-instruction2.json)保留。提供者未把该地址建立为procedure，原失败结果也保留；未自制解码器或改动分析元数据。 |
| 非studio/brush路径 `179079–17918a` | brush点射线留给BSP；hull按支持级别选Physics2或CM_VCollideForModel。原物理branch使用[brush convex-info](evidence/task5-dynamic-provider-2026-12-11/remote-physics-brush-contents-abi.json)，读取宿主brush contents。不能用包围盒或统一CONTENTS_SOLID代替。 |

完整原始伪代码、汇编、两个回调表读取及逐指令结果均保存于本页 evidence 目录。REA已关闭；新 `remote-obb/engine-physics-dispatch-snapshot.json` 含57条记录，前一46条快照不变。外层Clip还区分studio mask排除、未取得物理资源、成功但未命中，下一适配必须保持这三种结果可区分；只看最终fraction=1不够。源码的GetExtraData会走MDLCache，当前函数内没有显式缓存临界区，不能据此推断调用者锁或跨调用借用有效。

## 后续工作

继续VPhysics/BSP等远端类型，先完成物理对象/模型缓存的同步借用与执行分支确认，再处理真实元数据和客户端远端数据完整性；核对宿主缩短ray及消费者字段，然后处理C04、参与者选择和唯一提交。BBox/OBB的值查询不关闭这些门槛。下一游戏候选须针对离线无法回答的问题，保持有限采集及明确 start/actions/stop 指令。
