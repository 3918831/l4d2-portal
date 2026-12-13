# M2：L4D2 接入能力与证据缺口

> **当前进展（2026-12-07）：** Task 4 已有受控 displacement/prop 值复制与原生 polyhedron 复制/释放；189 组 hull 回放通过。见[证据表](task4-static-calibration-progress.zh-CN.md)。新增[候选](task4-static-calibration-capture.zh-CN.md)只记录实际几何与模型 bounds，prop 元数据和完整查询/孔径认证仍未通过；C02/C04 总状态不提升。

> **2026-12-06 源码引导阶段：** 任务 1—3 的映射、SDK 必要修正和接入合同已完成，见[合同与旧队列处置](source-guided-contracts.zh-CN.md)、[SDK 审计](sdk-audit.zh-CN.md)。下方历史“下一步/待采集”继续暂停；已证边界复用，新的未证 native 依赖分别处理。2026-12-07 已完成 full-hull 纯值核心、4b 资源核心及[定向采集分析/精确输入重放](source-guided-preparation-analysis.zh-CN.md)。本次准备成功但旧失败未复现，暂不要求重复采集；新代码未部署、未接管 movement，完整 Task 4 与 C04/C05 门槛保持。


2026-10-25 准备诊断版：[技术说明与定向步骤](c02-preparation-diagnostics.zh-CN.md)，`pe-6ADE08CC` 已部署。启动拒绝明确可见，完整 native 输入先于模型构建保存，首次失败与 cleanup 分开记录。140 项 Python 及对应 x86/原生回归通过；真实故障尚待新快照定位，当前需要定向采集，不重跑完整三组。碰撞接管、支撑/占位阳性、所有权与 C04 状态均不提升。

2026-10-25 消费者首轮：[分析](c02-consumer-round1-analysis.zh-CN.md)取得 Position 26 server/1 client、Ground 122/122 次完整边界，mask/handle/restore 校验通过，但全为无阻挡或无支撑路径。722 对命令前后位置/速度一致；后续准备失败进入 restartRequired，重试静默拒绝，只保存一包。下一步先补准备失败阶段与输入存证，暂不要求重复实测；C02/M2/C04 总门槛不提升。

2026-10-25 消费者候选更新：[说明与实测步骤](c02-consumer-readonly-candidate.zh-CN.md)。双域 Position/Ground/SolidMask ABI、返回判据与六处指纹由 REA 核验；只读 schema3 候选 `pe-6ADD8BD1` 已部署，130 项 Python 及两套 x86 harness 通过。当前需要首次游戏采集，确认真实调用覆盖、运行稳定性和候选质量；不代表 collision 接管或 C02/M2/C04 总体验收。

2026-10-25 外层合同更新：[报告](c02-outer-consumers.zh-CN.md)补齐显式 movement scope、BBox 后置链、ground/position 分派与四包条件化回放。REA 确认服务端位置判据存在 startsolid 差异；67 个 position 输入构成接入前的条件化兼容反例，非游戏故障。原生出口/支撑/重叠固定例及 341 项消费检查通过，115 项 Python 回归通过。下一步双域消费者边界的只读候选；实际 owner、mask/handle、full-hull/restore、TraceEntity、实体过滤与 C04 仍缺运行闭环。当前无需进游戏，产品未部署，M2 总门槛不变。

2026-10-25 官方分组首轮实测：[报告](c02-group-round1-analysis.zh-CN.md)取得 1,060 条真实分组样本和 88 条构造诊断，原返回不变，双域分组输出一致；来源候选、入口表面回填及 18/18 自有模型释放通过本轮检查。门重放失效后能重建。remote 无获选阳性，ground/position 实采仍全 clear；外层结果消费、完整几何类型、持有模型换图/关门与 C04 继续保留。下一步外层合同及针对性阳性，当前无需重复实测，M2 总门槛不变。

2026-10-24 官方分组更新：[本轮报告](c02-official-groups.zh-CN.md)新增 63 模型/157 样本/1,099 次原生查询，383 项检查通过；L4D2 slot8 polyhedron 构建消除 planes 路径薄 tube 反例。实际 ground 象限为独立进程阳性，不能代替游戏地面/代理证据。下一步默认关闭的真实地图只读分组候选，M2 总门槛不变。

2026-10-24 离线更新：[6,546次原生重放](c02-offline-replay-and-contract.zh-CN.md)逐字节复现实测，19个模型平衡；[REA冻结引擎核对](c02-frozen-engine-rea.zh-CN.md)确认一般hull区间判据和list/full路径差异；官方最终结果选择/元数据/ground规则已有纯值测试。真实分组门洞、实际字段适配、ground/重叠阳性与C04仍未闭合，M2门槛不提升。下一步官方裁剪/分组离线样本，然后只读shadow。

