# Task5：同 Owner 的 BSP 准备缓存与原生外层归属

日期：2026-12-12。接续[完整 BSP 值查询](task5-bsp-query-progress.zh-CN.md)，目标和 R01—R12 不变。

离线构建 **pe-6B1CCCE9**，SHA `0a89f1ffef8d7b819121810a1204db654a02bc669e01aa4d875fffe6933959cc`。封存于 `.superpowers/artifacts/task5-bsp-owner/pe-6B1CCCE9/`，完整校验见[清单](evidence/task5-brush-2026-12-12/verification-bsp-owner.json)。游戏安装版仍为 **pe-6B1B8CFE**、SHA `37befde5a9adb7f118aa871e4e0623fef88a828b7cbbd3ccf863497ad430c055`。没有部署、启动/注入、commit/push 或新游戏要求。

## 源码与寿命合同

新树 `engine/cmodel.cpp` 的 `CM_LoadMap/CM_FreeMap` 与 `cmodel_bsp.cpp` 的载入/销毁规定 inline 碰撞数据的地图寿命。`game/shared/portal/portalsimulation.cpp:229` 的 `MovedOrResized` 和旧树 shared `PortalSimulation.cpp:200` 的 `MoveTo` 均在门变化后清理再重建。沿用已有 VPC/条件分支映射；Portal simulator 是机制参考，不声称它在 L4D2 游戏目标中启用。

`PortalProductionSource::InputCurrent` 检查发布版本、地图代、门姿态及活动 BSP 修改；现有 Environment 继续拥有唯一 native Owner。新增 `PortalBrushModelCache` 只持有不可变值和不可解引用的资源比较字节，不增加物理模型 Owner。查询前后重新取得有界资源标识；已有 getter、BSP 表、outer Clip 与完整 handle 边界全部复用，没有新增 REA/零售 ABI 推测。

这是同线程、同 Source/Owner/map 的寿命合同。资源地址/计数相同并不能发现其他插件未通告的原地载荷修改，也不能锁住并发卸载。缓存不得被当作这种保护；当前测试没有认证实际游戏地图寿命。

## 已实现的接线

- 查询只登记缺失 inline 模型或使用缓存，不进行 `Capture/Prepare`。默认最多 16 个模型槽；超额返回不可用，失败槽在该 Owner 退休前不逐帧重试。每个模型仍受原快照和查询预算限制，不截断几何后宣称完整。
- participant `Frame` 在命令/消费者作用域外最多准备一个模型。Owner 退休、重选、输入换代和 poison 撤销旧资格；重入期间不能发布旧结果。缓存准备与值查询不创建任何 native 物理模型。
- 非 root 的 SOLID_BSP 完整盒体，以及 brush solid1/6 的微小非零 point-flagged 盒体，接入缓存值查询。普通零体积点和 ordinary solid6 hull 保留原 BSP/物理适配。root hull 与原 custom callback 继续明确拒绝，未通过清掉 root 标记冒充支持。
- 自有同步 custom collider 在已证 outer Clip 内返回共同空间几何和临时材质字符串；外层继续执行实体归属。检查 callback 恰好执行一次、没有回退 getter、原 ray/mask、前后形状/资源/资格与完整 handle；输出复制材质后清空借用指针。
- `BspEvidence` 随最终胜出的动态命中传递：是否采用 BSP 值适配、是否为生成面、contents/contact brush 和 feature kind。JSONL 保留这些标记。生成轴仍采用 first-saved-face 材质适配，不宣称原生面对应或材质响应已认证。

准备记录含 index、状态、载荷字节数、耗时、frame 和时刻。准备帧占用采样额度，结束后重新计算 250ms 冷却，不改变样本数量和域轮换。含首次日志 flush 的工作超过 50ms 后停止诊断。**这是完成后的停止条件，无法中断正在执行的几何计算或磁盘提交；不是防 freeze 的硬超时，也没有游戏性能验收。**

## 验证与原失败

| 检查 | 本轮结果 |
| --- | --- |
| 缓存 / Environment 缓存接线 | 11 / 4 组；重复查询无几何载荷重读，容量/失败记忆、资源变化、重入、线程、退休/换代/poison |
| 缓存 BSP 原生适配 / 实际 Backend 夹具 | 10 / 64 组；pending→准备→完整值，完整身份失效后拒绝 |
| Environment / 普通 brush hull / 原 BSP point / 原生包装 | 16 / 20 / 16 / 24 组 |
| 动态值合并 / 采样调度 | 27 / 12 组；胜出命中保留适配来源，准备帧不叠加采样 |
| 现有 participant 分析器兼容检查 | 12 项；不等于新增准备记录的完整分析器验收 |
| Debug x86 | 0 警告、0 错误；独立 `/W4` 夹具原有 C4324 对齐提示保留 |

冻结 engine 的独立 helper：**36** 组未旋转完整 hull 与直接原生 BSP 对照通过；**486** 组旋转/tiny 检查通过缓存→外层原生调用→字段与身份归属，其中 378 命中、46 生成面。后 486 组使用同一 BSP 值算法作几何期望，**不是独立几何 oracle**。一次模型准备，523 次缓存 callback（含一次 pending），434 次受控归属调用；原 helper 全局表恢复并逐字节核对。受控归属槽不能替代真实游戏实体生命周期证据。旧 367 原生几何/744 独立几何对照保留，本轮没有重跑或重记为新增结果。

工作目录 `.superpowers/sdd/2026-12-11-portal-task5-query-entry.zh-CN/bsp-owner/` 保留测试缺接口 RED、初始测试字段名编译错误、BSP 来源标记丢失的实际断言 RED、旧提供者“不进入外层 Clip”断言及失败 exe。最后一项是完整 SOLID_BSP hull 旧拒绝预期，不是原生几何回归；已改为检查 pending，并新增准备后成功/handle 失效用例。自查补上准备帧额度；首次未加该额度的构建 pe-6B1CCBF1 与源码差异也保留。无独立代理审查，按当前 inline 约定自查。

## 下一步与未完成范围

继续 root hull/root BBox 的坐标框架及必要 native 边界，实际 custom/hitbox/其他阻挡类型、client 出口/PVS 完整性和宿主缩短 ray 语义。复用已有 root 点控制和冻结引擎证据，不重做已经完成的映射。

下个运行候选之前还需准备动态模型原始值的持久化/完整准备记录分析，以及针对实际寿命、预算和生成面材质响应的判别问题。当前准备记录只有诊断摘要，不足以单独重建实际模型输入。C04、参与者选择、唯一跨面提交、实际消费者/回填、完整 Task5、Task4 实际消费者、历史准备故障及正常穿越/R08 均保持开放。当前无须用户进游戏。

2026-12-12 后续：[root 坐标框架单元](task5-root-frame-progress.zh-CN.md)已补齐 BBox/OBB 与 BSP hull/tiny 接线；上文 root 未开放描述是本检查点历史状态。root 物理 hull、实际其他类型/消费者与全部运行门槛继续开放。
