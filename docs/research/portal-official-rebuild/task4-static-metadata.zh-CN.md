# Task 4：static prop 元数据与命中身份

**2026-12-08 实测更新：** [属性/姿态采集](task4-metadata-pose-analysis.zh-CN.md)取得 prop15 的 contents=1/surfaceProps=17，已与同次 12 凸体一起完成 860 次离线原生回放。258 个命中/重叠保留元数据，19 次法向朝上；world 是离线合成 token，实际 Ground/Position consumer 尚未执行。旧捕获的未知属性不改写；下文接口及冻结 REA 证据继续复用，不再等待这两项观察。

本次[实采](task4-capture-analysis.zh-CN.md)解决了一个真实 prop 的凸体提取问题，留下 contents/surface 和查询归属。`PortalStaticMetadata` 现在提供值读取、mask 排除与 trace 属性适配，未接入游戏 movement query。

## 源码与零售对应

参考快照仍为 `c6e36f88f0ce10ee115451060d56d3efe0b46c82`；目标 engine SHA `677bbdc3430879a3c2bf25bd3a181791f2286e540260c946425746456cd3ce2f`。源码路径相对 `Reference Code/left4dead2_src/src`；下表地址为 RVA。

| 责任 | 源码事实 | 零售证据/实现决定 |
| --- | --- | --- |
| studio contents/surface | `game/shared/portal/portalsimulation.cpp:2037–2038` 使用模型 contents 和 `GetSurfaceProp()` | `engine/enginetrace.cpp:1201–1287` 对应 `0x179ff0`，读 header `+0x14c` contents 与 `+0x18c` 低 16 位表面缓存；新适配器仅依此范围读取 |
| header 取得 | `engine/ModelInfo.cpp:653` 从 studio model 取得 MDLCache header | Client004 vtable `0x3902e4` slot 30 → `0x1b0360`，model type `+0x110==3`，studio handle `+0x134`，返回 EAX、`RET 4` |
| mask | 普通 studio trace 在 native 几何前检查 contents 与 mask；HITBOX 有独立行为 | 未知属性返回 unavailable；已知 contents 0 可被排除；HITBOX mask 明确 unsupported |
| surface | studio hit 的 name 为 `**studio**`，flags 为 0 | 属性适配保留名称值；不保存跨进程指针。`trace.surface` 保持 0，直到原生消费者绑定本进程合法字符串 |
| server 命中对象 | `SetTraceEntity` 的 static prop 分支填 world、hitbox=index+1 | `0x177910`；world 由当前 server 状态取得，绝不把 prop IHandleEntity 当 CBaseEntity |
| client 命中对象 | 同一约定，world 来源是客户端实体列表 index 0 | `0x177880`；必须匹配当前域与地图版本；不能复用 server world |
| prop index | `staticpropmgr.cpp:1925,2148–2163` 从 handle entry 取 index | `0x1f41d0` 调 handle slot 2 并 `&0xfff`；适配器拒绝超范围数组索引，不静默别名 |

旧 `portal-sdk-2013` 在 `PortalSimulation.cpp:1982–1983` 使用 `physprops->GetSurfaceIndex(pszSurfaceProp())`；新树和此零售 trace 使用加载后缓存。不能直接沿用旧源码查字符串的接口假设。`CStaticProp::TestCollision` 在新树中 assert/return false，也不当作可用查询捷径。

完整 [13 项 REA Evidence](evidence/task4-static-metadata/engine-boundaries.json) 保留工具原始返回和证据 ID；snapshot/full bundle 在 `.superpowers/verification/task4-static-metadata/`。source 和 native 事实分开，未宣称参考树与零售完全相同。

## 已实现合同

- `ReadStudio` 只接受调用方已证明生命周期、线程、模块和地图身份的借用 header；读取失败、地址溢出、负表面索引、两次读取变化均不给完整属性。合法表面索引 0 不被拒绝。两次一致不是并发锁，也不能替代加载器的有效 header 合同。
- `CheckMask` 显式区分 Included/Excluded/Unavailable/Unsupported；未知 contents 不默认 SOLID。
- `Attribute` 保留完整 hull 的 fraction、法向、端点、startsolid/allsolid 等几何字段；包括 fraction=1 的静止重叠。命中使用当前 map/domain 的 world 与 prop index+1。输出是待物化的值，不是可直接发布的完整 native trace。
- 缺 world、错域、旧 map、非法 prop index/fraction 均拒绝。native model、header 和 world 的生产/生命周期验证仍由后续消费者接线完成。

`tests/run_portal_static_metadata_tests.cmd`：13 组行为测试 RED→GREEN，包括未知/零 contents、掩码、读失败/变化、Ground 法向保留、Position 重叠、双域、换图和无效绑定。日志 `metadata-red.log` / `metadata-green.log`。这些是纯适配器证明，不替代游戏内 Ground/Position 阳性、C04 或发布验收。

## 保留拓扑的变换

`PortalStaticGeometry::TransformConvex` 依据新树 `portalsimulation.cpp:2718–2748` 与旧树 `PortalSimulation.cpp:2663` 的顶点/面法向变换。它保留线、引用、面索引及 source 标签，不重新从 BSP 平面解顶点，也不解释或修改 contents。只接受刚体正向矩阵、有限坐标及有效索引；失败时保留调用方原输出。原 `PortalGroupGeometry::Make/Transform` 的 BSP 合同没有放宽。

实采 12 凸体的 739 次离线查询结果见[采集分析](task4-capture-analysis.zh-CN.md)。没有原游戏 trace oracle；属性和几何各自的成功不能自动合成为完整查询证书。

## 绘制期间矩阵观测

`VEngineModel016` 工厂经初始化 `0x33c6e0` → 构造 `0xdca20`，对象 `0x604248`、vtable `0x373864`。slot18 `DrawModelSetup` 为 `0xda040`，slot19 `DrawModelExecute` 为 `0xe0600`，二者均三个栈参数、`RET 0xc`。setup 读 `studio+0x9c` 的 bone count，分配 `count*0x30` 并取得 SetupBones 结果；Execute 将第三参数的同一矩阵数组传入 studio render。state 的 header 在 `+0`、modelToWorld 在 `+0xc`。对应新树 `engine/l_studio.cpp:2508–2675,2788–2853`，不是仅凭 SDK 声明推断。

完整 [15 项 REA Evidence](evidence/task4-static-metadata/render-boundaries.json) 已保全；短工厂没有被 Ghidra 识别为函数时使用 REA 单指令查询，未换用自制反汇编。SDK `DrawModelSetup` 删除了多余的 custom-bone 参数；全仓没有该方法调用，未新增一次 setup/native render 调用。

`PortalModelPoseCapture` 要求当前单骨骼模型，复制两个 3×4 矩阵并前后复核，拒绝空指针、异常 count、非有限/越界/变化的数据，5 组 RED→GREEN。只在主视图已有绘制回调运行，不保存借用地址。它保留观察到的缩放，不宣称缩放为 1，更没有认证导出 SMD 到运行时模型空间的对应。

新只读候选继续使用 schema 2，明确 `features=["prop-studio","model-pose"]`；每个 prop 有独立属性记录，每色门有 pose 记录，footer 统计对应状态。几何的 `metadataComplete=false` 不被改写，因为还没有与查询结果绑定。分析器共 14 项测试，扩展缺失/重复/无效/不完整 footer 均拒绝；旧 `pe-6B15A96F` 仍可分析，但其 `extensions.complete=false`。这两组运行时实值是下一次定向观测的问题，完整查询/孔径/C04 认证位继续为 false。
