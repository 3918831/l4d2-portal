# Task 5 同步实际过滤提供者（2026-12-12）

本页保留 pe-6B1C2153 及更早检查点；后续见[远端BBox/OBB](task5-remote-box-progress.zh-CN.md)和[当前无模型VPhysics进度](task5-remote-physics-progress.zh-CN.md)。下文“远端不可用/下一步”描述各历史检查点，不覆盖这些新实现及其证据范围。

当前已将 `PortalDynamicProvider` 接入原 EngineRay/ListRay 有效作用域，可用同一个 ProductionEnvironment/Owner 组合实际过滤静态查询与本域原生实体裁切。新增有限 `dynamic` 观察模式默认关闭；本检查点没有安装或运行，不是新的游戏测试通知。完整 Task5、子计划 Task8、C04、参与者/响应/唯一提交仍未完成。

## 接线与借用边界

- Query 内复制原 ray/mask/Call，私有 Backend 只活在同步调用栈。校验真实 actor 地址、完整 map/domain/handle、Gate/Ticket/执行实例、Source Lease 和实际入口；两门 collision frames 从同一个 Environment 的已选择输入复制，不能由外部拼装。
- 动态枚举每个对象用当前域完整 handle 解析；过滤、裁切前后及最终获选对象再次检查。删除、serial 换代、相同 handle 指向别处、列表缺项、错域 getter 和未知对象均拒绝。world 若出现在枚举中，交由已有静态 Owner，不重复拿原 BSP 裁切。
- FilterProps 用 `CaptureProp(index)` 重取当前静态 prop。初始化 manager、index/stride、collideable vptr、solid/model、bounds/pose 均有界读取；调用原 filter 前后重读，任何变化都不能当成 Deny 或空场景。该检查确认当前借用，不能独立证明较早静态快照从未变化；仍依赖同地图静态 prop 的来源合同。
- 本地裁切走冻结 engine slot4 的原分派，复制 surface 名称，并核对原生 hit 自身的完整身份；不把 client trace 的实体指针强行替换为枚举 token。实体 slot3 叶函数以已有 REA 的 client RVA194d0/+21c、server RVA2bff0/+180 核对后读取内嵌 collideable，不猜 server property 布局、不新增不明 slot12 调用。
- engine/filter 异常或 guard 破坏使 SAME Environment 永久 restart，撤销 Gate/Source，原 native model query 的延迟退休机制保留。普通失效只拒绝当前结果。没有新增第二个 owner，也不以重建 adapter/换图解除 poison。

## 发现并修正的过滤语义差异

宿主 `public/engine/IEngineTrace.h:41–45` 明确规定 EntitiesOnly 同时排除 world 和静态 props；`engine/enginetrace.cpp:1733–1739,2428–2466` 的两种 ray 入口均如此。两份 Portal 的 `UTIL_Portal_TraceRay` 独立 prop 循环仅检查 WorldOnly，行为不同，不能当成宿主定义。既有冻结完整 REA（下方复用文件）中 `10179b64/10179b6e` 保存 type==2，`10179bf8/10179bff` 据此跳过 static prop，与宿主源码一致。

旧值层测试曾要求 EntitiesOnly 仍查 prop。本轮先保存断言 RED，再修改 `PortalStaticQuery::Required/Allowed`：EntitiesOnly 不贡献任何静态碰撞，只保留判断远端是否相关的 Hole 路由查询。Everything、WorldOnly、FilterProps 的其他语义不变；旧实现/测试与历史结果仍在封存包及 before-provider 备份中。这是宿主适配修正，不是缩减 Portal 目标。

## 有限观察与未完成项

有限观察器在新的 `dynamic` 模式调用提供者；旧 `start` 仍为 canonical 控制。只在 EngineRay/ListRay 返回前的 Scope 中借用实际 filter，外层 Position 已 Unlock 的 filter 不使用；Ground 外层仍保存实际 initial trace，值消费者控制另标。schema3 分开保存 actual-filter-static、dynamic-result、canonical-original、原缓冲区保持与计时。实际过滤的静态结果来自同一次查询，没有为日志重复跑整批模型。

沿用每帧最多一次、完成后250ms间隔、双域轮换/1s回退、30秒/96条上限及单样本达到50ms后停止。停止阈值不能中断已在运行的原生调用；本地受控测试也不证明运行态性能。新模式目前不发给用户执行。

远端任何获准实体的 transformed clip 当前明确不可用；普通 BBox 的完整 hull + CenterBox 适配是下一步，custom/hitbox/root/BSP/VPhysics 分支逐项处理。客户端涉及出口时拒绝未证的远端库存，不借 server 数据冒充。原完整 ray 与宿主缩短 ray 的合并/量化对应、所有真实 consumer 的回填、C04 与下一物理步继续开放。因此 CompleteValue 仅是本次已支持输入的值结果，不是完整动态阻挡、原生等价或 movement 许可。