2026-10-24 实测更新：[C02 第二轮分析](c02-round2-analysis.zh-CN.md)确认 701 条真实对照、19 次模型创建/释放平衡、四象限 88 条空查询，BBox direct/server loop 已有局部样本。15 条主差异涉及墙地选择、临界终点与顶边擦过，另有元数据契约缺口。参考 BSP 公式可解释 brush118 的 server miss/client hit，但不是冻结 L4D2 根因证明。1,339 对命令有一次起跳 oldButtons 分歧，下一命令主状态重合。优先离线反例/官方最终结果契约，M2 门槛不变。

日期：2026-10-11。**本轮完成了能力盘点、版本复验、静态候选定位和一个独立进程实验；M2 的运行闭环门槛未通过，不能进入依赖这些能力的正式玩家碰撞重构。**

2026-10-18 执行更新：连续性资产已按职责接线并通过确定性测试/构建，尚无新游戏回归；C02 合成模型查询已在独立进程证明，保留 allsolid 几何反例及真实几何/寿命缺口。下文 10 月 11 日失败记录保留为历史。M2 总门槛仍未通过。

2026-10-21 执行更新：[C04 第二轮](c04-round2-analysis.zh-CN.md)获得 176 个有效空代理样本、1299 次玩家 PostThink、655 次全局原生查询。当前会话两个物理开关为 1/0，代理链无回调；原生查询尚未关联玩家 movement hull。下一步优先 C03 关联查询，C04 的代理启用/生命周期验证保留，M2 总门槛不变。

2026-10-22 执行更新：[C03 第一轮](c03-round1-analysis.zh-CN.md)有 1,390 组双域配对命令、7,107 次 BBox，数据无丢样；仅 29 条 BBox→TraceRay，冻结二进制确认另有未观察的 slot8 列表查询。双域命令→移动→BBox 已运行证明，完整引擎查询覆盖未闭合；优先补 slot8 和辅助路径。单命令跳跃状态分歧已记录，下一命令重新对齐。C04 生命周期关口保留。

2026-10-23 实施更新：[C03 第二轮候选](c03-list-query-extension.zh-CN.md)已补 slot8、逐条 BBox 覆盖、fallback 去重与 old-buttons/ground 观察，构建和离线验证通过。**仍待第二轮实测，表内运行证据等级不提前提升。** 操作见 [第二轮采集](c03-round2-game-capture.zh-CN.md)。

2026-10-23 实测更新：[C03 第二轮](c03-round2-analysis.zh-CN.md)两份均手动保存，29,982 条事件无损失；4,364/4,364 次 BBox 全关联 slot8，1,019 对移动命令位置／速度前后完全一致，ground 读取与有效状态时序一致。BBox 基线关联子项收口；6,486 次绕过 BBox 的列表查询及独立位置测试已证实，完整替代接入仍须包含它们。下一步推进 C02 同调用生命周期只读对照，C04 独立保留。

2026-10-23 C02 实测更新：[C02 第一轮](c02-round1-analysis.zh-CN.md)取得 832 条真实 world-brush 对照、26 次自有模型创建/释放平衡，原返回不变。命中位置/法线接近，但完整 trace 不等价（同分 contents、plane.dist、surface/实体适配未闭合）；地面分区 856 次原调用均在固定区域外，另有 stride8 对四 caller 的周期偏差。下一步先补结果契约与逐入口采样，不进入查询替换；C04 仍独立保留，M2 总门槛不变。

研究只针对 [M0 固定的 J 盘游戏二进制](baseline-and-assets.zh-CN.md)。下文 RVA 均相对各模块基址，磁盘 image base 为 `0x10000000`；不能直接作为运行 VA。`binary-inventory.json` 的 RTTI table/连续代码指针只是候选，不证明类大小、当前实例、参数 ABI 或可安全调用。

结论标签：**已运行证明 / 仅静态证明 / 缺口 / 不适用**。运行证明还要区分历史实机、本轮独立进程、纯测试，禁止互相替代。

## 总表

