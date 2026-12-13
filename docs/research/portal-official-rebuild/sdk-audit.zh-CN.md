# Portal 路径的 SDK 审计

2026-12-06。范围是[源码引导合同](source-guided-contracts.zh-CN.md)实际需要的边界，不是全仓库 SDK 换版。参考身份、活跃 VPC 与目标模块见该文及[基线](source-guided-baseline.zh-CN.md)。状态分为“已确认错误”“差异待证”“已验证保留”；已验证只指所列字段/调用范围。

## 1. 审计表

| 项目 / 当前消费者 | 状态、证据与处理 | 对后续实现的边界 |
| --- | --- | --- |
| `IEngineTrace::GetBrushInfo`，`SDK/L4D2/Interfaces/EngineTrace.h:208` | **已确认错误**：旧声明返回 int；`Hooks/EngineTrace/EngineTraceBspProbe.h` 与 `EngineTrace.cpp` 已用 bool/AL adapter。目标证据见[能力矩阵 C01](l4d2-capability-matrix.zh-CN.md)和[ABI 经验](../../portal-bsp-phase1-stage-retrospective.zh-CN.md)；`L/engine/enginetrace.cpp:755–804`、公共声明:187 同为 bool。Task 2 只将 int 改为 bool。 | 不改槽位、可见性、planes 的 opaque 类型或已有正确 adapter；声明修正不证明可直接传源版 CUtlVector。 |
| `GetBrushesInAABB`，EngineTrace.h:203 | **差异待证，隔离**：本 SDK 为 CBrushQuery& 加 cmodelIndex，新源码为 CUtlVector<int>*。全仓当前没有该 SDK 方法的调用者。历史版本化只读枚举/快照证据不等于此虚声明全部参数均已证明。 | 不为对齐参考而换签名，不新增依赖；新提取器若需要它，先核实实际目标对象/ABI/容器所有权。暂不阻塞已有正确 brush 读取与纯值算法。 |
| `GetCollidableFromDisplacementsInAABB`，EngineTrace.h:204 | **静态入口已核对，暂不接入**：2026-12-07 REA 确认冻结 server vtable slot15 / RVA `0x178980`，两个栈参数、EAX 模型返回、RET 8。见[专门报告](source-guided-static-geometry.zh-CN.md)。 | 原声明不需仅因反编译猜成 void 而修改。目标确实只加入有顶点落入盒内的三角形，存在覆盖限制；空返回有多种原因，部分错误分支未释放 soup。尚不能设完整 displacement 覆盖位。 |
| StaticPropMgr / modelinfo / convex 提取依赖 | **新增受控 adapter 已实现**：已核实 prop 数组/子对象/变换、modelinfo slot 5/7/8/10、VCollide 头与 VPhysics slot 30/55；采用值复制枚举，避免宿主输出容器。原生 polyhedron 分配/析构回放通过。见[续作边界](task4-static-calibration-progress.zh-CN.md)。 | 只在 frozen SHA、对象/槽位检查及预算内采集；prop contents/surface 和当前域 metadata 仍未知，不能发布完整查询。SDK 虚声明不批量改写，不混用域对象，不用 CRT 释放宿主临时对象。 |
| Ray/trace，EngineTrace.h、PortalQueryComparisonPolicy.h | **已验证保留**：本项目含 axis 指针；已证 x86 Ray 80 字节/16 对齐、trace 84 字节。comparison adapter 有静态断言和真实冻结模块使用。 | 不把旧参考树无 axis 的 Ray 或源版字段布局整块覆盖。保留 trace 元数据及对象身份，不能只搬 fraction/normal。 |
| EngineTrace TraceRay / list、PointContents、leaf | **已验证保留，限已用入口**：当前 `Entry.cpp:324` 绑定 client003；slot5/8 的冻结 REA 与运行链已有证据，见 C03/外层消费者。 | 区分客户端接口对象与服务端实例；入口空间缓存列表不能直接拿来查出口空间。未用虚方法不因同类已验证而全部通过。 |
| `PortalGroupNative.cpp` / IPhysicsCollision | **已验证保留**：目标 slot8/14/16/37、版本和模型表示在[官方分组报告](c02-official-groups.zh-CN.md)及[查询验证](c02-local-query-validation.zh-CN.md)已证；polyhedron 布局有断言。 | 保留 adapter，禁止根据 `Vphysics.h` 或源头文件重载声明顺序重排槽位。真实准备失败仍独立待解。 |
| `PortalPhysicsProbeABI/Bindings` 六参数 solver | **已验证保留**：六参数、原样转发、controller 子对象/对象字段有冻结证据；新源码补充末两参 cache 语义。 | cache 字段布局/新 getter 与 setter 均**差异待证**；继续 opaque。未证明的接触刷新与模型引用寿命不能变成可调用 API。 |
| CMoveData / GameMovement | **已验证保留，限实际读取和入口**：原生 command→ProcessMovement→BBox/slot8 已实测；move.oldButtons offset0x28 在 probe 断言，速度/origin 使用有日志回证。新源 `igamemovement.h:38–85` 支持语义。 | 不按源类大小新增指针算术；辅助 hull、其他玩家、特殊状态需本次 scope 身份。现有 SDK 的未用 virtual 不是已验证全集。 |
| Position/Ground/SolidMask consumer adapter | **已验证保留**：`PortalConsumerProbeAbi.h` 保存 Position 隐藏 handle 返回缓冲、Ground cdecl 全 Word 参数、mask 两参数；[REA/候选报告](c02-consumer-readonly-candidate.zh-CN.md)及现有 x86 harness。 | 不把源 C++ 签名直译成裸指针调用；完整原参数原样转发一次。行为判据须保留客户端/服务端差异。 |
| Prediction、fall、eye 与命令提交 | **已验证保留，限既有资产**：`Entry.cpp:312`、`PortalNativeFallProbe` 的身份发现和 `PortalFallWrite` 的通知/读回、第 27—29 轮证据；现有 Prediction 状态读取。 | 保留 signed fall 和 ResetLatched；尚未证明的 history 字段和任意移植偏移**隔离**。新提交时机另验。 |
| EntityList / ServerTools / 实体身份 | **已验证保留，限已有调用**：Portal 使用 GetClientEntity、GetIServerEntity、CreateEntityByName、DispatchSpawn、GetPlayerPosition/IsInNoClip；原生对象继续归引擎。 | 不缓存跨 map/serial 的裸指针；未用 static prop/VCollide/transmit/clone 接口**差异待证**，必须在相应产品接入前补证。 |
| RenderView / MaterialSystem / ModelInfo / ModelRender / CViewSetup | **已验证保留，限现有 renderer**：现有递归视图、RT、clip、模型名称及渲染 Hook 已用；新源码明确客户端视图与服务端 PVS 不同。 | 暂不换头文件。ghost 裁切消费者、远端实体数据可得性和 worldweapon 新路径仍需对应证据，不宣称全部渲染 SDK 已审计。 |
| `IVModelRender::DrawModelSetup` / DrawModelExecute 骨骼观测 | **已确认错误并修正**：原 setup 声明多一个 custom-bone 参数。冻结 `VEngineModel016` vtable `0x373864` slot18 `0xda040` 读三个栈参数、`RET 0xc`；与新树 `engine/l_studio.cpp:2788` 一致，已删除多余声明参数。slot19 `0xe0600` 的既有 Execute 三参数合同保留。证据见 [render-boundaries](evidence/task4-static-metadata/render-boundaries.json)。 | 未增加 Setup 调用。只在现有 Execute 回调内读取 state header、model matrix、第三参数骨骼矩阵；count `header+0x9c`、每骨骼 48 字节已证。只支持已匹配的单骨骼门模型，观测不认证实际孔径。 |
| prop studio 属性与 hit 身份 | **新增已证值适配器**：modelinfo slot30 `0x1b0360`、contents `+0x14c`、surface lookup `+0x18c` 低16位，以及两域 `SetTraceEntity` 的 world/index+1 规则。见[元数据报告](task4-static-metadata.zh-CN.md)。 | 游戏实采值待下一候选；当前域 world 绑定/表面字符串物化和完整查询未接线。旧 schema2 中的 contents=0/metadataComplete=false 仍是未知。 |

