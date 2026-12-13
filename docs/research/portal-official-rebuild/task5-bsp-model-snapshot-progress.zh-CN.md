# Task5：BSP 子模型完整几何快照（2026-12-12）

已补齐完整 BSP/root hull 的**只读几何前置模块** `PortalBrushModelSnapshot`，尚未接入实际查询或游戏调用。复用[点路径](task5-bsp-point-progress.zh-CN.md)和[普通物理 brush](task5-remote-brush-implementation.zh-CN.md)的已证边界；不把该快照称为完整 hull 查询完成。

## 新核实的源码与目标事实

参考提交仍为 `c6e36f88f0ce10ee115451060d56d3efe0b46c82`。`src/utils/vbsp/vbsp.vpc` 确认以下编译源；Physics2 emitter 还受实际接口是否存在控制，不能推断用户地图必经此分支。

| 事实 | 相关源码 | 对实现的影响 |
| --- | --- | --- |
| Legacy 子模型物理资源选择 `MASK_SOLID\|PLAYERCLIP\|MONSTERCLIP\|MASK_WATER`，Physics2 选择 `MASK_SOLID\|MASK_WATER` | `utils/vbsp/ivp.cpp:1368,1563`；`physlevelhavok.cpp:554–588` | 不能把 `SOLID_BSP` 统一转为物理查询来证明完整 contents |
| Legacy 请求0.5单位收缩，可见性/厚度会取消部分面的收缩，且有0.01顶点合并 | `ivp.cpp:40–41,498–535,1563` | 即使 mask 一致，物理几何也不是原 BSP 原样；不认证实际地图的编译工具版本 |
| bevel 是为原世界轴盒体扩张增加的辅助平面；构建物理凸体跳过 bevel | `map.cpp:556–701`；`ivp.cpp:498–535` | 原 bevel 全部保留为证据，真实面生成凸体拓扑；旋转后查询需要重新生成轴，不复用旧 bevel 当新面 |
| 非世界实体 displacement 被编译器拒绝 | `disp_vbsp.cpp:632–635` | 仍逐叶核对；实际发现非零引用就拒绝，不能从编译器规则直接捏造空库存 |
| unswept BSP 会检查叶 contents，全部位于 solid 叶时即使没有 brush 命中也判重叠 | `engine/cmodel.cpp:2111–2141` | 保留树和叶 contents；仅有凸体列表不足以冒充全部 Position 语义 |

两份 `game/shared/portal/portal_util_shared.cpp` 的 transformed wrapper 仍含 custom/hitbox 的 AABB 变换 TODO；root matrix 合成存在，不代表任意世界轴 hull 已正确适配。沿用既有 `collisionproperty.cpp:468–480,536–562` 层级语义，不修改原 solid/flags。

新增三个 REA dossier，全部来自冻结 engine SHA `677bbdc3430879a3c2bf25bd3a181791f2286e540260c946425746456cd3ce2f`：

- [CM box 分派](evidence/task5-brush-2026-12-12/bsp-hull-box-trace.json)：RVA150410，swept/unswept 路径及原 extents。
- [unswept 叶检查](evidence/task5-brush-2026-12-12/bsp-hull-position.json)：RVA14dfe0，叶 contents+0及全solid判定。
- [叶布局与消费](evidence/task5-brush-2026-12-12/bsp-hull-position-leaf.json)：RVA14de60，stride16，brush范围+8/+10，displacement范围+12/+14。

复用旧69条，已关闭并保存新的72条 engine 快照；没有新 native 调用、SDK虚表猜测或自制二进制解析器。

## 快照合同

`Capture(memory, engine, modelIndex, map, current, limits)` 只接受非世界 inline model（index≥2），从该模型 headnode 遍历。节点/叶/brush 去重，保留原树索引、子节点顺序、叶内 brush 顺序和全部32位 contents；不按本次 mask 筛掉数据。原始面、材质名/props/flags、bevel 和来源标签全部拥有值副本。输出不保留地图指针或回调。

