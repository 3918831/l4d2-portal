# Task5：studio 资源失效路径与通知覆盖

日期：2026-12-12。接续[studio 内容快照](task5-studio-contents-progress.zh-CN.md)。本轮查明并复验了真实资源通知的覆盖缺口，确定动态缓存的撤销入口。**不能仅用 MDLCache 通知次数或相同指针作为资源代次。尚未接通资源观察钩子、动态缓存或 movement，完整 Task5 仍开放。**

本轮只新增独立回放程序及证据／文档，产品源码和 DLL 未改。最近离线版仍为 **pe-6B1D2356**，SHA `14fda0258cad0b19f66cf50c8f8da64c17d40071632409696377a75d28539543`；此前 Debug x86 0警告/0错误证据保留，本轮未重复构建。安装版仍为 **pe-6B1B8CFE**。见[本轮核验清单](evidence/task5-brush-2026-12-12/verification-studio-lifecycle.json)。无游戏请求、部署、启动／注入、提交或推送。

## 1. 源码与零售结果

参考快照 `c6e36f88f0ce10ee115451060d56d3efe0b46c82` 不变。实际构建链为 `datacache/datacache.vpc → mdlcache.cpp`、`engine/engine.vpc → engine_inc.vpc → modelloader.cpp/modelinfo.cpp`，客户端 `client_base.vpc` 包含 `c_baseanimating.cpp`。后者的 `cl_ragdoll_reload` 默认0；这是可达源码路径，未声称游戏中已启用。

| 资源路径 | 源码事实与冻结零售边界 | 缓存含义 |
| --- | --- | --- |
| 注册通知 | 活动 `imdlcache.h:181` 返回void，旧注释“返回此前通知”不符；`mdlcache.cpp:1131` 和零售slot5/RVA5980只赋值 `this+44` | 只有一个接收者，没有自动串联；不能假定可以取得旧返回值 |
| 普通碰撞卸载 | `DestroyVCollide:1426` / RVAb000先清loaded位，再通知type2/3，随后减资源引用并清指针 | 通知时指针仍非空，资源还未释放；通知也不等于最后一次共享引用释放 |
| 仅Physics2 Flush | `Flush:1025` 的0x80分支 / slot22/RVAfdb0直接Release、清指针 | 绕过卸载通知；保留的loaded位不能证明仍有资源 |
| 重载 | `ReloadVCollide:1466` / slot48/RVAb120清两种碰撞指针与标志，递归子模型，再调用getter | 清空阶段无通知，也不Release旧资源；源码及目标模块均保留原有泄漏警告 |
| 共享绑定 | `UnserializeVCollide:1239` / RVAe3f0及 `GetVCollideEx:1494` / slot30/RVAea90引用子模型资源 | 父handle绑定新资源不会触发自己的OnDataLoaded |
| header显式Flush | slot22/RVAfdb0、`UncacheData` | 无header卸载通知；锁阻止移除时，model中的缓存handle仍被清空，不能把“仍被锁住”当成绑定未变 |
| header缓存回收 | `HandleCacheNotification:2840 → FreeData:4236` / RVAb530→6560 | AGE、FLUSH、REMOVED走另一种缓存通知，直接释放header，没有IMDLCacheNotify卸载 |

零售Flush重载顺序为 **slot22单handle、slot23全部**，不可按文本声明顺序交换。last Release的RVA d210调用slot22；全部Flush的RVA cad0也逐项调用slot22。缓存客户端是对象 `+0c` 的次级接口，RVAb530接收这个调整后的this；构造器与次级表均已冻结。

`engine/modelloader.cpp:3090–3162` 中原有OnDataLoaded负责模型bounds／flags，不能覆盖后丢弃。加载路径还能在空／失败数据时设置loaded位；“已加载”也不是成功几何回执。异步／队列加载的发布不能默认发生在Owner线程。

两份 Portal 的静态多面体缓存仍按地图与静态prop组织，不提供上述动态资源寿命合同；没有照搬其指针缓存。新[39条二进制证据](evidence/task5-brush-2026-12-12/studio-lifecycle-datacache-evidence.json)及[关闭后的快照](evidence/task5-brush-2026-12-12/studio-lifecycle-datacache-snapshot.json)复用旧23条。新增16条中，3条槽位调查对应其他getter，已保留但不当作失效入口。

