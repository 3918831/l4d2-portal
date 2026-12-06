# C04 第一轮分析：命令反馈与玩家代理缺失

2026-10-18。测试候选为官方机制分支 `bd6ae1b`，构建 ID `pe-6AD4B3BA`。本轮仅分析日志、目标二进制和探针代码；没有修改产品代码、重新构建或部署。BSP 分支仍为 `f32267b`。

**结论：两次 start 均进入命令处理，但因 controller 读值为零而拒绝采集；拒绝信息又被日志策略隐藏。此次没有获得 C04 回调采集结果，不能据此判定官方机制不可行。** 新的目标二进制证据说明，L4D2 玩家物理代理的创建受独立开关控制，原探针“代理必然已经存在”的前提需要修正。

输入为 `TestLog/官方原理复刻测试/C04/1/portal_l4d2_traversal.log`，1,589 行。原日志摘要、SHA-256、部署 DLL 身份与静态地址见[证据清单](evidence/c04-round1-analysis.json)，原始指令见[有界反汇编](evidence/c04-round1-shadow-gate.disasm)。

## 日志能确认什么

| 证据 | 结论 |
| --- | --- |
| 第 3 行加载 `J:\Games\Left 4 Dead 2 v2.2.4.3\L4D2_Portal.dll`，build ID 与候选一致；本轮复核部署文件 SHA 与候选一致 | 没有发现错载候选的证据；PE build ID 本身并不等同于运行内存的完整哈希 |
| 第 283 行 console-disable 成功，`targetCount=0`、`writesCompleted=0`、`carvingActive=false`；285–286 行状态为关闭 | 本轮基线没有使用 BSP 挖空；关闭命令没有改写碰撞模型 |
| 第 288 行 `active=0 installed=0 pending=0` | status 命令进入了处理函数，尚未开始采集 |
| 第 396、780 行相同的 `refused: binding unavailable`，`controller=00000000` | 两次 start 都执行了；均在发布 capture epoch 之前失败 |
| 没有 `started epoch=`，本次没有获得探针 JSONL | 移动诊断文本不能替代 C04 的 controller、solver 与查询事件数据 |

玩家虚表相对 server 为 `0x6973b4`，与 CTerrorPlayer 静态表一致；env 虚表相对 vphysics 为 `0x15fa30`，solver 子对象相对 server 为 `0x7fcfec`，也与既有定位一致。它们支持“已找到合理玩家及环境”的判断，但不能代替所有绑定项的逐项校验。

当前 `Pointer()` 将读取失败与有效空指针都转换成零，拒绝日志没有读取有效位。因此日志只能确认 **controller 读值为零**，不能单独证明读取成功且字段确为空。另一个细节是 `Install()` 先于 `Bindings()`：到达本次拒绝点说明安装函数已返回成功，不能将“未开始采集”表述成“hook 从未安装”。

## 无控制台反馈的两个确定原因

1. `src/Util/Logger/PortalFileLog.h` 已把 `PortalPhysicsProbe` 加入必须写文件的标签，却未加入允许控制台显示的摘要标签。`ShouldSuppressConsole()` 随后因 `ShouldCapture()` 返回真而屏蔽它。`LogInfo` 与本次拒绝使用的 `LogWarning` 都经过这条策略，所以 status、start 的反馈在文件里有，在控制台没有。
2. `src/Portal/PortalPhysicsProbe.cpp` 的 stop 路径只在存在活动采集时设置待保存状态。start 被拒绝后，`active=false`、`pending=false`，`Save()` 直接返回，也没有“当前未采集”的确认。因此仅修复日志显示策略仍不足以补齐 stop 的反馈。

用本轮三条日志原文直接调用生产头文件中的两个策略函数，稳定复现：

```text
record0 file=1 console=0
record1 file=1 console=0
record2 file=1 console=0
hidden_command_feedback=3 expected=0
```

复现程序退出码 1。命令为仓库根目录下 `.superpowers/sdd/c04-round1-analysis/run_console_feedback_repro.cmd`，临时源码和二进制留在该忽略目录。这个失败证据定位的是探针反馈缺陷，不是用户操作错误。

## 新发现：CTerrorPlayer 控制物理代理创建的开关

对本机 `server.dll`（SHA-256 见证据清单）的静态检查得到以下链路。下列地址均为 RVA；函数名称由继承虚表、指令行为和参考源码对应而来，不是目标 PDB 符号。

| 项目 | 目标证据 |
| --- | --- |
| 开关 | `sv_turbophysics_shadow`，对象 `0x84de50`，注册入口 `0x599a50`；注册时默认字符串为 `0` |
| 开关说明 | `players have physics shadows even when sv_turbophysics is 1` |
| 玩家初始化，虚表 slot464 | CTerrorPlayer `0x2ffe50` 检查此开关的 parent `+0x30` 整数值 |
| 值非零 | 跳入 CCSPlayer `0x241180`，再调用 CBasePlayer `0x170fb0`，后者调用 SetupVPhysicsShadow `0x170d60` |
| 值为零 | 调虚表 slot165，三层玩家表均指向 `0x16aa60`；该函数销毁 controller 并清零 `player+0x1dd8`，随后处理站立/蹲伏物理对象 |

因此，**目标 L4D2 确实存在不创建、并清理玩家物理代理的原生路径，而且相关开关的编译默认值为零**。这为本轮 controller 读值为零提供了有力解释，也增加了 `+0x1dd8` 字段定位的可信度。

但本轮没有采集开关的运行值，也没有观察初始化函数实际执行，故不能宣称它已经是此次会话的唯一原因。不要将参考 SDK 中 `sv_turbophysics` 的条件直接搬到 L4D2：这里直接控制 CTerrorPlayer 初始化的是 `sv_turbophysics_shadow`，必须分别记录两个开关。

## 对后续工作的调整

1. **移除可推动物理道具的测试要求。** 用户无需寻找或生成道具。这不取消后续出口侧实体阻挡要求；solver 没有样本时保留“未覆盖”，不能改成通过。
2. **先修探针反馈和入口，再安排下一次游戏测试。** start、stop、status、拒绝与保存都应可见；空闲 stop 明确说明没有正在采集的数据。
3. **允许“有效读取且没有 controller”的基线观测。** 模块指纹、玩家/env 身份、原函数透传和读取保护仍保留。区分“读取失败”“字段为空”“存在但身份不符”，不能简单删除全部绑定校验。后续各帧的绑定检查也必须理解该状态。
4. **补齐实际开关值及生命周期证据。** 在普通命令/帧阶段读取并记录两个开关和读取有效性；观察初始化、创建、销毁前后 controller/站立/蹲伏对象。仅发现创建函数不等于这些函数实际参与了本地玩家运动。
5. **据真实活动链路再决定接入点。** 若确认默认玩家没有 VPhysics shadow，则将 movement 的 hull/trace 约束与可选物理代理分开评估。是否需要启用或另建官方式代理，要经过独立实验，不能为了使探针启动而直接改开关或强制创建。

C02 的真实地图查询覆盖、组合 trace 语义和完整对象寿命，本轮均没有新增运行证明。既有 allsolid 反例继续保留。C04 尚未完成，也不进入原墙过滤、接触刷新或局部替代几何的写入实验。

本轮已暂停旧版采集步骤；在探针修正前重复同样操作不会补上所需证据。后续只需针对明确的缺口安排短测试。