真实面生成未收缩的 `Piece` 拓扑，原始 bevel 仍完整留在 metadata 中；两组面的数量/顺序可能不同，未来消费必须按来源标签匹配，不能按下标拼接。零side brush明确保存为非碰撞记录；零contents不改为solid。复用的 `Make` 要求非零tag，因此仅在私有拓扑计算时使用临时tag，返回前恢复原contents，从未传入native或发布为碰撞contents。

每次读取的数据（含材质字符串）都记录并在提交前重读；最终资源复核在payload重读之前。读不到、变化、循环、非法索引、预算耗尽、拓扑无效或出现 displacement 引用时，全结果拒绝，绝不返回部分库存冒充空场景。节点/叶/brush/面/引用/字节各有上限。

`current` 必须是同一 Source/Owner 的只读身份检查；重读不是并发卸载锁。此模块是准备操作，没有逐trace调用点；未来应在同地图/模型代际下缓存模型局部值并核对失效，先测准备耗时，不能把计数上限称为时间上限。没有第二个Owner、native分配、原BSP写入或 movement替换。

## 验证与保留失败

- 新模块33组通过：指定headnode/不可达world分支、共享节点与重复归属、循环/坏索引、完整高位/零contents、空库存/零side、斜面、bevel/真实面区分、所有预算、读失败、身份和payload变化、异常、原内存保持。
- 资源24组、面metadata24组回归通过。Standalone `/W4` 有既有对齐结构的C4324警告，不称为零警告；最终 Debug x86 为0错误/0警告。
- 初始缺接口RED、空实现行为RED保留。零contents曾被共享Make合同拒绝；最终资源读取曾使payload变化绕过复核；均保留RED和对应修复。
- nominal `(0.6f,0.8f,0), d=14` bevel若当真实面会产生约3.58e-7的角部切片：原结果7面/10顶点，修正为保留7份原面metadata、用6真实面/8顶点拓扑。初始夹具把真实立方体面误标bevel，已纠正并保留原夹具；修正夹具后同一RED仍复现，不以改夹具代替产品修复。
- 没有新增原生几何回放或游戏采集。前次1,344点对照、468 hull对照仅保留复用，不能计为本轮新测；实际地图寿命/完整hull仍未认证。

过程在 `.superpowers/sdd/2026-12-11-portal-task5-query-entry.zh-CN/bsp-hull/`。inline review已记录，没有声称独立代理审查。

## 检查点与下一步

离线 **pe-6B1C6613**，SHA `3b8a227b95a0cb6d4656a5942a6e3fd0ddec0bf457bedef1ca27bf792b65eaf1`；包 `.superpowers/artifacts/task5-bsp-model/pe-6B1C6613/`。[机器核验](evidence/task5-brush-2026-12-12/verification-bsp-model.json)记录555源文件、2处项目清单变更、5个新增源/测试文件及旧证据保全。安装版仍为 **pe-6B1B8CFE**（SHA `37befde5a9adb7f118aa871e4e0623fef88a828b7cbbd3ccf863497ad430c055`），未部署、启动/注入、commit/push，无新游戏步骤。

下一单元在这份完整值输入上验证任意姿态的完整盒体凸查询：真实面轴、query盒轴及边交叉轴，原mask/零位移/epsilon/startsolid/多brush合并与原生BSP的区分性对照；保留叶全solid/遍历语义。root层级、极小非零point-flagged box、root BBox、实际custom/hitbox/其他阻挡类型、client出口/PVS、缩短ray、实际消费者、C04、参与者选择与唯一提交继续开放。完整Task5、Task4实际消费者、历史准备失败及正常穿越/R08均未关闭。


## 后续：凸体核已完成离线子单元

[2026-12-12完整凸体扫掠](task5-convex-sweep-progress.zh-CN.md)新增17组/744独立几何对照及204原生控制，核对13个顺序/mask/叶solid用例；离线pe-6B1C6DBE。上述几何核的下一步现在是BSP树/brush合并、生成轴材质及同Owner/root接入，不必重复模型快照或完成的几何调查。整体Task5及其余运行门槛不变。