`src/SDK/SDK.cpp` 不是接口注册入口；新增依赖必须同时核对 `src/Entry/Entry.cpp` 的真实初始化、调用者与卸载。当前 `src/SDK/L4D2/Interfaces/EngineTrace.h` 含旧编码注释，单词级修改需保留原始字节，避免无关编码重写。

## 2. 本次修正与验证记录

Task 1/2 已完成本阶段的依赖分类与必要修正：`GetBrushInfo` 返回改为 bool，保留原文件注释编码、原槽位和正确 adapter。EngineTrace BSP probe、group geometry、group preparation failure 三个 x86 runner 均 exit 0；隔离输出的 Debug x86 solution Rebuild exit 0。构建仍有五处既有 C4355 警告，准备测试有既有对齐填充 C4324 警告。未新增 native 调用，因此未重新运行原生 DLL harness；不部署、不启动游戏。验证身份见 [执行回执](evidence/source-guided-2026-12-06/verification.json)。声明纠正未添加检查源码字符串的镜像测试。

后续 native 接入前单独解决的清单：完整静态模型提取；远端实体 full-hull/身份/响应；物理代理 cache/接触刷新；服务端可见性；实际模型裁切消费者；新 Hook 卸载。缺口只阻止依赖该边界的调用，不停止独立纯值实现。

## 3. Task 4 生产候选新增边界（2026-12-09）

冻结对象、REA 与源路径集中在[生产进度](task4-production-progress.zh-CN.md)，不整体替换 SDK。

