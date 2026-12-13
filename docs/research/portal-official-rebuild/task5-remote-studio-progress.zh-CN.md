# Task5：studio VPhysics 与模型缓存借用（2026-12-12）

普通 `SOLID_VPHYSICS=6`、`model.type=3` 的远端查询已接入同步提供者，离线检查通过。完整 Task5 仍在进行；本轮没有部署、游戏启动、注入、commit/push，也没有新游戏采集要求。

## 实现与寿命合同

新增 `PortalStudioCache`，在同线程同步调用内执行 GetRef → AddRef → BeginLock → GetStudioHdr → 查询 → 重查引用/头数据 → EndLock → Release。零售引用计数是有符号16位数，增加前只接受1至32766，防止溢出。头数据缺失、变化、普通拒绝或C++回调异常会清理已知持有；释放至0属于已完成清理的退休，拒绝该结果。重入、错误线程和失效绑定不进入新借用。

原生异常、部分加锁/释放或返回计数异常不能推断所有权。此时停止继续调用缓存，沿既有 Adapter → SAME Source/Owner 传播 restart，不猜测 EndLock/Release，也不重建另一个 owner 绕过故障。动态日志新增 `studioReferenceHeld`、`studioLockHeld`、`studioOwnershipUncertain`：前两项表示已知持有；第三项为true时，前两项的false不证明资源没有被部分取得。

模型引用保护普通模型退休；BeginLock保护帧缓存中的头数据。**它们不是通用互斥锁，也不阻止显式Flush或强制reload。** 仍必须在实际Source、实体和地图的同步借用范围内使用，不能把前后指针相等当成异步寿命保证。GetStudioHdr可能同步加载资源，采样节流不能中断一个阻塞的原生调用。

`ClipTransformedStudio` 保留原model和handle，通过栈上代理只改变碰撞姿态：`sourceToQuery * originalCollisionPose`。完整原ray/hull与32位mask不变，实际裁切、逐凸体contents、Physics2选择和最终材质由原引擎执行。产品没有写原实体、模型、引擎全局或trace，也没有创建新物理模型。

缓存加载后、进入裁切前重查原形状；释放完成后再查形状、模型句柄、表及入口绑定。头数据的contents和完整uint16 surfaceProps在借用内前后核对；真实命中必须匹配原生 `**studio**` 材质和头数据，不能用统一CONTENTS_SOLID或改写trace补齐。查询结果只有在清理和全部核对成功后发布，失败保留调用者输出。

通过代理消费记录区分：头部mask排除、缺失物理资源、已执行但miss、实际命中。普通物理消费一次姿态；Physics2与旧物理比较分支可能消费两次。零次消费不能冒充成功的空场景。custom/root/hitbox及非studio模型保留明确拒绝。

## 源码与零售边界

参考仍为 `c6e36f88f0ce10ee115451060d56d3efe0b46c82`。已核对 `src/datacache/datacache.vpc` 的活动目标，`public/datacache/imdlcache.h` 的活动MDLCache004声明，以及 `datacache/mdlcache.cpp` 的引用计数、GetStudioHdr/GetVCollide、BeginLock/EndLock、Flush和销毁路径。Windows的coarse lock不提供这里需要的保护；不能用X360分支代替。

复用[既有engine分派证据](task5-remote-box-progress.zh-CN.md)及[无模型物理实现](task5-remote-physics-progress.zh-CN.md)。本轮只补缺失的datacache边界；冻结SHA为 `adca3059d214ddddaaf575a38c9035898400a7e28c80718d4b2bbcd5700b8044`。

| 边界 | 已证零售事实 |
|---|---|
| MDLCache004对象 | 工厂返回模块+`3df08`，primary table为+`2ad14`；构造函数和QueryInterface交叉核对 |
| AddRef / Release / GetRef | slots7/8/9，RVA `afb0/d8c0/afd0`；ECX=this、uint16栈句柄、RET4、EAX signed count；计数字段为short |
| GetStudioHdr | slot10，RVA `10070`，uint16句柄、EAX指针、RET4；内部短暂加载锁不代替调用者的整个借用范围 |
| BeginLock / EndLock | slots26/27，RVA `5a40/5a70`，ECX=this、无栈参数，分别调用三个section的帧锁接口 |
| 引擎对应实例 | 原engine全局+`6e0c14`必须对应上述缓存对象；查询前后核对，Start另核对已加载datacache文件SHA |

