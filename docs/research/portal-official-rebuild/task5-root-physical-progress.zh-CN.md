# Task5：root 物理查询与极小体积限制

**后续入口：** [物理值几何与微小体积入口](task5-physical-value-progress.zh-CN.md)已完成值凸包准备与静态/生成消费者保护；本文构建为历史检查点。完整 tiny 物理查询仍未完成。

日期：2026-12-12。接续 [root 坐标框架](task5-root-frame-progress.zh-CN.md)。R01—R12、同一 Source/Owner、完整体积和原普通运动约束不变。**普通 root solid6 物理路径已接入；极小非零 VPhysics 查询仍未完成，现明确返回不可用。**

离线构建 **pe-6B1CDC72**，SHA `e8f7db7d2f79333e89dc3d8d0f8a6adfb54103a2c8532f13abedbecca9339dbe`；包位于 `.superpowers/artifacts/task5-root-physical/pe-6B1CDC72/`，见[校验清单](evidence/task5-brush-2026-12-12/verification-root-physical.json)。安装版 **pe-6B1B8CFE** 未变。本轮没有部署、启动/注入游戏、提交或推送，也不请求新采集。

## 源码、目标证据与分支

L4D2 参考快照仍为 `c6e36f88f0ce10ee115451060d56d3efe0b46c82`。沿用已核实的 engine/TERROR、client/server 构建入口；Portal shared 实现为机制参考，不是 L4D2 已编入的类。

| 边界 | 事实与证据 |
| --- | --- |
| 宿主 VPhysics 分流 | `L/engine/enginetrace.cpp:904–1050`：无模型经 PhysicsObject/GetCollide；studio 在 header/cache 与 support level 下选择 Legacy/Physics2；brush 的 isRay 转向 BSP，普通 hull 才使用物理模型。root 指针由外层 Clip 设置。 |
| 微小体积分流 | `L/public/cmodel.h:95–102`：`extents.LengthSqr() < 1e-6` 设置 isRay，非零 extents 仍保存在 Ray 中。这不是“体积精确为零”。 |
| Portal 对照 | `P/game/shared/portal/portal_util_shared.cpp:136–143` 合成包装对象的 root 变换；不能据此假设 L4D2 的每个后端都消费该矩阵。其 custom/hitbox TODO 继续保留。 |
| Legacy 后端 | 冻结 VPhysics slot36 wrapper `0x81430` → `0xa9530`；[完整核心汇编](evidence/task5-brush-2026-12-12/root-physical-root-legacy-abi.json)读取 ray 的 start/delta/offset/extents/isRay，不读取 axis+40h。 |
| Physics2 后端 | slot32 wrapper `0x814f0` → `0xa7d30`；[完整核心汇编](evidence/task5-brush-2026-12-12/root-physical-root-physics2-abi.json)同样不读取 axis，并在 isRay 时清零盒体支持形状的 extents/radius。 |
| 下层输入闭合 | [segment 边界](evidence/task5-brush-2026-12-12/root-physical-root-segment-abi.json)的 `0xa48f0` 只取得构造的 start 和三个 delta 浮点数，不再接收完整 Ray。两个核心到真实 RET 的汇编用于核查，不把 wrapper 伪代码的末尾调用假设当成完整控制流。 |

`L/`、`P/` 分别指两棵参考树的 `src/`。VPhysics SHA 为 `fb67731de574e015cfcbd5c2544098f4a2305695bbcd3c529356bc22890323bf`；engine SHA 为 `677bbdc3430879a3c2bf25bd3a181791f2286e540260c946425746456cd3ce2f`。原后端源码缺失，故只对这一剩余问题新增 7 份 REA 记录；复用的 21 份与新增记录合成 [28 记录快照](evidence/task5-brush-2026-12-12/root-physical-vphysics-root-snapshot.json)，会话已关闭。没有重新冷分析既定 engine ABI。

## 最终实现及未采用的尝试

无模型、studio 和 brush 的普通 solid6 root 查询继续使用原碰撞模型/碰撞姿态与门变换。私有代理去除对物理后端没有几何作用的 root 标记；不借用原 root 矩阵，不增加 native 调用边界或物理模型分配。原 handle、shape/pose/table 前后检查、完整 mask、缓存 AddRef/BeginLock 与清理后检查、同 Source/Owner 的 sticky fault 均保留。源码接口声明没有被整批替换。

本轮曾实现同步内部 Ray 副本，仅将非零 isRay 改为 hull 并通过已证 `engine178d70` 执行。11 组受控边界测试、字段来源传递和 Provider 夹具均通过，但独立几何对照随后失败：**无模型和 studio 各 1,056 组中有 42 组接触字段差异**，命中/重叠分类无差异。最大 position 差 `0.0126953125`、normal 分量差 `0.718025208`、plane distance 差 `289.04007`。部分微小盒体法线长度也不是 1。没有提高容差或归一化法线来掩盖差异。