| 边界 | 结论与使用 |
| --- | --- |
| VPhysicsCollision007 slot10–13 polysoup | **已证新增 adapter**：RVA `83a00/843d0/827c0/83a20`，Create/Destroy/AddTriangle/Convert(false)；明确 RET 0/4/14h/8，model vtable `15eee0`。`+1a` ushort 接收数量防 silent rejection。冻结 native 的 6 直接+2 owner 查询、3/3 释放通过；原四槽 convex adapter 保留。 |
| VBaseFileSystem012 | **已证新增只读 adapter，游戏首次调用待验**：secondary this=完整对象+4；vtable `47dfc`，Read/Open/Close/Size(handle) 槽 `0/2/3/7`，RVA `1a30/1a00/2ae0/2de0`。槽 6 是 Size(filename,pathID)，不可照源码顺序调用。GAME 路径 SHA 检查四个指定模型资源，最大 4 MiB，不暴露任意文件写入。 |
| Draw studio checksum | **已证有界字段读取，游戏值待验**：datacache `1000b5d0` 把 VVD checksum 与 studio header `+8` 对比。结合新 FILE SHA 和现有已证单骨骼矩阵，核对加载模型与保留的 Crowbar checksum。没有增加 MDLCache 原生方法调用或新二进制解析器。 |
| 旋转 full-hull miss | **宿主行为差异，非 SDK 签名错误**：独立实参重放+REA 定位 solver 上限路径。保持 slot37 和原 full hull，以封存后的静态模型预变换适配；旧原生失败记录与保守拒绝保留。 |

新增边界不提升 C04；filesystem 与 live profile 的成功必须由新候选日志确认。旧“native owner 仅 convex”的文字属于 2026-12-08 切片，当前已支持非空三角网格，但全 BSP 深层 terrain 占位与动态实体仍有独立合同。

**同日实采更新：** [pe-6B183DC3 的两次日志](task4-production-capture-analysis.zh-CN.md)均完成四个 GAME 文件 SHA 校验和两色 studio checksum/单骨骼观察，补上表中 filesystem 与 draw 字段的实际运行证据。生产库存仍提前退出，未执行本轮模型构造或查询；不扩大为其余 ABI、静态 scene、校准事件关联或 C04 通过。诊断候选只补记录，未增加 native 接口。

## 4. Task 4 表面属性合同修正（2026-12-09）

**已确认错误并修正的是新 adapter 的值验证，不是 SDK 布局：** brush signed-short `surfaceProps=-1` 被 `PortalBrushMetadata` / `PortalStaticQuery` 错误拒绝。冻结 engine loader 保留 GetSurfaceIndex 返回低16位；冻结 VPhysicsSurfaceProps001 的 factory/ctor/vtable 与槽3/4/5 已核实，缺名返回 -1，数据/物理属性消费回退默认项。实现保留 `0xffff` 到 trace，不新增这些 native 方法调用，其他负位值及独立 prop/terrain 检查保持。完整地址/证据与行为测试见[本次分析](task4-production-surface-analysis.zh-CN.md)。旧失败 brush 的实际原值尚待新候选确认；不把静态修正当作完整生产运行通过。

## 5. Task 4 宿主 trace 值合同（2026-12-09）

本轮无新增或变更原生ABI。既有84-byte Trace、20-byte cplane、slot37及reader保持；修正位于自有结果层：静止Brush空表面/left1，唯一源面normal/distance与type/signbits。依据活跃engine源码和EAB原始trace，分类算法来自vbsp PlaneTypeForNormal；非轴向仅源码/离线支持，不声称所有零售场景等价。地形oracle复用原始TraceRay与同一owner，不引入新slot。见[证据和限制](task4-production-runtime-analysis.zh-CN.md)。

## 2026-12-09：地形 trace flags 语义修正

**已确认错误并修正值生产者，保留原读取 ABI。** `CDispCollTri+6` 是 sign/type/flags 打包 ushort，trace disp 为 `(raw>>6)&31`。SURFPROP2 也使用解码后的 bit4，不能直接测试 packed bit4。源码 `dispcoll_common.h/.cpp` 与冻结 engine REA `0x10163dd1..ddd`、wrapper `0x10154580` 一致；[证据和实采](task4-terrain-calibration-analysis.zh-CN.md)。raw1513继续作为原始记录，发布为23。没有变更 triangle/trace 布局、虚表或原生 adapter。

接触 distance 由接触附近唯一源支持平面产生，原生 fraction/end/normal 保持。静止 terrain 非零hull空表面/disp0/left0独立于brush left1；点Stab不放宽。renderer只复用既有DrawModelExecute header+8 checksum边界和共享值，未新增宿主调用/偏移。

## 2026-12-11：Task5 完整实体身份的已核验 reader

分类：**保留现有 SDK/调用边界，新增经冻结证据约束的只读 adapter**。`PortalNativeEntityIdentity` 不调用猜测函数、不更换通用 entity 头。源码 GetRefEHandle 返回完整 `m_RefEHandle`（server/baseentity.h:2944，client/c_baseentity.cpp:1375）；零售 ABI 分别以 REA 认证：server slot2→RVA2c070→this+3a0，client 主表105b6494 slot2→RVA42110→this+178。

[服务端](evidence/task5-query-entry-2026-12-11/server-handle-rea.json)、[客户端](evidence/task5-query-entry-2026-12-11/client-handle-rea.json)保存 SHA、原读取与叶函数指令。运行要求共享 hook 安装验证模块 SHA/接口/入口，reader 再验证实体主表 slot2、两次 handle 和重读 vptr；保留完整 serial，失败拒绝身份，零 handle 本身不是错误。native world binding 必须在当前域独立获得，不能由这个字段 reader 推定实体仍存活或支持动态碰撞。首次实际游戏调用仍待[候选](task5-participant-candidate.zh-CN.md)验证。