| 能力 | 当前结论 | 已知最强证据 | 尚不能据此承诺的内容 |
| --- | --- | --- | --- |
| C01 原几何提取 | 实测地图局部 brush 子集已运行证明；其他缺口 | C02 首轮复制并查询 7–12 个局部模型，地面/墙面/斜面有命中 | 完整 static prop/displacement、表面数据、换图后缓存均正确 |
| C02 碰撞模型 | 真实地图 brush-only 内层分组与双域消费者 clear 路径已有运行证据；后续准备失败未解决；正式替换未通过 | 新 455 条分组样本、200 个共同键一致；Position 26/1、Ground 122/122 边界校验通过，见[首轮报告](c02-consumer-round1-analysis.zh-CN.md) | 原生准备失败子步骤/所有权、支撑与重叠阳性、ownership、远端最终获选、TraceEntity/实体过滤、完整几何与物理步寿命 |
| C03 movement 覆盖 | 基线关联子项通过；完整替代接入面仍待验证 | C02 第二轮 5,728 次 BBox 均关联唯一引擎返回，含 48 次 direct；1,339 对命令中 1,338 对主状态完全一致 | hull direct/列表 fallback、StepMove、重叠、真实预测重放，以及单命令起跳输入历史差异 |
| C04 玩家物理/过滤 | 当前配置的无代理基线已运行证明；启用/过滤未验证 | 176 个有效空代理样本、开关 1/0；1299 次 PostThink 无目标更新；静态 solver/代理链证据 | 完整生命周期、代理启用后的反馈、只过滤参与者原墙接触、接触刷新 |
| C05 远端实体阻挡 | 缺口 | 官方 transformed collideable 语义和现有实体访问基础 | 出口感染者/prop 的真实阻挡、响应及预测一致性 |
| C06 提交/预测/历史 | BSP 已知粘滞根因及 signed fall 适配已运行证明；新路径接入缺口 | 第 27 轮同门位 A/B、第 28/29 轮回归；原生通知→存储→读回和同 cmd 状态关联 | 新碰撞路径已通过、任意朝向完整连续，或可安全改写全部 native history |
| C07 身体/武器 | 现有门景基线；完整表示缺口 | 现有 renderer、第三人称 workaround、参考 ghost 筛选 | 手持枪 worldmodel、双侧裁切和 viewmodel 连续均已实现 |
| C08 生命周期 | 旧路径部分证据；新环境及统一 Hook 解绑缺口 | 旧 reset/cleanup 与官方释放顺序；新资产明确进程寿命 Hook 限制 | 新物理释放、运行中 FreeLibrary 或重复注入已验证 |

没有任何主线能力可用“不适用”规避。非玩家自身传送、子弹和近战跨门不属于本轮能力门槛。

## C01：原几何提取

- **官方用途/调用者：** StaticCollisionPolyhedronCache、Simulator::CreatePolyhedrons；只读 planes/contents、static props 的真实碰撞体，并保留材质表面信息。
- **模块身份：** engine `677bbdc3…cd3ce2f`，候选 CEngineTraceServer vtable RVA `0x3873fc`。slot14 `GetBrushesInAABB=0x17ad90`，slot16 `GetBrushInfo=0x17af30`，slot18 `GetLeafContainingPoint=0x177760`；方法与旧捕获一致，客户端接口对象不与服务端对象混用。
- **ABI/布局/所有权：** `src/Hooks/EngineTrace/EngineTraceBspProbe.h:10` 已将 GetBrushInfo 返回解释为 **bool/AL**；现 SDK `EngineTrace.h` 的 int 声明不能覆盖二进制证据。AABB 枚举使用已验证的 `CBrushQuery` 适配，不直接搬参考 CUtlVector。原世界内存归引擎，读取快照按 map 身份失效；任何新生成几何单独拥有。
- **阶段：** level/门位姿变化时收集几何，movement query 读取快照，不能在查询中修改世界。
- **静态/运行证据：** 旧 engine probe、BSP data/query 测试，本次 PE 候选和原 DLL 身份复验。没有新地图运行捕获。
- **失败信号：** plane 数/法线/contents 异常、返回值按 int 误判、容器越界、换图读旧指针、缺几何却返回空空间。
- **结论与下一实验：** brush 子集历史已运行证明；C01 整体仍有缺口。固定实际地图上的 brush、static prop、displacement 各一个样本，比较引擎原 trace 和提取几何的命中点/法线/contents/surface。先定位 static prop manager 与 modelinfo/VCollide 的目标 ABI；缺特殊几何时明确 unavailable，不能静默漏碰撞。对应 M3/M4。

## C02：碰撞模型、查询与销毁

