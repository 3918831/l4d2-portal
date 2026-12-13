# Task 5：Tube 差异归因与输入发布寿命（2026-12-11）

本轮完成三条待查差异的隔离归因，并把不可变输入的发布寿命从有限收集器中提取。没有更改碰撞几何、原生容差或玩家运动；未部署、启动/注入游戏、提交或推送，也没有新游戏测试要求。Task5整体、Task4实际 native 消费者项、动态阻挡、C04及历史准备失败继续开放。

## 三条差异的结论

复用[原采集](task5-participant-capture-analysis.zh-CN.md)的两份 participant JSONL 和生产 JSONL。两侧模型/校准值与生产快照逐项一致；用封存的 post-bake 值重建模型，不能再次变换 remote。实际请求的旧游戏地址只用于比较，不解引用。已验证的 `VPhysicsCollision007` adapter 在隔离进程执行，没有加载 engine/client/server。

- **124/124** 实际静态请求复现采集结果。比较规范化本域 entity/surface 指针和浮点正负零，其余 trace 字段、selected、surfaceName、remoteRelevant 保持一致。
- 橙门 seq41、42、49 均来自同一位置，实际命令号6666；选中同一个 Tube 模型322。它包含24个凸片，不是丢失了其余轮廓。
- 原墙面 y=3680；已校准 collision 平面 y=3679.96875；Tube 前面 y=3679.978759765625；盒体前缘 y=3679.95166015625。盒体距 Tube 前面约 **0.02710** 单位。直接 native 结果是 fraction=0、startsolid=false、allsolid=false，符合导向体仍可获选的条件。

| 对照（仅隔离实验） | seq41 / seq49 | seq42 |
|---|---:|---:|
| 原始 Tube 请求 | fraction 0 | fraction 0 |
| 完整查询中仅排除 Tube | 约0.02832856，原墙面 | clear |
| 起点离 Tube 再远0.125 | 约0.20032379 | clear |
| 仅改为背离墙面的移动分量 | clear | clear |
| 同位置静止盒体 | clear，无重叠 | clear，无重叠 |
| 仅将 Tube 向墙后平移0.03125 | 约0.04492113 | clear |

原墙 oracle 的 fraction 为0.028328612。去掉 Tube 后，其余命中字段完全一致，仅 fraction 有约5.2e-8的舍入差异；对照 harness 只允许该字段≤2e-7，未放宽端点/法向/表面/solid。clear 对照不比较宿主留下的无效表面 scratch。所有原始 words 均保留。

**归因：** 薄 Tube 的前面位置与原墙面不同，叠加所测 native 近接触行为，使这三个边缘请求提前获选；seq42尚未触及洞内区域，仍可有导向体接触。间距对照得到约1/32的接触提前量，这是当前输入的 native 观察，不能外推为所有形状/求解器路径的保证。此处没有发现错签名、快照串用或输入损坏证据。参考实现也允许非 startsolid 的零 fraction Tube 命中，所以不删除导向体、不平移产品几何、不扩大产品容差。它们没有写回本次玩家移动；未来正式参与选择/边缘手感仍需验收，不能仅凭本实验保证无粘滞。

源码依据：固定新树 `c6e36f88f0ce10ee115451060d56d3efe0b46c82`；`game/shared/portal/portalsimulation.cpp:57–59,2099–2105,2176–2187` 的 tube offset/depth/凸片，`portal_util_shared.cpp:626–635` 的非 startsolid 获选规则；旧树同文件约2049、2124及util:619–628交叉一致。两树 Portal VPC 路径和 L4D2 host 差别沿用[查询合同](task4-static-query-contract.zh-CN.md)，不把它们当作零售 L4D2 自带的 Portal movement。宿主原墙 trace 的近面处理参考新树 `engine/cmodel.cpp:1202`。

本轮隔离执行 **42,976** 次模型查询（包含15条单模型对照），模型 **811/811** 释放。最初 harness 70/124 是日志域1/2与值域0/1转换遗漏；修正测试适配后124/124。保留首次日志，不将它标成产品 RED。第一轮依赖核验还发现旧清单仅固定vphysics，没有tier0/vstdlib的对应项；实际按冻结vphysics SHA核对，并记录本轮加载的依赖身份，没有冒称三者都有旧认证。

## 独立输入发布

新增 `PortalProductionInput::Store/Ticket/Lease`，接入 `PortalProductionProbe` 与 `PortalParticipantProbe`：

- Begin 撤销旧 publication，给本次收集分配新 revision。延迟返回的旧 Ticket 不能提交到后来的地图/门版本。
- Publish 深拷贝值，检查发布身份、双侧完整种类、测量轮廓和校准姿态。几何内容的完整认证仍属于生产 Build/Owner，不由发布槽替代。
- Lease 可以留存旧值作为证据；Current 必须检查发布实例、revision和本次实时地图、两门姿态及线程。shared_ptr仍存活不等于仍可查询。
- 模块实例身份由独立共享控制块区分；跨Store、同地址销毁重建及A→B→A均不能复活旧Lease。Poison跨收集/换图保持。
- 原有开门/关门、生产start/stop、换图和native失败撤销点保留。实时检查不再读取旧收集的active/calibration。原生owner、输入落盘顺序、查询和采样配额不变。
- 地图名在Begin复制一次，实时Context只同步借用，避免每个模型的资格检查分配字符串。
- 校准的double偏移回算按实际Vector/QAngle的**同一float值**核对；一个真实float步长的位移仍拒绝。实时Context与版本比较仍严格，未引入碰撞epsilon。

对应源码职责沿用 `CPortalSimulator::MovedOrResized/ClearEverything` 的换代/重建逻辑；此模块是宿主侧的值寿命适配，不声称复制了其实体归属和物理接触实现。当前输入仍由显式有限收集产生；**自动持续收集、正式参与者选择、owner与入口的产品关联、动态阻挡和native结果回填尚未完成**。

## 验证与交付

新增发布槽最初缺模块RED，随后10组通过；补充地图名借用寿命和float回算边界后，后一边界先复现断言失败再修正，最终**12组通过**。Participant身份8组、同步查询接线9组、分析器7项通过。Debug x86最终构建0错误/0警告；standalone测试保留已有对齐结构的C4324警告。只执行相关验证，没有重跑旧广泛采集或无关原生回放。

离线构建 **pe-6B1BF347**，SHA `7660d624b9e05bd32b032b9565993bb826d94d04e6a25bf1d78dcb67f0ea7c53`，保存于 `.superpowers/artifacts/task5-input/pe-6B1BF347/`，包含DLL/PDB、484个源码/测试/工具文件的zip和回执。**未安装**。游戏目录仍为减负版 **pe-6B1B8CFE**，SHA `37befde5a9adb7f118aa871e4e0623fef88a828b7cbbd3ccf863497ad430c055`；其性能效果仍未实机复测。

[本轮核验与精确对照](evidence/task5-tube-input-2026-12-11/verification.json)记录386项既有证据/原日志/备份/引用/模块核对。原native输出、首轮harness失败、RED/GREEN与构建输出保存在 `.superpowers/sdd/2026-12-11-portal-task5-query-entry.zh-CN/tube/`；这些本地资产不在Git中，禁止清理。

## 下一接入点

不再为这三条已解释的Tube差异要求整轮重采。继续从独立发布槽接入持续静态收集/入口绑定，并按既有C05映射接两端动态实体过滤、类型分派与结果合并；需要新的native边界先复用证据或用REA补证。动态和C04齐备前，静态Complete不得物化为完整玩家运动结果。届时只有新的具体运行问题才形成候选和开始/动作/停止说明；本轮无需用户进游戏。