2026-12-11实采补充：两个入口均成功建立实际server/client完整handle和本域world绑定，148条同步观测中的缓冲区保持成立；仅证明本次路径，实体换代等其他边界仍按原合同。采集减峰没有新增ABI或修改SDK声明，见[实采分析](task5-participant-capture-analysis.zh-CN.md)。

## 2026-12-11：Task5动态枚举与clip边界

分类：**新增目标证据；现有SDK声明保留；native提供者待实现。** [边界表与原始REA](task5-dynamic-query-progress.zh-CN.md)固定engine两域slot4 ClipRayToCollideable（四参数，ret10h）、slot10 Box枚举与slot11 Ray枚举（各三参数，ret0ch）。MSVC重载虚方法的槽不能按头文件声明行序推断，当前SDK不据此调换重载声明。Client/Server solid partition mask分别4/1，slot12 GetCollideable的实体解析路径不同，不能无条件把client IHandleEntity当成client base entity。

ICollideable里本次分派实际使用的slot及BBox/OBB行为见该证据；native类型包装必须继续按其实际分支验证。新CenterBox只做值几何等价转换，未新增游戏调用；不凭源码类型或离线19组测试宣称完整ICollideable ABI/运行态已经通过。

## Task5原生包装与完整身份（2026-12-11）

分类：**已证边界的独立适配；不全量替换SDK。** [映射与检查](task5-dynamic-native-progress.zh-CN.md)记录PortalDynamicNative的14组受控x86验证和两域实体列表的21组只读检查。Client接口slot2 RVA0bb4c0与Server g_pEntityList/最终表分别认证，不复用布局。IServerTools因IBaseInterface析构占slot0，GetIServerEntity实际在slot1；该方法的网络serial掩码桥不能代替完整服务端身份。现有SDK声明未因本次调查改动。

模块SHA仍由使用方先认证；列表/表项/对象handle重读不代替owner线程与地图寿命。新API暂未由游戏Hook调用；原生fault向Source/Owner传播、真实filter与类型Backend属于下一单元，不能由mock通过宣称运行态认证。保存所有未识别procedure/符号与MCP预算错误及官方恢复结果，复用关闭快照，不重做全库分析。

后续[filter包装](task5-dynamic-provider-progress.zh-CN.md)复用既有engine TraceRay完整REA：ITraceFilter slot0 bool(entity,mask)、slot1 enum()；不加析构槽。原生包装现24组通过，原对象/mask/空filter默认与失效/异常合同已落实，尚未连接游戏caller。GetCollideable的旧伪代码出现void推断，新增可调用slot12封装前仍需明确ABI；不能只因地址已知就猜返回/隐藏参数。

2026-12-12接线补充：已复用完整实体lookup与实体slot3的既证leaf（client194d0/+21c、server2bff0/+180），同步读取内嵌collideable后交给已证engine slot4；没有新增模糊ABI的slot12调用，也没有把client property偏移当server证据。静态prop重取复用Task4布局，原生故障传播同一个Source/Owner。远端ICollideable getters/分派仍须按类型补齐。宿主EntitiesOnly静态prop排除依据已有TraceRay完整REA确认，值层已修正。

## 2026-12-12：远端普通BBox边界

[当前实现和原始证据](task5-remote-box-progress.zh-CN.md)补齐ICollideable引用返回slot1/2/8/9与handle slot0；模型/solid/flags继续复用7/11/12。代理自己的TestCollision slot4已由既有完整Clip汇编证实，不转发原实体custom回调。新读取仍是同步借用，前后核验。冻结native OBB存在容差/近退化轴差异，保留失败证据；采用值SAT与宿主BBox字段合同，不修改SDK类布局或全局引擎。普通BBox以外的接口仍逐项验证，20/41组与隔离原生对照不代替游戏实体认证。

## 2026-12-12续作：OBB与VPhysics分派

OBB实现直接复用已证slot9，读取原碰撞角度并组合姿态，前后重读；没有新增SDK布局或函数地址。盒体26/提供者44、810变换/810零容差原生对照通过，原BBox回归保留。具体范围见[更新报告](task5-remote-box-progress.zh-CN.md)。

分类：**VPhysics新增目标证据，适配尚未实现。** 同一冻结engine的RVA178d70由完整汇编确认五参数、AL返回是否执行查询和ret14h，修正伪代码void推断；无模型路径collideable slot18和physics slot74均无栈参数、EAX指针返回。studio MDLCache slot12(handle)与Physics2 slot13(handle,true)、支持级别slot23(0)及物理接口slot36/32均在调用点观察，不能据此跳过接口对象/目标/缓存寿命核验。原逐凸体contents与Physics2整模型contents不同，不能用统一contents替换。表/回调/错误及官方逐指令恢复证据保存在同报告；未增加游戏调用，未全量替换SDK，未证明运行时Physics2开启。

后续[无模型物理适配](task5-remote-physics-progress.zh-CN.md)已使用这些已证slot18/74边界，重复核验原对象/表/形状，借用仅持续当前查询；17组受控ABI/寿命、47组提供者与396+396原生对照通过。产品仍通过原engine Clip分派，不直接调用新映射的内部五参数函数，不改SDK布局或原生全局。模型缓存/Physics2/brush分支仍未接入，原生helper里的getter和实体归属是替身，不能标注实际PhysicsObject认证。

