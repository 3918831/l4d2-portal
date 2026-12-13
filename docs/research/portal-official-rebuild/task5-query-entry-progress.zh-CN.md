# Task 5：查询接入进度（2026-12-11）

**最新状态：** [持续来源与实际入口环境](task5-continuous-source-progress.zh-CN.md)为当前入口。Job10、Environment14、分析器9及Debug x86通过；旧148条采集继续可分析。pe-6B1BFB87仅离线封存，安装仍为pe-6B1B8CFE；无新游戏要求。源码持续来源已接线，但运行态重建/耗时和新entry-binding尚未验证。下一步动态阻挡、C04、实际参与者选择/提交；完整Task5仍未完成。以下有限生产者/待实采描述历史节点。


## 已实现的离线接入基础

`PortalParticipant` 管理完整 handle/serial、双域、map/pair、命令执行身份及栈式作用域。嵌套无效调用会遮蔽外层；Bind/Revoke、门版本 A→B→A、对象地址复用均不能恢复旧票据。没有把 command number 当作全局幂等开关，也没有读写玩家状态。

`PortalParticipantQuery` 同步连接既有静态 owner 和 Ground/Position 值算法。保留原 full hull、mask、过滤及当前域 world binding；未知来源和 TraceEntity 不冒充完整静态+动态结果。查询前后和回调返回后复检资格，失效结果拒绝发布。新增 `Owner::Current(version)` 及可选 `Callbacks::current`，使逐模型循环也能观察作用域撤销；仍只有原 owner 管理 native 模型。

实现与验证对应[首个单元计划](../../superpowers/plans/2026-12-11-portal-task5-query-entry.zh-CN.md)。8 组身份、9 组接线行为通过；相关 owner16、query20、consumer10 和原 scope observer 回归通过，Debug x86 构建成功。新测试最初因模块缺失失败，接线首次运行还发现测试误把 prop 的表面名写成 fixture 名；核对既有 `Attribute` 合同后改回 `**studio**`，没有改产品语义。[验证清单](evidence/task5-query-entry-2026-12-11/entry-verification.json)及 `.superpowers/sdd/2026-12-11-portal-task5-query-entry.zh-CN/` 保存原始输出。

用户允许聚焦本次行为和快速游戏迭代，所以没有重复旧采集、44,014/19,882 次原生回放或无关 Python 全套；关键身份、失败/退休边界和构建仍已核对。后续有界观察候选已交付，见下文；pe-6B197950 保留为稳定回滚基线。

## 已接线的真实游戏边界，待用户实采

已实现 `PortalParticipantProbe`：读取完整实体身份，观察原移动调用的完整请求，在同步作用域内执行新静态查询和值消费者，保存原结果与候选结果。它沿用已核验的根命令、movement actor、engine actor 和 caller RVA，独立于旧有限 Recorder 的 epoch/count。原游戏调用仍执行一次，候选不回填 native trace，不传送或修改 BSP。它要回答真实身份、线程、请求、属性及 owner 寿命是否正确接上，不能代替 C04/动态阻挡或实际 movement 验收。

先复用成功生产采集发布的不可变**值输入**；此阶段不把采集计数器或 recorder 开关变成产品参与状态。新采集、门修改、关闭或换图立即撤销该输入资格；正式持续生产者尚需后续完成。新消费者出现 native 不确定所有权时传播 restartRequired，不能另建 adapter 绕过 poison。