## 验证与产物

提供者 **34组**、入口环境 **16组**、静态查询 **20组**、动态值查询 **19组**、Participant 接线 **9组**和分析器 **12项**通过；CaptureProp **22组**、原生包装24组与完整身份21组的既有结果保留。Debug x86 **0错误/0警告**，standalone C4324 对齐提示仍保留。RED/GREEN、构建、内联自查及旧捕获兼容检查保存在 `.superpowers/sdd/2026-12-11-portal-task5-query-entry.zh-CN/dynamic-provider/`。

离线构建 **pe-6B1C2153**，SHA `62c86092923e2fe3eaa03b3bf626ba995ad71daa91e5bcf838975d05c5fdcab2`，封存于 `.superpowers/artifacts/task5-dynamic-provider/pe-6B1C2153/`。[机器核验](evidence/task5-dynamic-provider-2026-12-11/verification-provider.json)记录精确源码、原证据和产物身份。安装仍为 **pe-6B1B8CFE** SHA `37befde5a9adb7f118aa871e4e0623fef88a828b7cbbd3ccf863497ad430c055`。没有部署、启动/注入、commit/push或新采集要求。

# 历史：过滤器包装检查点（2026-12-11）

日期：2026-12-11。子计划Task8进行中；上一单元的[双域身份与原生包装](task5-dynamic-native-progress.zh-CN.md)已封存，不重新执行冷分析。该检查点仅完成实际过滤器调用边界，完整Backend、按类型远端clip和游戏接线尚未完成。

`PortalDynamicNative::FilterType/ShouldHit` 使用原过滤器对象和原mask，不复制过滤规则或保留回调。调用前读取vptr/两个槽，返回后复核；异常进入同一个adapter的永久native fault，槽发生变化则拒绝本次借用。空filter按引擎HitAll默认处理；未知trace type、不可读对象、空实体和错误线程均拒绝。输出type仅在完整成功后改变。调用期间Bind继续被拒绝，嵌套clip的fault也向外传递。

依据新树 `public/engine/IEngineTrace.h:41–51`、`engine/enginetrace.cpp:1685–1770` 与已有冻结REA `ev_bd6cdf1a15b9cac6ee83c35013d93fdabdb5a844c1bbdc4de0546e514ec7ebce`：ITraceFilter无析构槽，slot0以ECX=this接收entity和mask、AL返回bool；slot1返回type。完整旧Evidence与来源hash存于 `evidence/task5-dynamic-provider-2026-12-11/reused-engine-filter-abi.json`。这是既有目标证据复用，不是新游戏观察或根据头文件猜ABI。

包装测试从14增至 **24组**，包含完整mask、四种type、允许/拒绝、null默认、未知type/坏内存、回调内vptr/槽变化、原生异常、线程、重绑与嵌套fault；先保存缺API的RED，随后GREEN。Debug x86 **0错误/0警告**，独立测试C4324提示保持。双域身份21组证据保留，对应源码本轮未改。

离线构建 **pe-6B1C15F2**，SHA `1dac438854153e35111f566251e38d6c93c0c848aadb7f6fbaed85b512972959`。安装仍为 **pe-6B1B8CFE** SHA `37befde5a9adb7f118aa871e4e0623fef88a828b7cbbd3ccf863497ad430c055`。没有部署、游戏启动/注入、commit/push或新采集要求。

过滤器的vptr稳定不等于借用寿命已认证。实际调用方必须在EngineTrace尚未退出时核对Source/Gate/Ticket与完整实体身份，并在filter/clip后再次检查；Position外层返回后不能使用已经Unlock的内部filter。上述包装暂未由游戏Hook调用，故Task8第一项“实际作用域接入”仍未勾选。

下一步组合真实Backend：同域实体表重新解析，静态prop按当前map/index重取得，接入同一Environment/Owner的静态查询与原filter；原生fault传播Source/Owner restart。普通BBox远端变换使用原完整hull与CenterBox；custom/hitbox/root-aligned/BSP/VPhysics保持按类型适配，不支持时拒绝。客户端远端库存、原ray与世界缩短ray合并、响应/C04/参与者/提交仍分别开放。保持有限观察器减负调度，形成具体判别候选后才请求游戏。

[机器核验](evidence/task5-dynamic-provider-2026-12-11/verification-filter.json)：502个源码文件封存于 `.superpowers/artifacts/task5-dynamic-provider/pe-6B1C15F2/`，546条既有证据/产物哈希核对通过；本次只改变native包装h/cpp与其测试，双域身份和既有游戏Hook源码保持前一单元身份。文档链接检查通过。