2026-10-25 首轮实测完成：上述有限范围已获得运行证据，详见 [分组首轮分析](c02-group-round1-analysis.zh-CN.md)。真实非重叠命中 1,015 条均有兼容来源候选，含 118 条多解；16 份背墙记录与 1,148 次元数据回填有效。模型创建/销毁 18/18，门位失效→保存→重新 start 已观察。仍不能用此关闭 C04、批准实际 trace 回写或将 clear 视为已排除出口所有实体。

2026-10-25：[真实地图分组只读候选](c02-group-shadow.zh-CN.md) 已接线，表面来源/组内几何候选/自有模型生命周期有明确日志。隔离 C++ 实验通过，游戏里的创建、查询、门位失效和换图释放仍待实测；不改变正式替代与 C04 门槛。

**2026-10-24 官方分组结果：** [薄边框构建与分组实验](c02-official-groups.zh-CN.md)通过合成场景的真实原生查询；planes 近似的 12 个 tube 漏检已以官方 polyhedron 构建入口解决。保留失败对照和 allsolid；没有接管玩家返回、修改 BSP 或启用代理。下文为此前记录。

**2026-10-24 离线重放结果：** [离线重放与官方合同](c02-offline-replay-and-contract.zh-CN.md)完成本轮研究范围：原生输出可精确重现，冻结引擎一般hull区间规则与元数据来源已静态核对，官方选择/ground字段行为已固定。保留15条world/local主差异和allsolid反例；仍未构造正式分组门洞、回写查询或启用玩家代理。下文为此前阶段记录。

**2026-10-23 最新结果：** [第一轮真实查询分析](c02-round1-analysis.zh-CN.md)完成只读接入验证。832 个局部对照含 BBox 280、辅助 hull 504、位置检查 46、其他 2，地面分区没有有效对照；所有范围排除可由真实 Ray 重放。原返回与 world-only 逐字节一致，局部几何主字段误差很小，但 564 次命中的 plane.dist/surface.flags 全不同、surfaceProps 有 498 次不同，同一命令双端 contents 选择不同。只能提升真实 brush 几何基线证据，不能升级为完整 movement 结果等价。下一步按首轮报告补逐调用点覆盖、并列命中/元数据来源和重叠语义；C04 不由本轮自有对象释放代替。

**2026-10-18 当前结果：** [完整验证报告](c02-local-query-validation.zh-CN.md)确认 engine `0x178e21/0x17918a` 调用接口 slot36；slot37 为默认 mask 包装，接受编译后的 CPhysCollide wrapper。旧 slot34 属于另一模型表示。保持原 0.002 fraction 容差后，原六项断言全通过；扩展覆盖点/完整 AABB hull/平移/非轴对齐模型/contents/compound，共 23 类、122 次查询通过原生契约检查，101 次创建/销毁调用平衡。未知模块在加载前拒绝。

内部起点到外部终点的 sweep 返回 `startsolid=1/allsolid=1`，与解析 allsolid 含义不等价；静态标志写入和终点无碰撞的独立查询共同支持此观察。严格模式仍 exit 8，不把原生契约通过写成 movement 等价。第二轮游戏自然调用已有样本，但玩家查询归属、实际几何/材质及回调/引用寿命仍缺失。下一步随 C03/C04 做这些有界接入检查，不再扫槽或重复已解决的纯盒体问题。

### 2026-10-11 历史实验（以下不是当前查询结论）