## 2026-12-12 studio缓存适配

分类：**已证边界的限定适配，实际游戏寿命待验**。新增PortalStudioCache，不替换整套SDK声明。冻结datacache singleton+3df08、primary table+2ad14，slots7/8/9/10/26/27分别为AddRef/Release/GetRef/GetStudioHdr/BeginLock/EndLock；RVAs afb0/d8c0/afd0/10070/5a40/5a70。引用字段signed16，句柄uint16；加引用前检查上限。帧锁与模型引用分开持有，显式Flush/reload不在保护范围，partial native failure不能猜清理。

[实现与新REA](task5-remote-studio-progress.zh-CN.md)记录普通studio solid6、保留原engine metadata/Physics2分派、20缓存/22适配/50提供者及396+396原生对照。实际MDL缓存/非零bone完整trace/Physics2算法未实采；model-backed BBox/OBB、BSP和其他类型仍需后续适配。产品无native-global替换，helper的受控绑定只存在于自有进程。

2026-12-12补充：[model-backed BBox/OBB](task5-model-box-progress.zh-CN.md)复用上述uint16 studio句柄及缓存范围，无新ABI。PortalDynamicModel统一绑定/metadata/寿命，盒体几何与solid6消费规则各自保留；486+486原生模型对照与396+396物理回归通过，实际缓存寿命仍待验。

## 2026-12-12 BSP地图资源边界

分类：**新增限定读取事实，适配尚未实现**。[BSP调查](task5-remote-brush-progress.zh-CN.md)冻结collideable slot6的ECX/noargs/EAX返回、cmodel stride0x38/headnode+0x24/VCollide+0x28、原index-1及Physics2 index-2/stride0x44。严格区分canonical与validated count，不能把错误路径作为范围检查。旧40字节cmodel最小读取仍适用于旧字段，不以此扩大物理区读取或全量替换SDK。已证BSP变换只旋转射线、不一般性保留世界轴hull形状；后续资源/执行适配不得默默回退。新增12条REA和闭合69条快照，未新增原生调用或游戏验证。

后续[普通brush solid6 hull实现](task5-remote-brush-implementation.zh-CN.md)已将分类推进为“已证边界的限定适配，实际地图寿命待验”。PortalBrushResource单独读取完整0x38记录和不透明0x44 Physics2条目，不改变旧40字节最小布局。PortalDynamicBrush通过已证engine+178d70五参数/AL执行凭据完成查询，前后核对接口、地图资源与原形状；getter后再核对接口内存。原生异常交由最外层Clip捕获，禁止部分trace写入后继续归属。资源15/适配19/提供者58及468+468原生对照通过，无新REA或SDK猜测；真正Physics2几何、混合contents整次trace和实际地图寿命仍未验证。

2026-12-12 [BSP点适配](task5-bsp-point-progress.zh-CN.md)复用已证1777c0四参数/AL/ret10h，以及7表/headnode/surface的既有布局；未猜新的SDK槽。node validated=canonical+6、surface validated=count+1，BSP资源与VCollide独立。root world-axis不被BSP点体消费，代理去掉该无用标记；不宣称完整root getter/层级碰撞认证。原生plane distance/type/signbits保持模型空间约定；通过共同空间转换作几何对照。点16/资源24/提供者63及1,344组原生通过，实际游戏地图寿命仍待验；微小非零point-flagged box明确拒绝，等待完整BSP hull。

## 2026-12-12 BSP叶布局补核

分类：**已证只读字段，未新增native调用**。[子模型快照](task5-bsp-model-snapshot-progress.zh-CN.md)新增REA150410→14dfe0→14de60，核对cleaf stride16、contents+0、brush范围ushort+8/+10、displacement范围ushort+12/+14。沿用7表和headnode现有reader，无全量SDK替换。只读值准备33组通过；真实地图卸载/查询、root getter与完整hull仍不以此放行。72条engine快照闭合。


## 2026-12-12 完整凸体值核与原生控制

分类：**纯值新增实现，既有 ABI 保留**。[完整凸体核](task5-convex-sweep-progress.zh-CN.md)不新增 SDK/native 边界。复用 outer Clip/BSP 的204个控制确认区间与所列 trace 字段，13个控制确认顺序/mask/叶规则。cboxbrush_t 的 VectorAligned 要求在隔离 helper 内也必须遵守：旧未对齐字节数组在首个原生 box 用例触发 sticky fault；仅测试 buffer 改为 alignas(16) 后通过，产品 reader 的 memcpy 不需要伪造对齐类。保留失败和原 guard，不认作游戏缺陷。

微小非零 extents 的 swept general brush 在原生 point 分支丢失体积，而 unswept/box 保留；这属于已观测的分派差异，完整盒体适配尚待接入。没有修改 root getter、实际 custom/hitbox 或消费者接口。


## 2026-12-12 BSP值查询与点容差修正