服务端新增身份边界已用 REA 核实：冻结 server SHA `278a48dbc2668d6a9e826b3ba47ce798e343b46d4f8b26eda30e8ccc72f1d3dd`，CTerrorPlayer/base player 表的 slot2 均指向 RVA `0x2c070`，函数返回 `this+0x3a0` 的 handle 引用。[服务端原证据](evidence/task5-query-entry-2026-12-11/server-handle-rea.json)。客户端 SHA `d2553cca3a63bdd844864f5fee2c20a233ab19dee816463a90857b95309982a2`，主表 `0x105b6494` 的 slot2 指向 RVA `0x42110`，叶函数返回 `this+0x178`。[客户端原证据](evidence/task5-query-entry-2026-12-11/client-handle-rea.json)。保留完整 DWORD，不猜位宽/截断索引；每次借用检查已认证模块的 accessor 槽和双读稳定性。源码 `server/baseentity.h:2944`、`client/c_baseentity.cpp:1375` 只建立 GetRefEHandle 的语义，不据此推定零售偏移。

### 对照条件与所有权

- 新观察器使用 **canonical world-and-props** 静态条件；实际原 filter/list 指针、原完整 ray/trace 单独记录，不延长其寿命，也不调用保存后的任意回调。列表请求保留实际来源，但规范化对照重新走原完整 trace，不能宣称列表候选和动态过滤已等价。
- Ground 接收实际 start/end/mins/maxs、mask、minNormalZ、完整 restore 和初始 trace；Position 使用实际 stationary ray、两次 mask 和本域 world 完整 handle。native ray 无意义的 W/padding 不作为 Position 重建比较条件，真实 XYZ、isRay/swept/axis 仍严格检查。
- `PortalProductionSnapshotLog` 从原生产序列化器提取，封存同一 owner 准备后的完整 post-bake 模型和 scene；写入/flush/commit 成功后才创建 native 模型。world binding 分域重新用已证 world-only 原 trace 与 accessor 读取，不复制对端 entity 指针。
- 30秒、最多96条，按域/调用点/近远与 hull 高度独立限额；start/stop 与 status 分开排队，同批 status 不会吞掉 stop。scope 返回后比较原缓冲区逐字不变；异常、门位/地图变化、超时或 stop 结束观察，按同一 owner 退休。native 不确定所有权传播到生产入口，要求重启，不换 adapter 绕过。
- 当前输入仍来自一次显式生产收集，不是完成的持续产品生产者；诊断中的域/门绑定由 start 的 entry 指定，也不意味着已实现产品参与者进入/退出选择。

### 交付与验证

[最终候选 pe-6B1AF443](task5-participant-candidate.zh-CN.md)，SHA `997572930854633952295ea490179c209792841fa683ec4775321cfbe5610e69` 已安装。中间 pe-6B1AF278 原包/身份保留，未代用户执行；最终包修正了连续 stop/status 的覆盖问题。两次各18项旧文件备份，283条既有证据记录核对；477个源码/测试/工具/project文件封存，稳定 pe-6B197950 DLL 另存 `stable-baseline/`。没有启动、注入、commit 或 push。

新增身份 reader5组、有限采样/命令6组、分析器5项通过；原消费者 x86 ABI 参数/一次原调用检查、movement scope 回归通过。最终 Debug x86 构建0错误/0警告。保留首次 Version 类型不匹配构建失败、missing-module RED、停止命令回归的 RED/GREEN。没有把这些离线结果视为游戏运行通过。[交付核验](evidence/task5-query-entry-2026-12-11/verification.json)记录实际 SHA、源码清单、原日志与备份。

当前需要用户按候选文档完成蓝、橙门自然移动。下次先归档新增日志，再核对真实双域/consumer 覆盖、原返回保持与资源平衡；有缺口按具体证据定下一步，不预先要求重复既有 Task4/A-B 验证。

## 保留的交付门槛

- Task 4 的实际 native 消费者项尚未闭合；本轮纯值 CompleteStatic/CompleteValue 不是运动替换授权。
- 两端动态阻挡、无刚体角色、原物理响应、C04 自然代理/无代理分支、唯一跨面提交和完整生命周期仍待接入。
- 旧准备故障、poison/restart 规则、普通预测纠错、signed fall/eye 资产及原证据继续保留。
- 当前持续推进到具体候选或真实依赖阻塞；需要用户游戏操作时再给构建身份、开始/动作/停止步骤。