原始记录位于 [model-cache证据目录](evidence/task5-model-cache-2026-12-12)。[AddRef](evidence/task5-model-cache-2026-12-12/cache-add-ref-abi.json)、[Release](evidence/task5-model-cache-2026-12-12/cache-release-abi.json)、[GetRef](evidence/task5-model-cache-2026-12-12/cache-get-ref-abi.json)、[BeginLock](evidence/task5-model-cache-2026-12-12/cache-begin-lock-abi.json)、[EndLock](evidence/task5-model-cache-2026-12-12/cache-end-lock-abi.json)和[头数据入口](evidence/task5-model-cache-2026-12-12/cache-studio-header-abi.json)可直接复用。REA已关闭，21记录快照保存为 `remote-studio/datacache-analysis-snapshot.json`。

两个“未建立procedure”的失败结果保留；工厂用REA支持的[第一条指令](evidence/task5-model-cache-2026-12-12/cache-factory-instruction0.json)与[返回指令](evidence/task5-model-cache-2026-12-12/cache-factory-instruction1.json)确认。`cache-registration.json`实际是Tier3连接器，`cache-interface-registration-data.json`读到的是代码字节；两者不能当成InterfaceReg结构证据。没有编写替代反汇编器。

## 验证

| 检查 | 结果与边界 |
|---|---|
| 缓存借用 | 20组；计数饱和、顺序、普通拒绝、异常、退休、重入、错线程、头数据/表变化、逐阶段故障 |
| studio适配 | 22组；原ray/mask、姿态、完整材质值、消费次数、缺失资源、模型/handle/pose变化、原生异常、加载及释放期间的变化 |
| 同步提供者 | 50组；含studio成功、身份变化、同Owner故障传播和持有状态诊断 |
| 相关回归 | 无模型物理17、Box26、原生包装24、分析器12通过 |
| 冻结engine + VPhysics | 396次变换与396次独立预变换对照；360命中含144重叠、36 miss；分类与字段差异计数均0，13/13模型释放 |
| 原生字段最大差 | fraction `2.68220901e-7`，position `6.10351562e-5`，normal `3.24845314e-6`，distance `0.000595092773`，left=0；沿用.001/1e-5比较限值 |
| 原生分派补充 | mask排除1、缺失资源拒绝1、真实studio contents回调3；Physics2支持级别及空资源分派6例，Physics2几何为受控转发 |
| Debug x86 | 0错误、0警告；独立测试编译中的既有C4324对齐提示保留 |

原生helper只在自有独立进程中加载冻结engine/vphysics/tier0/vstdlib，没有client/server或游戏进程。其测试全局绑定全部保存并恢复；产品不做这种替换。原生TraceBox及studio材质填写是真实引擎执行，缓存、模型头、实体归属和Physics2几何使用受控夹具。整段trace的测试凸体gameData为0；非零bone contents由真实回调单独验证，尚不是实际游戏骨骼物理模型的完整查询证据。**这不证明实际MDL缓存寿命、Physics2后端算法或运行时开启状态。**

新增API缺失RED、缓存引用检查顺序RED、加载后形状重查RED、所有权诊断RED以及首次缺include构建错误全部保留。后两类顺序问题已由对应回归覆盖；没有删掉失败输入。按当前实施计划内联复核：完整Task5范围、缓存所有权、原生分派、原参数保留、身份变化、输出发布时点和资源清理分别审阅。

## 检查点与下一步

离线 **pe-6B1C467E**，SHA `a09a35f15b517044d1d2416a3e39fb596d1eb432e10a9df92d93bfca41696541`，包 `.superpowers/artifacts/task5-remote-studio/pe-6B1C467E/`；[机器核验](evidence/task5-model-cache-2026-12-12/verification-studio.json)保存源码、原始REA、RED/GREEN、原生输入和旧证据身份。游戏安装版仍是 **pe-6B1B8CFE**，SHA `37befde5a9adb7f118aa871e4e0623fef88a828b7cbbd3ccf863497ad430c055`。

下一步先复用本缓存边界补齐model-backed BBox/OBB的借用与实际元数据校验，再继续brush/BSP、custom/hitbox/root/其他solid类型。客户端出口库存/PVS、缩短ray语义、实际消费者回填、C04、参与者选择与唯一提交仍是完整Task5的必需工作。Task4实际消费者项、历史准备失败及普通穿越/R08也保持开放。只有形成离线无法回答的具体问题后，才制作游戏候选并提供开始/动作/停止指令；不恢复旧广泛采集队列。

后续[模型盒体检查点](task5-model-box-progress.zh-CN.md)已补BBox/OBB缓存范围，并将共同处理移至PortalDynamicModel；本页396+396物理结果经新回归保持。当前离线pe-6B1C4A89，实际游戏缓存寿命与完整Task5仍开放。