分类：**新增纯值实现，未增加native边界**。[BSP Query](task5-bsp-query-progress.zh-CN.md)沿用已有快照和冻结outer Clip作隔离对照；367例通过。原48个旋转点控制暴露附加bevel轴的容差/法线偏差，按源码IS_POINT规则只对严格零体积使用真实面，非零extent不因point flag降维。没有修改目标地址或SDK槽。共同空间planeMeta和生成面first-saved-face材质均为显式适配字段，不冒充模型空间原生元数据。真正的Owner/cache/归属/寿命与root getter等仍独立开放。

2026-12-12缓存/归属续作：[同Owner准备缓存与原生外层接线](task5-bsp-owner-progress.zh-CN.md)已完成非root solid1 hull/tiny的离线接线；原生实体由外层调用归属，生成面标记随最终命中保留。地图载荷不变是寿命前提，未认证并发卸载或实际游戏寿命。root/其他类型/实际消费者/C04及完整Task5仍开放。

## 2026-12-12：root 坐标框架续作

[root BBox/OBB 与 BSP hull](task5-root-frame-progress.zh-CN.md)复用已证 outer Clip slot17（ECX、无栈参数、EAX 可空矩阵）及 BSP150690。仅 BBox 非 isRay 借用/比较 root 矩阵；父级平移抵消，完整查询 hull 保留，`rootBBoxValue` 明示与 raw native co-rotated hull 的适配差异。原生 tiny 点分流、40 条 root hull 差异单列保存，不能算相等。root BSP hull/tiny 使用同一缓存/Owner；root solid6 物理 hull 仍未开放。源码、540 组几何/72 组直接 BSP/972 组同算法传递的具体范围见进度文档；当前没有游戏寿命或 C04/完整 Task5 认证。


## 2026-12-12 root VPhysics 与非零点分流补证

[最新证据](task5-root-physical-progress.zh-CN.md)补齐缺失物理后端：冻结 Legacy slot36→a9530、Physics2 slot32→a7d30 均不消费 Ray+40h；isRay 会抹去支持盒体 extents/radius。新增7条REA而非从源接口猜 ABI，原有 engine178d70/outerClip/cache/shape适配器保留。普通 root no-model/studio/brush 开放，无新增产品原生边界。

非零 tiny 强制 hull 实验独立几何字段不符，不能算“已验证适配器”；产品现明确拒绝，不修改SDK Ray布局、原输入或容差。后续复用已有 `PortalStaticNative::Extractor` slots30/55和宿主poly分配/析构证据，单独证明动态shape寿命、内容/材质与完整值几何。`ICollisionQuery`源码声明不是新增ABI授权。详细失败、源码快照及验证界限见上述报告。


## 2026-12-12 复制凸体与共享微小体积保护

[本轮报告](task5-physical-value-progress.zh-CN.md)复用已有 slots30/55/独立 poly 析构证据，无新增 REA 或原生接口。复制顶点可供值凸包准备，不自动提供 native 面/contents/material 对应，也不证明 Physics2 可提取。原 G::Make 和既有 BSP 核不改，两个新增 cpp 单独启用严格浮点，SDK ABI 不变。

同一后端的静态/生成模型入口也发现非零 isRay 丢体积风险，现与动态入口共用判定，明确 VolumeUnavailable；完整静态 tiny 缺口必须补齐，不能靠已有动态/BSP 部分通过来绕过。详细 RED、独立值对照、浮点和缓存边界见报告。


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

## 2026-12-12：缓存生命周期与通知ABI

[本轮报告](task5-studio-lifecycle-progress.zh-CN.md)确认通知覆盖不足，不能把OnDataLoaded/OnDataUnloaded计数作为完整资源代次。活动SetCacheNotify为void，零售slot5仅替换单接收者；Flush重载为slot22(handle)/23(all)，cache-client通知使用this+0c。保留既有已证适配器，本轮没有修改SDK或产品源码。

Destroy先清loaded位再通知；Physics2-only Flush、header回收/解绑、Reload和共享绑定各有通知缺口。后续须在实际变化入口撤销，在同一Source/Owner帧间准备和持久化后、清理之后重新检查；不能覆盖原引擎接收者的bounds/flags职责。20场景/O2与39条冻结证据只证明这些受控路径，尚无实际游戏寿命、异步覆盖或完整动态缓存证据。

### 2026-12-12 studio 资源凭证

[studio 资源撤销与清理后检查](task5-studio-revocation-progress.zh-CN.md)保留之前核实的缓存边界和 39 条证据。没有 SDK 声明或原生 ABI 变更。观察状态只管理值的发布资格，尚无原生写入覆盖或并发资源锁的证据。

### 2026-12-12 Legacy studio 首个碰撞体

[动态模型几何与极小盒体查询](task5-studio-geometry-progress.zh-CN.md)沿用已验证的 MDLCache004 槽 12、30 和 VPhysics 输入边界，核对 getter 与活动接口一致。低 15 位表示数量，最高位是打包标记。仅对获准的 Legacy 路径读取首体。已有适配器保留，未改写通用 SDK 声明。真实写入覆盖、借用排他性和 Physics2 几何仍缺证据。

### 2026-12-12 PC 模型缓存锁与碰撞后端

