# Task5：root 坐标框架、BBox 与 BSP hull

**后续入口：** [root 物理与极小体积限制](task5-root-physical-progress.zh-CN.md)已推进普通 root solid6；本文及下列构建为历史检查点，微小 VPhysics 完整体积仍未完成。

日期：2026-12-12。接续[同 Owner 的 BSP 准备缓存](task5-bsp-owner-progress.zh-CN.md)，R01—R12 及总 Task5 目标不变。

离线构建 **pe-6B1CD291**，SHA `329912067436f2dd80b9871296e9a22361dd7ac502ccfbd9153d85d92a1a9533`；封存于 `.superpowers/artifacts/task5-root-frame/pe-6B1CD291/`，见[校验清单](evidence/task5-brush-2026-12-12/verification-root-frame.json)。游戏仍为 **pe-6B1B8CFE**，没有部署、启动/注入、commit/push 或新游戏要求。

## 源码与已有目标证据

参考树身份继续为 `c6e36f88f0ce10ee115451060d56d3efe0b46c82`。新树 `engine/enginetrace.cpp:1054–1133,1201–1296` 区分 BSP、BBox 与外层 root 指针设置；`game/shared/collisionproperty.cpp:468–480,536–562` 给出矩阵来源和服务器 SetSolid 设置 root 标记的条件。SetSolid 的子实体标记逻辑处于 `!CLIENT_DLL` 分支，不能将其泛化成已验证的客户端实体寿命。沿用现有 VPC/TERROR 路径映射，Portal 文件仍是机制参考。

旧树 shared `portal_util_shared.cpp:136–143` 将包装对象的 root 矩阵与门变换相乘；它不替代完整 hull 的适配证明，也不解决其 custom/hitbox TODO。

复用冻结 engine SHA `677bbdc3430879a3c2bf25bd3a181791f2286e540260c946425746456cd3ce2f` 的现有证据，本轮没有新 REA：

| 边界 | 已有证据及含义 |
| --- | --- |
| root getter | [outer Clip 汇编](evidence/task5-dynamic-2026-12-11/clip-collideable-abi.json)：RVA179ff0 的 slot17，ECX collider、无栈参数、EAX 返回可空矩阵指针，写入 Ray+40h |
| root BBox | [BBox 目标代码](evidence/task5-dynamic-2026-12-11/clip-bbox.json)：RVA178090 仅在非 isRay 且 axis 非空时进入父级坐标系；点路径不消费该矩阵 |
| BSP | [完整 transformed 边界](evidence/task5-brush-2026-12-12/brush-bsp-transformed-abi.json)：RVA150690 使用 collision origin/angles，不读取 Ray+40h；已有 root 点证据继续有效 |
| OBB | [getter 边界](evidence/task5-dynamic-provider-2026-12-11/remote-box-obb-getters-abi.json) 与本轮 180 组原生 root/普通对照共同支持继续使用 collision angles，root 矩阵不改变该组结果 |

这只复用/扩展已经验证的私有适配器，不按参考接口声明整批替换 SDK。

## 已实现的行为

root BBox hull 同步借用并复制父级矩阵，检查有限值、刚性旋转、原表/槽、指针和矩阵字节，调用结束后重新取得并比较。空指针使用普通世界轴 BBox；读取失败不发布结果，原生 getter 异常传播到同一 Source/Owner。带 studio 模型的 root BBox 沿用原 AddRef/BeginLock 和清理后验证，未增加 Owner 或物理模型。

BBox 的障碍角点由源码公式化简为 `CollisionOrigin + root.rotation * localCorner`，父级平移抵消；随后才施加门变换。**原生 root BBox 同时旋转查询盒体，而跨门适配保留原共同空间完整 hull。** 因而此处明确采用原完整 SAT 适配，不宣称与原生 root hull 全字段相等。胜出结果携带 `rootBBoxValue` 标记。点及微小 isRay 盒体遵循原 BBox 分流，不套用 root 旋转；微小非零 extents 仍完整保留。原 OBB 使用 collision angles。

