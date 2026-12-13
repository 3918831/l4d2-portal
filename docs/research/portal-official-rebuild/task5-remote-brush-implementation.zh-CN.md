# Task5：普通 BSP 模型盒体的物理查询（2026-12-12）

后续已完成[BSP零体积点射线及偏移适配](task5-bsp-point-progress.zh-CN.md)，当前离线构建pe-6B1C5EDB。以下保留本轮普通solid6 hull实现及验收记录；完整BSP/root hull和运行态门槛仍开放。

已离线实现普通 **brush-model、solid6、无 custom/root flags 的 hull** 查询，并接入同一同步提供者。点射线、SOLID_BSP 层级、原实体 custom/hitbox/root 及其他类型仍开放；本轮不能标为完整 Task5 或全部 BSP 支持。

## 实现与原生边界

沿用[上一轮源码/目标核查](task5-remote-brush-progress.zh-CN.md)，未新增 REA 映射。`PortalBrushResource` 通过既有内存读取接口核对当前地图的 modelIndex、canonical/validated count、0x38 cmodel、原 VCollide/首个 solid、brush contents 表与 0x44 Physics2 记录。原索引减1、Physics2索引减2；两个索引空间独立检查。Physics2 记录内部除已证 shapeCount 外按不透明值保存，没有用源码猜测其 shape 指针偏移。

`PortalDynamicBrush` 保留完整原 ray/hull/mask，组合原碰撞姿态。自有栈代理的 custom 回调只调用已证 `engine+178d70` 物理路径，并检查它的 bool“实际执行”返回；外层仍由原 `ClipRayToCollideable` 处理 trace 初始化和实体归属。资源缺失、无执行凭据或异常都拒绝结果，不会落入旋转 BSP 回退。代理的 custom flag 不写回原实体，也不转发原实体自带 custom callback。

形状、模型索引、地图资源、物理接口/选择在调用前后复核；getter 调用之后再核对原生接口内存。资源值只在同一 Source/Gate/命令/线程借用内使用，不持有跨命令指针、不创建第二个 owner。地图数组复读不是异步锁，也不保护强制卸载或内部资源并发变动；实际地图寿命仍需要运行证据。

原生物理异常由既有最外层 Clip SEH 边界捕获，直接退出整个引擎调用，避免部分 trace 已写入后继续执行 SetTraceEntity。异常与 guard/输入破坏仍 poison 同一 Adapter/Source/Owner。原输出、玩家和原 BSP 均不写入；无新产品物理模型分配或原生全局替换。

## 检查与证据范围

| 检查 | 结果 |
|---|---|
| 地图资源读取 | 15组：两种索引、边界/count 不一致、空/坏资源、表范围、前后变化 |
| BSP hull 适配 | 19组：完整输入/mask/姿态、已执行的 miss、未执行拒绝、类型/flags、线程、选择变化、getter/部分写入后的异常和守卫 |
| 同步提供者 | 58组：新增实际同域完整身份、serial 变化拒绝、资源缺失及同 Owner restart；包含修正后的夹具地址空间回归 |
| 相关回归 | 原生包装24、无模型物理17、studio22通过；未修改的 Box/模型盒体/缓存/值查询保持此前证据 |
| Debug x86 | 0错误、0警告；独立测试编译保留既有 C4324 对齐提示 |
| 最终原生对照 | **468变换/468独立预变换对照**；405命中含144重叠、63 miss；分类与完整 trace 字段失败0，13/13模型释放 |
| 浮点差值 | fraction≤1.103e-6、端点≤0.000283、normal≤3.249e-6、plane distance≤0.000702、left=0；在保留的明确容差内，并非字节相等 |
| 原生 mask/分派 | 原 brush callback索引0/1/2共3例；完整trace的contents=1/8/bit31及mask排除共6例；4种Physics2支持级别、2例资源缺失前置拒绝 |

对照在自有 helper 中加载冻结 engine/VPhysics，独立依次变换几何顶点后直接调用原宿主裁切作为对照，不用生产 Compose 生成对照姿态。新增擦边射线位于第一凸体的世界Y支撑点两侧；比较 planeMeta、disp、surface、hitgroup、physicsBone、entity、hitbox 等离散字段。所有临时地图/接口全局只存在于该 helper，退出恢复；未启动或注入游戏。

物理几何为两凸体受控模型。完整 trace 的 convex gameData 都为0，另直接测试原 callback 的非零索引；**不声称完成多凸体混合 contents 的实际地图 trace 验证**。Physics2 只验证真实引擎分派与受控 VPhysics1 几何转发，未验证真正 Physics2 算法。地图、模型/实体归属及接口夹具也不是实际游戏寿命证据。初版396组、扩展468组和异常退出修正后的最终468组日志、可执行文件及输入身份均保留。

## 失败保留与内联复核

`brush-implementation/` 保存缺少API的初始RED、getter期间接口变化RED及部分写入后异常继续归属处理的RED，修正后分别通过。

提供者首次接线运行失败后，诊断重跑曾通过；有界复跑在第3次复现 `world-identity-unavailable`。原因是新夹具把整个7MB原生缓冲区优先映射，偶尔覆盖原有稀疏模拟实体地址。已通过确定性RED重现，收窄到所需BSP范围并优先读显式稀疏记录。修正后10次独立运行全通过，最终故障退出修改后58组再次通过。失败源码/可执行文件/日志保留；没有将夹具失败描述为游戏故障，也没有静默忽略间歇失败。

本轮按计划内联复核，不称为独立审查。复核重点是执行凭据与命中区别、无原生异常后的额外归属调用、资源与模型缓存寿命分离、索引空间、完整身份和原结果保持。

## 检查点与后续

离线 **pe-6B1C5620**，SHA `7a13baa2543b1fa8218873334d8461db432a74875bb059f95df95be2eb8e3965`，包 `.superpowers/artifacts/task5-remote-brush/pe-6B1C5620/`。[机器核验](evidence/task5-brush-2026-12-12/verification-implementation.json)封存545个源文件、12项既有源变更和10个新文件，核对此前证据及文档快照。游戏仍为 **pe-6B1B8CFE**，SHA `37befde5a9adb7f118aa871e4e0623fef88a828b7cbbd3ccf863497ad430c055`；无部署、启动/注入、commit/push。

下一步处理 brush 点射线及 SOLID_BSP/root 的几何语义，再补实际 custom/hitbox/其他阻挡类型、客户端出口库存/PVS、缩短ray、实际消费者、C04、参与者选择和唯一提交。实际地图资源寿命与混合contents还待定向验证；无新游戏步骤，旧暂停采集队列不恢复。完整Task5、Task4实际消费者、历史准备失败与普通穿越/R08继续开放。