[动态模型的读取保护、后端选择与失效处理](task5-studio-writers-progress.zh-CN.md)核对了 MDLCache004 槽 13、29、34、35、39、43、46 和 47。目标 PC 的两个粗锁函数直接返回，帧锁只覆盖相关缓存区的持有关系。Physics2 的服务、资源和最终分派单独核实。保留既有接口适配器，通用 SDK 声明没有变化。

### 2026-12-12 模型缓存引用的对象身份

[动态模型读写保护与旧实机查询回放](task5-studio-access-progress.zh-CN.md)复用 PC 缓存槽 7、8、9 和 30 的已核实字典选择。计数使用带符号短整数。字典本身可以扩容搬移，清理时必须确认仍是原数据对象。地址重用与异步变更仍需要真实宿主同步。未改动 SDK 接口声明。

### 2026-12-12 普通与列表射线

[普通盒体、列表回退与实体射线](task5-entity-ray-progress.zh-CN.md)复用已冻结槽 5、8。普通查询为 enginetrace.cpp 2292 的 TraceRay。2132 开始的 TraceRay_Physics2 另行处理。内部缩短位移不重算 swept，禁止以重新初始化射线代替原始字节，也不放宽外部校验。

### 2026-12-12 双域成员与句柄

[客户端出口实体与可见性](task5-client-inventory-progress.zh-CN.md)复用已核实的两域完整身份解析、枚举与碰撞槽。新增适配器分区标记与绑定代次，不改原生函数签名。12 位索引、20 位服务端序号与网络 10 位序号分开，旧记录只支持两对样例。发送、创建与活动集合的目标程序入口尚未接入。

### 2026-12-12 本地交付路径

[本地交付路径和客户端更新](task5-client-delivery-progress.zh-CN.md)复核 ServerGameClients003 的人数限制、引擎的普通收包阶段和休眠检查。新增接收器只处理值，原生入口和 SDK 声明保持不变。客户端缓存的有效读取时机仍需独立核实。

### 2026-12-13 网络对象和缓存

[接收帧与客户端网络清单](task5-client-population-progress.zh-CN.md)核实网络接口前三槽。已修正 IClientNetworkable 槽 0 的错误 Release 声明，现返回 IClientUnknown*。原槽 1、2 和缓存的 8 字节布局保留，校验网络对象偏移 0、休眠字偏移 6。完整句柄读取可要求与刚验证过的方法属于同一主表。尚无实际游戏调用方。

### 2026-12-13 服务端快照身份

[本地服务端快照与收发配对](task5-local-snapshot-progress.zh-CN.md)复核服务端句柄设置与读取。网络序列只有 10 位。新增按网络槽查询复用原服务端列表和完整身份校验，保留 20 位序列号，核对 edict 所属对象及服务端类编号。没有新增对未核实原生函数的调用。

### 2026-12-13 客户端登记与延迟删除

[客户端实体登记、延迟删除与休眠](task5-client-lifetime-progress.zh-CN.md)复核主表与接口子对象、回调先后及实体基类布局。主表两个入口处理列表增删，实体 slot 7 在已核实的实现返回原对象。读取 EFL_KILLME 前检查该实现。删除时单独核对已清空的字段，通用完整句柄读取仍然拒绝非法句柄。没有增添原生调用或替换 SDK 声明。

### 2026-12-13 主客户端与接收槽

[本地接收方、重连与首帧](task5-local-route-progress.zh-CN.md)核实主客户端对象与消息处理子对象之间的偏移、分屏槽、玩家槽、服务器计数和接收帧号。读取主客户端时核对两个目标表及方法位置。现有接口签名未变，未增加游戏内原生调用。

### 2026-12-13 本地实体更新的读取位置

[本地实体提交与独立接收](task5-local-submission-progress.zh-CN.md)核对当前目标的处理对象、读取方法表、解码字段与两个读取器。按当前目标的字段位置读取受控内存，另查已缓存正文位与缓冲末端标记。参考接口声明无法单独确定方法顺序。未新增原生调用或改写公共接口。

### 2026-12-13 客户端删除队列

[待删除实体与已发布清单撤销](task5-client-removal-progress.zh-CN.md)核对主列表与 VClientEntityList003 的相对位置、删除队列的数据位置、容量、成员数量和嵌套深度。沿用已核验的基类方法和删除标志。只在同步范围内比较排队对象的地址值，未新增原生调用。

### 2026-12-13 已知实体的同步核验

[动态查询成本与身份一致性](task5-query-cost-progress.zh-CN.md)沿用既有接口表、完整句柄、列表槽和删除标志证据。只在同一次读取中合并列表入口检查，同时保留每项的前后核对。没有改动游戏 ABI。内部查询接口的组合检查不会改变游戏虚函数表。

### 2026-12-13 分区遍历与实体身份标记

[空间分区遍历与动态碰撞顺序](task5-partition-order-progress.zh-CN.md)复用已核验的盒枚举入口。身份读取仅在完整成功时交付主接口表的相等性标记，重新使用对象前按完整句柄核对实时槽位、地址与主表。新增字段只属于仓库内的值类型，未修改原生 ABI。

### 2026-12-13 宿主预测与命令身份

[客户端出口查询与宿主预测时序](task5-host-prediction-progress.zh-CN.md)沿用 Gate 和客户端清单的现有身份检查。增加的时序状态、查询许可及发布身份比较都位于仓库内。没有新引擎接口、虚表槽或布局假设。客户端 RunCommand 的形参与已有采样字段无法还原上游的预测原因。