- **官方用途/调用者：** 裁剪多面体编译为 collide，movement 和模拟物理对象查询/引用，环境失效时释放。
- **模块身份：** vphysics `fb67731d…023bf`；VPhysicsCollision007 注册 RVA `0x14bb60`，factory `0x80fc0`，静态对象 `0x17d24c`，表 `0x15f0b8`。本轮运行获取接口并核对表项 RVA。
- **已核对的候选 ABI：** slot2 `0x81af0`，ECX interface、`float* planes,int count,float merge`，`ret 0x0c`；slot14 `0x82780`，convex 指针数组/count，`ret 8`，转 slot15；slot16 `0x83df0` 释放模型。源码声明编译 consumes convex；调用平衡不是完整内存所有权证明。
- **本轮实验：** 单独 32 位 EXE 加载目标 vphysics 及其依赖，没有加载/修改游戏进程。六平面盒体半尺寸 `(8,4,2)`，测 point-hit、miss、yaw90、yaw45、hull 和 inside；重复创建/销毁 100 次。见 [探针源码](evidence/collision_probe.cpp)、[结果](evidence/c02-probe-result.json)、[日志](evidence/collision-probe.log)、[指令](evidence/vphysics-c02-disassembly.txt)。
- **真实结果：** 模型创建返回非空、100 次销毁调用返回；最终查询候选所有期望命中均得到 `fraction=1`，测试 exit **8**。只有 miss 符合预期。**未证明碰撞模型可正确使用，更未证明旋转正确。**
- **实验中的错误和收敛：** 初次把 slot33 当 8 参数 Vector 重载，实际完整函数读取 Ray+mask 等 7 个参数并 `ret 0x1c`，产生 AV。随后 slot31 的 5 参数 wrapper 转 slot32，内部采用不同的模型表示，同样 AV。最终 slot34 `0x81450` 的 5 参数 wrapper 转 slot33，调用不崩溃但无命中。保留两份失败日志；slot34 只能称**未通过的候选**，不是已经确定的正式 adapter。
- **布局/阶段：** 探针 Ray 使用 L4D2 80 字节/16 对齐布局（含 offset64 的 axis 指针、68/69 的 flags），与参考目录不含该指针的 Ray 不能混用；trace 原生函数写 0x54 字节，探针仅解读 fraction/startsolid 并使用外围 guard。完整 surface/实体结果 ABI 仍需验证。独立进程没有服务器 physics step，不能外推线程/帧安全。
- **失败信号：** 错误 ret/参数、非空模型却所有命中均 miss、输出尺寸/guard 不符、销毁后仍被对象引用。
- **下一实验：** **停止按槽号试调用。** 沿 engine 中一次真实 CPhysCollide 查询的调用者确认：传入的是 wrapper 还是内部 compact/另一种表示、实际虚表对象与所调 overload、初始化依赖。随后原参数观测，再重跑同一解析盒体断言；还需非轴对齐完整 hull、translated model、surface 和 in-game 释放证明。对应 M4，当前未通过。

可复现编译命令在 [build-c02-probe.cmd](evidence/build-c02-probe.cmd)。从仓库根执行后调用生成 EXE，参数为上述目标目录的 `bin`。仅限已冻结的模块版本；先核对 SHA-256。本文件保留的是一个**预计失败**的诊断，不应纳入产品工程或作为成功单测。

## C03：movement 查询覆盖

**官方用途：** 不改变普通运动参数，仅在门环境内让 hull/ground/step/stuck 使用正确局部空间。调用者包括 PlayerMove、WalkMove、FullWalkMove、TryPlayerMove、CategorizePosition、StepMove；还要查 player physics 中的纠正查询。

| 槽位/候选语义 | server RVA（表 `0x68d66c`） | client RVA（表 `0x5bdb44`） |
| --- | --- | --- |
| 1 ProcessMovement | `0x2d40d0` | `0x278870` |
| 16 TracePlayerBBox | `0xf5630` | `0xff3c0` |
| 18 PlayerMove | `0x2d52d0` | `0x278be0` |
| 28 WalkMove | `0x2d8140` | `0x27a8b0` |
| 30 FullWalkMove | `0xf9680` | `0x1007b0` |
| 38 TryPlayerMove | `0xf7cd0` | `0x102e50` |
| 52 CategorizePosition | `0x23a1e0` | `0x229820` |
| 64 StepMove | `0xf42e0` | `0xfd7a0` |

这是“现有槽位定义 + 目标 RTTI 表”的交叉定位。两个 server signature 在磁盘中唯一匹配，见 [movement-pattern-matches.json](evidence/movement-pattern-matches.json)。没有把剩余全部函数 ABI 宣称重新证明。

- **模块身份：** 上述 client/server 完整 hash 见 M0。现有 server TracePlayerBBox 为 signature inline hook；表槽位信息不改变其真实安装方式。
- **ABI/布局：** 现有 `CCSGameMovement.h` 将 TracePlayerBBox 表达为 ECX this、start/end 引用、mask、collisionGroup、trace*；TryPlayerMove 返回 int 并收可选首段目的地/trace；StepMove 接 destination/trace 引用。Hook 的 fastcall 壳用于承接原 thiscall，不能据其声明推断未核验的栈布局。CMoveData、player、命令状态仍归引擎。
- **已有运行范围：** 原日志和旧测试支持已装入口；当前 client Categorize/Try/Step 的安装在 `CCSGameMovement.cpp:1119` 附近被禁用，不能看到头文件就算覆盖。
- **帧阶段：** server usercmd movement 与 client prediction/replay 分开记录，同命令内调用可多次；frameCount 不足以唯一标识提交。
- **已完成的基线实验：** 第二轮普通走跳／蹲伏／贴墙的全部 BBox 已有 slot8 后代；自定义 hull、四象限地面和零长度位置测试的独立路径已见实际调用与二进制分派，见 [辅助路径](evidence/c03-round2-auxiliary-query-research.zh-CN.md)。这不把同一 helper 的所有调用命名为同一移动阶段。
- **下一实验/失败信号：** C02 使用实际 hull/mask/filter 及各辅助类型做同调用生命周期只读对照，补初始重叠与 ground 语义；入口列表不能直接用于出口空间。如果正式接入漏掉独立位置测试、返回原世界结果或 shadow update 拉回，则尚不能通过 M3/M5/M6。