进一步用同一模型、手工设置合成后的 collision pose、显式 full-hull Ray 直接调用原生外层 Clip，264 组与尝试路径逐字节一致；42 组 baked-model 字段差异仍在。这将问题缩小到原生微小盒体在不同模型表示/姿态下的行为，不是代理独有错误。不能用“与同一原生调用相同”取代独立几何验证。

因此该尝试及临时 `physicalHull` 标记已从产品代码撤回；585 个输入源文件封存在 `root-physical/rejected-force-hull-sources.zip`，原失败 helper 源码、exe、输入哈希和日志保留。最终 `PortalDynamicPhysicalVolume.h` 在无模型/studio 入口拒绝非零 isRay 体积，以及平方长度低于 `1e-6` 的非零体积；手工改 isRay 也不能绕过。返回明确 `volume-unavailable`，不发布 clear/hit，不改变原 ray，不把普通不支持状态标记成 native fault。精确零体积点和普通 hull 路径继续保留。该限制不是完成极小体积功能；完整支持仍为 Task5 必做项。brush tiny 仍走此前的完整 BSP 值查询，不改成这次未通过的物理分流。

## 验证结果与边界

| 检查 | 最终结果 |
| --- | --- |
| 新体积/root 合同 | 12 组：root 原 getter 不调用、原 ray/mask 保持、非零体积不可用、精确点保留、shape 变化、getter/native fault 与 studio 未决持有传播。 |
| 既有适配器与实际 Backend 夹具 | physical 17、studio 23、brush 21、BSP cached 10、Provider 67、native wrapper 24、动态合并 28 组通过。 |
| 无模型物理几何 | 792 组变换/792 组独立 baked 对照：720 命中含 288 重叠、72 miss，396 组带 root；另 264 个 tiny 请求明确不可用，不计作几何通过。 |
| studio 物理几何 | 同为 792/792、720 命中含 288 重叠、72 miss，396 root；另 264 tiny 不可用。24 组受控 Physics2 分流、缺资源和内容排除保留。 |
| brush 物理几何 | 936/936：810 命中含 288 重叠、126 miss，468 root；12 mask 检查含 HITBOX，4 组受控 Physics2 选择。 |
| root 原样原生观察 | 在独立 helper 中以 5 种 root 指针/矩阵、4 种姿态、4 种体积和 11 条路径比较，880 组原生 root/普通结果逐字节一致。另 220 组 tiny 点/hull 对照中 120 组不同，单列为体积丢失观察。 |
| 资源与构建 | 三个最终几何 helper 各 13/13 模型释放；最终自有全局恢复并核对。Debug x86 0 警告/0 错误；standalone `/W4` 原有 C4324 对齐提示不隐瞒。 |

普通 no-model/studio 最终最大 fraction 差 `2.68220901e-7`、position `6.10351562e-5`、normal `3.24845314e-6`、distance `0.000595092773`；brush 分别为 `1.10268593e-6`、`0.000282287598`、`3.24845314e-6`、`0.000701904297`。沿用原阈值，仅说明所测形状/姿态的对应，不是所有数值尺度的证明。

Provider 初次新测试将不符合 Ray 约定的 `isRay=0` 微小输入误认为会到达 native adapter，实际被原上层 `invalid-request` 拒绝；诊断日志/exe 保留。修正夹具分别验证上层拒绝和直接 adapter 限制，没有放宽产品校验。移除实验字段后的单个旧测试编译错误、helper 路径引号错误和日志名冲突保护也记录在工作目录，未算作产品回归或成功实验。

归属、实体列表、studio header/cache 和 Physics2 geometry 仍含受控夹具。实际游戏实体/模型寿命、真实 Physics2 几何与混合 contents 全轨迹并未由这些结果认证。没有游戏性能新结论，没有更改 render budget。

## 下一步

1. 优先复用 [Task4 已证凸体提取](task4-static-calibration-progress.zh-CN.md)和 `PortalStaticNative::Extractor`：VPhysics slot30/55、独立 polyhedron 分配/析构已有证据，不应从未核对的 `CreateQueryModel` 声明重新猜 ABI。先核对动态 CPhysCollide 的可复制几何、每凸体内容/表面及数值精度，再以独立完整体积 oracle 验证微小物理查询。
2. 准备、缓存和失效继续归同一 Source/Owner；对象指针相等不证明形状未改变，不能把静态 prop 寿命合同直接套到动态对象。不得将整个模型提取放入每次 movement trace。
   同一 VPhysics 后端也被静态/生成模型查询使用；下一单元须一并审计这些消费者的 tiny 输入。本轮动态入口的拒绝不代表整个查询服务已解决微小体积问题。
3. 随后继续实际 custom/hitbox/其他阻挡类型、client 出口/PVS 完整性、缩短 ray 与实际消费者。游戏候选前补齐动态模型/矩阵输入持久化及准备记录分析，另行明确寿命、耗时和材质响应的判别场景。

完整 Task5、C04、参与者选择/唯一跨面提交、Task4 实际消费者、历史准备失败和正常穿越/R08 均保持开放。无需重复旧采集。