### 2026-12-13 本地接收返回与直接释放

[接收结束、释放前通知和查询撤销](task5-packet-return-progress.zh-CN.md)沿用原主客户端状态、完整实体句柄、列表槽、回调表和删除标记的已核验读取。释放前应持有旧句柄，移除入口实体自身句柄应已清空。二者均不调用销毁对象的类别读取器。没有新增原生调用或改动 SDK 布局，真实回调覆盖仍待核验。

### 2026-12-13 服务端删除与写入通知

[服务端移除时序与命令撤销](task5-server-removal-progress.zh-CN.md)核实物理队列、普通删除列表、玩家物理资源销毁和最终列表移除的时序差异。仅增加工程内的绑定撤销信号，未移用客户端布局、引入新原生入口或改变 SDK。宿主事件覆盖、真实排他与回调发生顺序仍需独立证据。

### 2026-12-13 分区预查询与写入

[分区预查询、重入和写入交接](task5-partition-writes-progress.zh-CN.md)核对不同域的掩码、树锁、预查询回调、直接刷新与延迟队列。沿用已核实的追踪接口，只改工程内的查询与参与者逻辑。没有新增原生入口、复用参考树内存布局或改动 SDK。回调容量和调用顺序仅有源码依据，真实覆盖仍待验证。

### 2026-12-13 移动查询顺序

[移动命中顺序、接地和位置判定](task5-movement-order-progress.zh-CN.md)复用冻结的普通与列表追踪、Ground 和 Position 边界。请求配对只比较有效三轴、标志、掩码和绑定，原始射线保持不变。分区插入和访问顺序仅有源码条件依据，当前没有使用新的原生接口或改变 SDK。

### 2026-12-13 列表与候选顺序

[候选顺序与原查询回放](task5-candidate-order-progress.zh-CN.md)复用既有槽 5、8 证据。公开的两种实体枚举均会跳过静态道具。列表接口没有候选读取方法，不能从参考实现推定目标版本的私有布局。客户端返回对象和分区对象分别核对。未增加原生入口或修改 SDK。

### 2026-12-13 道具裁剪与离线物理复核

[静态道具裁剪与同场景有序查询](task5-ordered-scene-progress.zh-CN.md)复用已验证的凸体构造、查询和释放适配器。提取物的几何 contents 可为零，命中内容和材质来自相同采集的模型元数据。两种构建均验证 20 个模型成对释放。没有修改 SDK 或新增原生入口。

[完整扫掠路径与过滤决定](task5-full-ray-progress.zh-CN.md)沿用已有槽 5、8 和 VPhysics 模型适配器。界内列表中的剔除发生在需要的过滤之后，普通和越界回退可能从未枚举远处对象。没有新增零售版私有列表布局、原生调用或 SDK 变更。

[双侧有序碰撞比较](task5-linked-order-progress.zh-CN.md)沿用既有场景所有者和 VPhysics 适配器。出口道具已经变换到入口空间，保持原盒体并用单位姿态查询。动态盒体取受控值，未增加 SDK 原生接口、地址或布局。

[移动查询和原始过滤决定](task5-movement-filter-progress.zh-CN.md)沿用 C02/C03 的模块指纹、调用位置、射线和返回布局。非空过滤器返回后的地址仅作记录。类型读取同样属于原查询的回调。没有增加 SDK 槽位、布局或新原生接口。

[移动列表、直接查询与未命中表面](task5-movement-observer-progress.zh-CN.md)补充目标 x86 引擎的列表布局和所有权。公开列表视图相对完整对象偏移 4，分配和释放使用同一引擎。两类成员分开存放，重置可保留扩容后的数组。读取器只接受受保护的旧版布局和独立准备记录。EntitiesOnly 初始化的空表面名称与原生地址分开核对。没有替换 SDK 头文件或启用实机读写。

[直接查询、列表收集和落地判断](task5-direct-partition-progress.zh-CN.md)补充目标 x86 的 SpatialPartition001 单例、创建与移动、盒查询槽 13、沿线槽 15、内部初始化槽 33 及 Tier3 两个缓存引用。受控缓存只验证进入和退出顺序，仍要核对真实模型资源、地图和写入方寿命。既有 SDK 和产品调用点保持原状。

[移动列表的 BSP 准备与碰撞](task5-movement-leaves-progress.zh-CN.md)确认目标引擎列表槽 7 先做世界准备，再做实体盒查询。两个世界数组分别内嵌 64 个刷体和 32 个地形编号。地形关联读取实际挂接的有效数量，不能要求旁边的名义数量一定同步。已增加严格列表核对，不改变其他接口声明。

[移动命令、准备范围与选路](task5-movement-command-progress.zh-CN.md)核实目标两端移动接口槽 12 读 CMoveData 的 +38 速度上限，另一个 +3c 字段是客户端速度限制。移动对象的列表字段为客户端 +748、服务端 +7cc，台阶高度来自解析后的玩家。命令 Reset 与列表 Reset 语义不同。保留现有 SDK 声明，未新增游戏内读写入口。