## C04：玩家物理代理、过滤和接触

**2026-10-21 更新：** 第二轮三份日志均正常保存，数据完整但指定回调覆盖不足（解析器 exit 3）。当前玩家有效空 controller、stand/crouch/active object，开关为 `sv_turbophysics=1 / sv_turbophysics_shadow=0`；活动过程中 PostThink 仍无代理目标更新。没有启用过滤或物理接管。详见[第二轮分析](c04-round2-analysis.zh-CN.md)。

10 月 18 日已核实 solver caller `vphysics+8c64d` 六个参数来源，末两个是两侧对象虚函数 `+160` 的返回原值，语义名称仍不确定。env slot33 setter、solver 实例 `server+7fcfec`、controller 子对象 this、PostThink/Update/Shadow 链的静态证据继续适用。

以下为 **10 月 11 日历史调查与仍适用的验证门槛**，其中“caller/参数来源未定”和“setter 未验证”已由上面的静态证据推进；运行可用性仍待确认。

**当前最高风险项。** 官方机制依赖 PostThinkVPhysics/UpdateVPhysicsPosition/VPhysicsShadowUpdate 与 solver/event handler，而当前 server Teleport 日志明确仍记 `physicsSnapshot=unavailable`。

- **模块身份/静态候选：** server hash `278a48db…f1d3dd`。CCollisionEvent RTTI 有对象偏移 0 的 event 表 `0x6249d0`、偏移 **4** 的 solver 子表 `0x6249b8`、偏移 8 的 object event 表 `0x6249ac`。solver slot0 目标 `0x137130`，后续候选 `0x13b1c0 / 0x13d2c0 / 0x13a910 / 0x135270`；这些名字与语义须逐个核实，不能直接换整表。
- **ABI 新发现：** `0x137130` 完整有边界的指令读取前四个栈参数，并在已观察返回路径使用 **`ret 0x18`，即清理 24 字节**。参考 `IPhysicsCollisionSolver::ShouldCollide(obj0,obj1,data0,data1)` 只有四指针/16 字节。剩余参数意义、this 调整和自然 caller 尚未确定；不能声称已确认六参数语义，更不能直接用参考四参数 detour。
- **证据：** [server-solver-disassembly.txt](evidence/server-solver-disassembly.txt)、RTTI inventory、参考 `server/physics.cpp:239` 和 collisionevent。SourceMod gamedata `sdkhooks.games/game.l4d2.txt:79` 中的 entity ShouldCollide 是另一类接口，不能拿它的 slot18 替代 physics solver。
- **其他候选：** vphysics `VPhysics031` factory `0x7d7b0`、对象 `0x17d1cc`、表 `0x15e9e0`。`src/Entry/Entry.cpp:180` 的部分 IPhysicsEnvironment 声明和 `server+0x7FE19C` 旧试验仅是线索，测试调用当前禁用；不能外推出 SetCollisionSolver 的正确槽位/实例。
- **布局/所有权：** 玩家 physics controller、站立/蹲伏对象、ground physics 由服务器拥有；需建立 datamap/实际调用者身份与对象生命周期。不能把 client entity 偏移当成 server 字段，也不能把多继承子对象 this 当完整对象。
- **帧阶段：** movement/PostThink 生产目标 → physics controller 更新 → 物理碰撞 → shadow 反馈。接触重检/对象移除须在 callback 外合法阶段。
- **最小实验：** 先只观察自然 solver 调用的栈、this、object/gameData 和原返回值；与真实 world/player/prop 身份对应。同时记录一次正常落地的 movement、shadow target/result 及回写。两者有效后，才在有恢复路径的单参与者实验中验证“原墙过滤 + 本地替代几何 + 接触刷新”，旁边非参与者继续与原墙碰撞。
- **失败信号/结论：** 堆栈失衡、this 错位、识别不了两碰撞对象、原墙缓存接触残留、下一物理步拉回/漏地、其他实体碰撞被改变，都意味着未通过。当前**仅静态证明候选，接管缺口**，阻塞 M5 正式接入。

