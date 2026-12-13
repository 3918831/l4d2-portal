# Task5：带模型BBox/OBB缓存范围（2026-12-12）

普通BBox/OBB的studio模型路径已接入[既有缓存借用](task5-remote-studio-progress.zh-CN.md)。提取 `PortalDynamicModel.cpp`，统一模型绑定、引用/帧锁、原生材质核对与故障传播；studio VPhysics复用同一范围。没有新增ABI猜测、第二个owner或游戏写入。

## 实现合同

- 捕获原model指针/type及uint16 studio句柄，与bounds、碰撞姿态、flags、handle、函数表一起复核。缓存加载后、查询开始前重读形状；清理结束后再次核对。模型句柄变化不能因model指针相等而漏过。
- 保持原BBox忽略视觉角度，原OBB组合碰撞角度；完整原ray/hull/mask不变，沿用已验证的重心盒体和归一化SAT。
- studio contents包含mask时必须实际执行一次代理几何回调；排除时必须执行零次。只收到fraction=1，不能证明原生查询已执行。
- 原引擎继续填写命中的header contents、`**studio**`、surfaceFlags=0及完整16位surfaceProps；新逻辑核对结果，不补写材质来掩盖错误。支持缺失、异常、普通拒绝均不覆盖调用者输出。
- 原生不确定持有继续沿SAME Source/Owner要求restart，保留已有三项持有诊断。显式Flush/reload和异步借用仍不受这些引用/帧锁保护。

源码依据为活动宿主 `engine/enginetrace.cpp:1201–1295`：studio mask筛选先于custom回调，custom返回的默认surfaceProps=0允许原生studio材质填写。这里的custom回调属于我们对普通BBox/OBB的几何适配，不代表原实体自带custom/hitbox/root路径已经支持。复用已冻结的model字段、getter、MDLCache和Clip调用证据；本轮未打开REA或新增原生边界。

旧Box测试中仅由stub返回“studio-material”的一组检查已替换为“未绑定缓存必须拒绝”，其原源码保存在前一封存包及本轮before目录。新增完整正向测试和原生元数据对照接替该覆盖，没有把旧mock结果当成实际模型寿命证明。

## 检查结果

| 检查 | 结果 |
|---|---|
| 带模型盒体 | 17组；BBox/OBB、完整mask/材质、命中/miss/排除、消费次数、缺失header、引用饱和、加载/释放/查询中变化、线程与故障 |
| 同步提供者 | 53组；新增同域完整身份、模型盒体材质、serial变化和同Owner缓存清理故障 |
| 相关回归 | Box26、studio22、无模型物理17；缓存20/原生包装24/分析器12沿用上次未修改边界的证据 |
| 冻结engine模型对照 | 486带模型查询/486无模型对照，432命中含108重叠、54 miss；除预期不同的材质/contents外，trace字段差异0 |
| 原生模型元数据 | 432命中全部由实际engine正确填写；另有mask排除1、缺失header拒绝1。缓存夹具refs恢复3、locks恢复0，无新物理模型分配 |
| 共享范围后的studio物理回归 | 396变换/396独立预变换对照，分类和字段失败0，13/13释放；6例受控Physics2分派保持 |
| Debug x86 | 0错误、0警告 |

486组模型对照用于隔离新增缓存/元数据行为：两边沿用同一个已验证盒体几何算法，**不是新的独立几何oracle**。原[独立BBox/OBB几何证据](task5-remote-box-progress.zh-CN.md)仍保留。测试只在自有helper进程内加载冻结游戏库；header/cache/归属为受控夹具，不能证明实际游戏MDL缓存寿命、客户端库存或C04。所有原ray保持，helper的模型加载器绑定会恢复，产品没有修改该全局。

缓存未取得时的RED、提供者stub没有消费新模型回调的RED及通过日志都保留于 `model-box/`。原生运行脚本拒绝了与单元测试同名日志的覆盖，随后使用独立native日志名；没有丢失或冒充运行记录。内联复核确认共同范围只统一寿命/材质处理，几何、两域身份及故障边界保持各自职责。

## 检查点与下一步

离线 **pe-6B1C4A89**，SHA `1acbac1b0675a0d7d74341a889c5dd6b7a21e6c5e8512debcf4103df4a7ee63b`，包 `.superpowers/artifacts/task5-model-box/pe-6B1C4A89/`；[机器核验](evidence/task5-model-cache-2026-12-12/verification-model-box.json)记录本轮与所有此前证据身份。安装版仍为 **pe-6B1B8CFE**，未部署、未启动/注入游戏、未commit/push。

继续brush/BSP模型、原custom/hitbox/root及其他实际阻挡类型，核对其完整hull语义和所需原生资源范围；不能用默认BBox吞掉未支持类型。客户端出口数据/PVS、缩短ray、实际消费者回填、C04、参与者选择与唯一提交仍属于完整Task5。Task4实际消费者、历史准备失败和普通穿越/R08也保持开放。当前无新游戏要求；运行时问题明确后再提供具体候选与操作。