## 2. 独立原生回放

[回放程序](../../../tests/PortalStudioLifecycleNativeTests.cpp)执行匹配SHA的真实datacache函数；cache对象、字典、section、通知接收者、引用计数资源payload均为明确夹具。6份512字节header内存使用真实datacache／tier0分配与相应释放路径。没有加载engine/client/server、初始化游戏或安装钩子，也没有辅助程序改写原生全局／单例／原生虚表。原生重载函数自身会更新其一次性警告计数。

20个场景通过，普通与优化构建的原始JSONL逐字节相同：

- 正向卸载覆盖通知有效性、清标志／通知／引用释放顺序，以及共享资源首次与最后一次释放。
- **10个有接收者的场景**发生资源解绑、回收或共享绑定，却没有相应MDL通知；另1个无接收者对照单列。这个计数是本组场景数，不是游戏发生频率。
- header无锁、仍有锁、IGNORELOCK，以及AGE／FLUSH／REMOVED分别覆盖。仍有锁的场景只解绑缓存handle，section内存尚在，随后显式清理；没有误记成当场释放。
- 每次完整运行6份header分配／退役路径闭合；没有使用堆泄漏检测器，不能外推为实际游戏资源无泄漏。Physics2引用计数payload是夹具，不是实际Physics2碰撞后端。

“所有相关资源变化都有通知”的反向假设在同样20个输入后明确失败，保留其exe、源码、输入和原始输出；这是被否定的设计假设，不是产品测试失败。[分析结果](evidence/task5-brush-2026-12-12/studio-lifecycle-native-analysis.json)按每个调用的事件增量核对，不累加共享序列中重复保存的旧事件。

最初两次运行停在测试程序错误要求未使用的vstdlib必须加载，未执行资源操作。诊断确认datacache和tier0路径正确，vstdlib未加载；最终保留所用模块路径检查，并在vstdlib存在时检查其路径。原始失败完整保留，没有放宽实际调用边界。正常回放中的 `ReloadVCollide invoked and will leak memory` 来自原生函数；夹具资源均为自有存储，不把这条警告扩展成游戏已发生的泄漏。

## 3. 同一 Source／Owner 的接入决定

当前 `PortalProductionEnvironment` 已持有唯一Owner及BSP缓存；`PortalParticipantProbe::Frame` 在实际命令范围外做有限准备，并复用采样预算。`PortalStudioCache::WithContents` 与 `PortalStaticNative::CopyInputs` 能提供同步复制值，但尚无完整资源代次保证。

下一段按以下顺序实现，目标不变：

1. 为真实变化入口建立撤销与进行中标记，明确覆盖注册、Flush／Reload、header丢弃、共享绑定、加载发布和last Release。需要支持嵌套与异线程通知，保留原生调用；覆盖尚不完整时不能发出可用凭证。仅安装OnDataLoaded／OnDataUnloaded不足。
2. 将撤销送到**同一 Source／Owner**。异线程入口只通知失效，不在错误线程释放Owner；帧间准备和发布前检查资源、地图、实体完整身份及原输入。保留已有retire／poison合同，不增加第二个Owner。
3. 在同一次受控借用内组合实际GetVCollide、几何／gameData复制及studio内容解析；先保存输入，帧间准备不可变值，清理后再次核对才发布。查询只查已准备值／登记缺项，避免逐条movement trace重新提取模型。
4. 无模型PhysicsObject的Set／Swap／Destroy仍是独立失效域，不能拿MDL通知代替。资源寿命与实际几何对应闭合后，再接动态tiny和外层Clip归属。

本轮明确放弃“只接通知计数即可缓存”的捷径，代价是需要覆盖更多撤销入口，并评估保守失效的准备开销。没有降低动态阻挡要求，也没有开放尚不可靠的tiny产品路径。

真实游戏几何／寿命、异步发布、实际Physics2、custom／hitbox／其他阻挡类型、client出口／PVS、缩短ray与实际消费者、C04、参与者选择和唯一提交仍开放；Task4消费者、历史准备失败及正式穿越／R08亦未关闭。当前无需进游戏。

后续见[studio 资源撤销与清理后检查](task5-studio-revocation-progress.zh-CN.md)。默认不报告实际观察覆盖，原有 20 个对照的结论和证据范围不变。