## C05：出口角色与 prop 阻挡

- **官方用途/调用者：** transformed collideable 查询；必要 shadow clone 与接触同步。官方 TraceEntity 的 linked owned-moveables 分支本身不满足 L4D2 所有远端阻挡实体的需求。
- **模块身份：** 目标 client/server/engine/vphysics 同 M0；现有 EntityList、server entity resolver、datamap 和 movement mask 是基础资产，没有“远端 NPC 阻挡已经工作”的 capture。
- **ABI/布局/所有权：** 待证明 server/client collideable 的真实 vtable、CollisionToWorld、solid type、碰撞组/过滤函数、ClipRayToCollideable 或等价模型查询。借用实体数据，不把本地临时 proxy 登记成真正游戏实体；handle+serial/地图版本用于失效。准确 adapter 尚未确定。
- **阶段：** 运动中的实体表示随其真实状态更新，查询要覆盖 sweep 时间/空间；不能只在门放置时缓存。NPC 不必有 VPhysics 刚体，不能只枚举 physics objects。
- **最小实验：** 固定 NPC、移动 NPC、可移动 prop、删除/索引复用四类；比较本地原生阻挡和变换后的出口阻挡，保留原碰撞规则。增加客户端预测对照；prop 若产生接触响应，证明响应回到原实体，不能只制造无主副本。
- **失败信号/结论：** 查询集合漏感染者、未传送资格导致未入集合、穿入出口后才推离、动态实体离开后仍阻挡、删除后陈旧引用或重复受力。当前**缺口**，不能归入非玩家传送扩展。对应 M3/M5。

## C06：真实提交、预测与原生位置/视图历史

- **官方用途/调用者：** 服务端 ownership/physics/Teleport，客户端 pending teleport、眼位、输入/viewmodel 与主视图；细节见 [连续性报告](continuity-chain.zh-CN.md)。
- **已有接入：** `PortalPlayerTeleport::Commit` 解析 server local player 并调用 Teleport；ServerPlayerRunCommand、ClientPrediction RunCommand/SetupMove/FinishMove、BasePlayer CalcPlayerView 和最终 RenderView 有分层诊断。BSP 新资产在成功 Teleport 后 Arm，server PlayerMove 建立命令 scope，fall 更新块的精确 getter 返回点执行合法状态更新。
- **当前依据：** [有符号 fall 技术资产](../../portal-signed-fall-continuity-technical-asset.zh-CN.md)，提交 `eec85ad`、候选 `pe-6AD2590C`，单人 localserver。第 27 轮严格同门位正常落地 A：72/72 空中 cmd 不一致、68 次延迟 Reset、158 条 origin 夹取不变；B：40/40 一致、延迟 Reset 0、47 条 origin 正常变化。第 28/29 轮覆盖默认开关、诊断隔离、普通下落/落地、墙门双向及 3500 循环；本次只读取证据，没有重测。
- **语义/阶段：** 两端 PlayerMove 都有 max 保峰；差异在进入该分支前的 fall 刷新。合法 airborne 阶段用 signed `-MoveData.z`，出口上升应为负；原生网络通知→存储→按位读回。保留正常预测 Reset；origin 历史被清不等于 origin 字段自身报错，也不证明整个 server PreThink 未运行。
- **ABI/归属边界：** 当前适配要求唯一完整 135 字节更新块、49 字节 getter/notify、18 字节 accessor、重定位与 datamap/字段/实例/精确 caller 交叉验证；Hook 原函数只调用一次、返回值不改。具体地址只是版本线索，不能绕过能力验证。`PortalNativeFallProbe` 是功能绑定依赖。通知失败不得裸写；网络 dirty 位本身不证明送达，须结合接收与同 cmd 比较。
- **生命周期：** 本地成功提交后才生效；原生落地、身份失效、死亡/非 WALK、场景 Reset 停止，新 Teleport 替换 epoch。普通无门下落不接管，诊断关闭不关闭功能。`abs(z)>4096` 是拒绝条件；已实测 3500，不能外推更高速度或任意姿态。
- **历史边界：** 10 月 11 日仅重放 test17，test18 当时缺捕获；该“待采集”建议已被后续证据替代。对 watcher 的只读验证没有证明可安全改写全部原生 history，这项界限仍保留。
- **下一实验：** 对新路径列出各预测状态的生产阶段/唯一写入责任；原生已满足 fall 和通知契约则不安装第二个 adapter，否则重验绑定与命令作用域。可运行后执行同门位对照、普通下落/立即落地、双向墙门、3500 上下循环和失配拒绝，关联 fall→预测误差→Reset→origin→最终视图。
- **失败信号/结论：** 新路径同 cmd 状态持续分歧、通知或身份失配仍写、普通下落被接管、旧 epoch 生效、重复写入或合法 Reset 被禁用。当前**已知粘滞根因与现有适配已运行证明，官方分支代码/构建承接完成，新碰撞路径游戏回归和完整连续性仍有缺口**。对应 M3、M6；C02/C04/C05 的碰撞风险未被这次修复消除。