root SOLID_BSP 完整 hull、root brush solid1/6 的微小 isRay 盒体接入同一 BSP 准备缓存和外层原生归属。BSP 路径不需要借用 root 矩阵。普通 root solid6 物理 hull 仍拒绝，不能把 BSP 的证据推广到缺失实现的 VPhysics 后端。原自定义 callback、hitbox 及其他未覆盖类型也未被开放。

## 验证、失败与适配差异

| 检查 | 结果与范围 |
| --- | --- |
| root BBox / 模型 Box / 实际 Backend 夹具 | 11 / 21 / 65 组；矩阵角点、空值/坏值/换指针、原 ray/mask、重复/缺失 callback、缓存阶段变化、完整身份和 sticky fault |
| BSP 缓存适配 / 原 Box / 普通 brush / BSP point / 原生包装 | 10 / 26 / 20 / 16 / 24 组通过 |
| 动态合并 / 现有分析器兼容 | 28 组 / 12 项通过；来源标记跟随胜出结果。分析器测试不代表新增准备/矩阵记录已完整可回放 |
| Debug x86 | 0 警告、0 错误；独立 `/W4` 夹具原有 C4324 对齐提示保留 |
| root BBox 几何 | 540 组独立角点投影对照，480 命中含 120 重叠、60 miss；最大 fraction 差 0.000191217，沿用原容差 |
| 原生几何控制 | 540 组零容差引擎 helper 对照，其中 135 组 tiny 明确改用非 isRay 的诊断控制；不是 540 组原样 native trace 相等 |
| 原生 root 语义 | 180 组 raw root BBox，90 组点/tiny 与适配相等；非点中 40 组差异单列为保留完整 hull 的适配差异。另 180 组原生 root/普通 OBB 对照一致 |
| BSP | 72 组独立未旋转直接原生对照（36 root、36 普通）；972 组同算法缓存传递控制（486 root、486 普通），756 命中、92 生成面；不能当成 972 组独立几何 oracle |

一次缓存准备，1045 次 BSP callback。helper 的合计受控归属调用为 1734，包含 Box 和 BSP；不是 BSP 单项计数。最终运行恢复自有进程 BSP 全局表并逐字节核对。产品不修改原生 BSP 表。真实父级/实体/地图/cache 寿命仍未由受控夹具认证。

新 root 测试先在旧实现的拒绝条件上失败，原源码/exe/log 已保留。首轮 native 比较又在第 50 例 tiny 盒体失败：期望 fraction `0.457166953376`，原 helper `0.457169920206`；仅清零 offset 不变，仅切到 hull 标志后为 `0.457166969776`。135 组原 tiny helper 与零体积点 oracle 相符，其中 10 组与完整体积期望的差异超过固定阈值。最终测试将原点分流观察与完整 hull 诊断分开保留，产品没有修改 ray 标志或容差。两次失败的二进制/输入/源码以及最终通过运行均在 `root-frame/` 工作目录。

原 Python 分析器命令选错文件名导致零测试，日志保留；纠正文件名后 12 项全部通过，没有把零测试当成功。按 inline 约定做独立自查阶段，无代理审查。

## 下一步与边界

下一单元先调查 root solid6 的物理后端，再继续实际 custom/hitbox/其他阻挡类型、client 出口/PVS 完整性和宿主缩短 ray。沿用当前 Source/Owner、已证借用及冻结 engine/VPhysics 边界，不能因 root 盒体通过便开放其他类型。

游戏候选前还需动态原始模型/矩阵输入持久化及准备记录分析，并确定实际寿命、耗时和生成面材质响应的判别场景。当前不请求进游戏、不重复旧采集。完整 Task5、C04、参与者选择/唯一跨面提交、实际消费者/回填、Task4 实际消费者、历史准备失败及正常穿越/R08 仍开放。