## C07：自身身体、武器和裁切

- **官方用途/调用者：** c_prop_portal 选取 body/held worldmodel，ghost 双侧显示；c_portal_player 调整 viewmodel facing history。
- **模块身份/静态入口：** 目标 client/engine；现有 `L4D2_Portal.cpp:775` 暂设 `m_fCameraInThirdPerson`，ModelRender/RenderView 有递归与近裁剪路径。
- **ABI/布局/所有权缺口：** 需从实际 DrawModel/可见性 caller 查本地 survivor body、当前武器 worldmodel、第一人称 arms/viewmodel 的 owner、可见性标志、bone/attachment 状态；不能用三个地址相等与否推断模型类别。临时改动状态须在退出作用域恢复，model/weapon handle 失效时去掉对应 ghost。
- **阶段/最小实验：** 同一 render frame 关联当前武器切换、主视图/递归视图、模型身份与隐藏原因；先只观察，再验证互补 clip plane、骨骼/附件与 viewmodel 历史。复制完整模型不等于身体跨门裁切正确。
- **失败信号/结论：** 只见人不见枪、背包非当前武器误显示、身体重复、递归层改写主视角、枪滞后方向跳变。完整能力**缺口**；M3 复用现有画面，M6 viewmodel，M7 worldmodel/身体。

## C08：生命周期、资源与 Hook

- **官方用途/调用者：** NewLocation/Fizzle/Detach、Take/Release ownership、Pre/PostUTILRemove、RT shutdown、physics deferred queue。
- **L4D2 入口和模块：** 本项目 Portal reset、BaseClient level init/shutdown、Hooks::Unload 与 RT 管理；依赖全套目标模块/实体身份。
- **ABI/布局/所有权：** 旧路径的状态容器不等于新局部碰撞环境；门/地图 epoch、实体 serial、命令提交身份、借用的 collider/texture 与自建资源必须明确区分。尚未证明新物理资源的 callback 安全释放阶段。
- **2026-10-18 已知限制：** fall/原生诊断含 raw MinHook 和懒初始化，部分 Hook 由进程寿命持有，当前不支持运行中 FreeLibrary 热卸载或重复注入。换 DLL 需完整退出游戏；M3 统一归属、失败回滚和解绑，M8 再验收，不把 DllMain brush 恢复当作全部 Hook 已拆除。
- **阶段/实验：** 门替换/关闭/重链发生在玩家未占用、半跨、正在提交、刚提交四类；再换图/实体删除/Hook 安装部分失败。计数物理对象→collision model→polyhedron 释放，RT/clip/stencil/thirdperson 成对恢复，旧事件不能影响新门。
- **失败信号/结论：** 陈旧对象解引用、旧空间 history 被新事件消费、重复释放/接触回调重入、资源计数增长、卸载后仍进 detour。新环境能力**缺口**，对应 M3/M7/M8；本轮完整备份已保护旧成果，但不替代新生命周期验证。

## 本轮决策

可以继续投入的是**范围明确的能力验证**，还不是大规模替换主循环。最新连续性资产和 C02 合成查询子项已承接/验证；C03 第二轮基线关联收口后，下一步用真实输入推进 C02 同调用生命周期只读对照，纳入辅助查询及候选列表空间，保留 C04 启用／生命周期／shadow 反馈门槛，然后 C05 角色／prop 对照。C06 贯穿新接入的状态一致性与体验回归，不再从 test18 重走已知根因调查。C01 特殊几何、C07/C08 随对应小实验补齐。

如果最终无法限定参与者的原世界接触或无法提供出口实体约束，应明确判定当前注入接入方式不能满足目标，再讨论所需引擎改动；不能默默回退 BSP 清空、广域忽略 trace 或传送后解卡。


2026-10-23 C02 后续：新增[真实查询 world-brush 只读对照](c02-live-query-comparison.zh-CN.md)采集候选，覆盖 C03 发现的辅助路径；未实测，能力状态不提升为等价或正式替代可用。C04 生命周期保持独立。
