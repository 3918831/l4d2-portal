# M1/M2：穿越连续性链路

初稿：2026-10-11；更新：2026-10-18。目标是找清状态在哪一层首次失真，并将已验证修复带入新方案。

## 2026-10-18：已知根因收口与迁移契约

**地—墙穿越的持续粘滞已在 BSP 基线阶段性修复。** 依据为[有符号 fall 技术资产](../../portal-signed-fall-continuity-technical-asset.zh-CN.md)、[第 27 轮 A/B](../../portal-floorwall-test27-fall-write-ab-analysis.zh-CN.md)和[第 28](../../portal-floorwall-test28-baseline-regression-analysis.zh-CN.md)/[29 轮回归](../../portal-floorwall-test29-candidate-acceptance-analysis.zh-CN.md)。本轮已按职责承接功能适配、发现依赖和机制/测试资产，详见[迁移记录](continuity-adoption.zh-CN.md)。确定性测试与构建通过；未部署或进行官方分支游戏回归。

```text
实际速度已正确旋转
  → 服务端 fall 保留入口峰值，客户端按出口竖直运动刷新
  → m_flFallVelocity 预测误差持续出现
  → 原生预测纠错 ResetLatched 反复重置 origin 历史
  → 插值区间丢失、选样夹取不变
  → 画面延迟停滞

合法阶段的 signed fall + 原生通知 → 状态一致 → 持续误差链消失
```

第 27 轮严格同门位正常落地子集，A 为 72/72 空中 cmd 不一致、68 次延迟 Reset、158 条 origin 夹取不变；B 为 40/40 一致、延迟 Reset 0、47 条 origin 正常变化。第 29 轮又有 87/87 同 cmd 空中一致、342 次通知/写入/读回、零拒绝、101/101 延迟 origin 正常变化，并有正常作用域内 335 次 3500 提交。各数字是限定窗口/样本，不能当作所有帧或任意几何保证。用户反馈粘滞消失；普通落地伤害有人工回归，不代表精确伤害公式等价证明。

这项发现补齐了原计划遗漏的状态层：连续性不仅涉及 origin、velocity 和 eye，还涉及参与预测比较的 fall。参考 `shared/gamemovement.cpp:4603`、`server/player.cpp:3864` 和 `public/networkvar.h` 给出 signed fall 与通知语义；实际 L4D2 两端都有 max 保峰，差异出在此前的更新阶段。不能由 origin 历史被清推断 origin 自身报错，不能由本次差异推断 server PreThink 整体缺失。

新路径必须遵守以下契约：

1. 先确定原生状态生产阶段。若新路径已正确刷新 fall 并完成通知，用同 cmd/同阶段证据确认后保留原生责任；不重复安装现有 adapter。若仍有差异，才重验精确 caller、完整 ABI/指纹、datamap/实例身份和命令 scope。
2. airborne 的 fall 保留 `-MoveData.z` 的符号，出口向上时不能清零或取绝对值。适配写入执行原生通知→存储→按位读回，任一能力失配即拒绝，不裸写固定 offset。
3. 现有适配只在本地成功 Teleport 后生效，受提交命令和 epoch 约束；落地、非 WALK/死亡、身份/场景失效停止。新提交替换旧 epoch，普通无门下落不接管；详细日志关闭不影响功能。
4. 保留正常 Reset；首 tick/落地纠错可以合法存在。新视图问题先关联预测字段误差、Reset 来源、origin 选样、Portal eye 和最终视图，再定位首次差异。
5. 复用 `PortalFallWritePolicy` 及测试、指纹验证和状态取证方法；`PortalNativeFallProbe/Policy` 也是功能身份/字段发现依赖，不能作为纯诊断删除。保留身份缓存与低开销记录策略。
6. 新路径运行后独立完成同门位对照、普通下落/立即落地、墙门双向、3500 上下循环、开关隔离和失配拒绝。当前 `abs(z)>4096` 为适配拒绝界限，不是产品限速；更高速度不能自动判为通过。

C06 当前状态因此为“**已知粘滞根因及 BSP 修复已运行证明；新方案迁移与完整连续性待验**”。眼位先过面/身体提交、任意朝向、命令重放、viewmodel 及新物理时序仍归 M6。C04 的 player physics 回拉、C05 的出口阻挡均未由本次修复证明。后文 test17/18 保留为历史定位记录，不再作为当前测试请求。

## 参考链路与当前资产

| 层 | 参考源码事实 | 现有 L4D2 接入/缺口 |
| --- | --- | --- |
| 进入环境与真实跨面 | prop_portal Touch/ShouldTeleport，中心/环境/孔内条件不同 | PortalTransition/Decision 有判定与命令关联，但依赖旧 BSP 通路及部分定制补偿，不能原样成为新事实源 |
| 权威运动提交 | TeleportTouchingEntity:924；玩家 center/duck、速度/角度变换、ownership、ground、UpdateVPhysicsPosition、Teleport | PortalPlayerTeleport::Commit:312 有 server 解析、Teleport、前后读回；`physicsSnapshot=unavailable`，没有证明完整代理交接 |
| usercmd 和物理后续 | 原 movement、PostThinkVPhysics、PhysicsSimulate、ShadowUpdate 各有生产/反馈职责 | ServerPlayerRunCommand:749、CCSGameMovement 为可复用观测；C04 尚不能排除后续旧代理回写 |
| 客户端预测/恢复 | Portal 客户端收到玩家穿越事件后处理对应状态；不能把服务端角色状态与每次 render 等同 | ClientPrediction::RunCommand:598 / SetupMove:612 / FinishMove:624 有观察与既有同步路径；需按命令/提交身份重建重放幂等性 |
| fall 与预测纠错 | shared movement / server PreThink 更新 signed fall，networkvar 负责通知与赋值 | 第 27—29 轮已验证更新不对称的修复；新路径需确定生产阶段和唯一写入责任，具体 getter Hook 不是通用接口 |
| 原生 origin | Portal 参考并不直接提供 L4D2 watcher 写入方案 | 已追到 fall 误差触发 Reset 进而丢失 origin 区间；保留原生纠错，不据此改写全部 history |
| Portal eye 状态 | PlayerPortalled:1026 缓存矩阵；DetectAndHandle:1098 变换两份 eye，Reset 眼角插值、更新动画/viewmodel facing | PortalEyeContinuity 与 PublishPortalEyeTeleport 已有类似入口，但含自定义 shadow/tail 等实验，须按证据决定保留 |
| 眼位先跨面 | CalcPortalView:1511 仅在环境、孔域、姿态条件成立时变换本次视图 | BasePlayer.cpp:52 先 ApplyPortalEyeContinuity，再 :60 ApplyEntryCameraHandoff；不是这两个机制都不存在，也不是简单换顺序即可修好 |
| 最终呈现 | 完整朝向和近裁剪，ghost 身体/held weapon，viewmodel facing history 分开 | RenderView、PortalRenderFix、当前 body workaround 可复用；最终 CViewSetup 不一定等于 CalcPlayerView 输出，需继续关联 |

源码前缀为 `Reference Code/portal-sdk-2013/src/game/`。本项目路径前缀为 `src/`。源文件身份见 [M0](baseline-and-assets.zh-CN.md)。

## 不可混淆的状态

1. **origin、center、eye**：参考 player 的位置公式是 `T(center)+(origin-center)`；站蹲改变 hull center，原生脚点不能直接套刚体变换。
2. **position 与 velocity**：位置带平移，速度只旋转；普通重力/加速度保留 L4D2。Portal 的最低出口速度/限速是特定穿越辅助，单独判断条件。
3. **recv / predicted local / abs / watcher output / Portal eye**：代表不同生产者和时钟。只改 recv 不保证本地预测/插值输出正确；把所有 history 都旋转也没有依据。
4. **眼先跨面与身体提交**：眼位可能先显示另一侧，但实体仍归入口。真实提交后变换持久 eye 状态；两者不能对同一状态重复乘矩阵。
5. **一个命令与一帧**：一个 render frame 可能消费多个命令，预测会重放命令；只用 frameCount 或一个全局 pending bool 不足以构成 L4D2 新适配的幂等契约。
6. **光照与几何连续性**：HDR/手电突变单列观察；关闭 HDR 仍需验证 eye、origin、角度、模型连续，不用曝光解释位置停顿。
7. **实际速度与预测参与状态**：velocity 正确不代表 fall 一致；fall 不是速度模长，也不是相机平移量。网络 dirty 状态不独自证明送达，需要接收及同 cmd 比较。

## 参考 eye 算法真正做了什么

`c_portal_player.cpp:1098` 的事件处理将 `PortalEyeInterpolation.m_vEyePosition_Interpolated` 和 `PortalEyeInterpolation.m_vEyePosition_Uninterpolated` 带入新空间（实际变换在 :1110/1111）；角度 history 的 `Reset` 和 viewmodel `m_vecLastFacing` 的旋转是另外的处理。它没有无差别改写所有引擎位置样本。

`:1299` 的 UpdatePortalEyeInterpolation 先把正常 eye position 相对上次的增量传给插值 eye，再消除剩余差值；参考跟随速度 100、最大 lag 150。其前提是正常运动输入确实在推进。若 L4D2 输入 origin 在应该变化时没有变化，机械复制眼位算法可能继续停顿；用第二套运动积分推动 eye 只能遮住问题，不能证明根因已修。

`:1511` 的 CalcPortalView 独立判定眼位跨平面及孔域，包含天花板/duck 的处理。该步骤只负责选取本次呈现空间，不应推进实体、不应改变物理归属，也不应让递归门景额外推进眼位时钟。

FixTeleportationRoll 则是后续视角回正策略；完整空间姿态变换、回正速率、输入 clamp、viewmodel lag 需分层检查。现有 CInput::AdjustAngles 诊断的安装不等于允许改其参数。

## 2026-10-11 历史记录：第 17 轮的证据边界

本轮重新运行历史解析器，exit 0、`diagnostic-valid`。原记录见 [第 17 轮报告](../../portal-floorwall-test17-native-map-analysis.zh-CN.md)，重放身份见 [evidence](evidence/test17-replay-result.json)。

- 5,509 个接受帧中，outer、Part1、map 自然调用关联有效，callerMatched/CONTINUE 为 5,509，STOP/invalid/mapUnavailable 为 0。
- 地—墙首次落地前 **184 条中后段空中事件样本**：origin binding 存在、参与条件和 needs 成立、map 时基推进，但 native-local origin 没发生插值变化；abs 也不变。它们是预算内样本，不是所有空中帧。
- 普通下落和墙门对照存在原生位置变化。当前最早已观测差异落在实际 origin watcher 的历史/选样路径，不能再只停在 map eligibility。
- 数据不支持该轮归因于 staleTime 回退，也不支持“local 已变但 Part2 没传播”。但尚未直接读到实际 watcher 的选择结果，不能判定是无历史、选样落端点、样本值重复还是其他生产/消费条件。

因此 10 月 11 日没有宣布最终根因；这一历史判断已由上文第 27—29 轮证据更新。官方新物理仍须独立验证。

## 2026-10-11 的第 18 轮捕获计划（已被后续证据替代）

本节保留当时的诊断设计和构建身份，**不作为下一轮任务执行**，也不代表当前日志库存或部署状态。实际新路径回归按本文开头契约进行。

[已有诊断说明](../../portal-native-origin-selection-diagnostic-test18.zh-CN.md)及源码覆盖：outer → Part1 → map-loop → **实际 origin watcher slot6** → inner → **GetInterpolationInfo**。只转发自然调用、读取返回及最多四个必要样本，不主动调用插值、不写 history。

10 月 11 日目标 client SHA-256 与当时 J 盘文件一致。wrapper/inner/selection/独立 writer 均有完整 fingerprint 验证及 ASLR relocation 检查。writer 仅为布局依据，未被 Hook；该记录不证明能安全写原生 history。

当时已部署 DLL 和 Debug 输出 hash 都为 `6fba33d2…9db44`。**10 月 11 日查到的 TestLog 没有第 18 轮 capture；部署记录不是运行证明。**

当时拟定的短对照步骤如下，保留以解释诊断如何区分假设：

1. 从新的游戏进程进入单人，先记录实际地图、构建、门姿态及配置；`god 1`、HDR 关闭。
2. 按 test18 文档 A 组做正常下落，先看 `installed/selectionInstalled`、身份验证和 `calls>0 / selection.called / ringValid / samplesValid / outputsValid`。如果这一组不能证明观测有效，立即只分析该日志，不让用户继续重复过门。
3. A 有效后，按 B 组做墙—墙、地—墙对照。该诊断重用旧 BSP 行为作为**历史问题复现夹具**，不是新产品对 BSP 的依赖；既有 1—17 轮已足够的普通问题不追加泛泛重测。
4. 对应每个样本记录 command/traversal/frame、实际 `time/amount/effective`、history count/head/选中索引、样本时间/位置、before/after、原返回值，再关联 CalcPlayerView 和最终 RenderView。

上述步骤在 10 月 11 日没有执行；后续实际证据以各轮分析为准。旧 test18 命令不再成为新方案的测试包。

## 历史判定树（遇到新症状时按证据选择使用）

| 观察 | 先回答的问题 | 不应立即采取的动作 |
| --- | --- | --- |
| identity/ring/samples 无效或未自然调用 | 入口/对象/caller/布局/预算是否有效 | 把 invalid 记成 noChange，调相机参数 |
| 没有历史，或 selection=false | history 是否产生；调用 time/amount 是否覆盖可选范围 | 直接补虚构位置样本 |
| newer==older、落在端点 | effective 是否超出样本时间；对照普通下落是否同样发生 | 把 clamped 本身当错误，改全局插值时间 |
| 有多个样本但位置相同 | native origin 生产、预测恢复、真实写入者哪个阶段停住/覆写 | 将重复样本无条件旋转后继续积分 |
| 选样区间、位置不同且输出变化 | CalcPlayerView/Portal eye/最终主视图在哪层丢失增量 | 继续认为根因一定在 history |
| 服务端/物理后续首先覆写 | C04 代理/ground/命令后续阶段的来源与归属 | 在客户端掩盖服务端回拉 |
| 新物理基线下旧现象消失 | 同配置、同姿态、同速度区间是否足够可比 | 据一次流畅体验删除全部诊断 |

## 进入 M6 编码前应确定的契约

M3 的 `architecture-contracts.zh-CN.md` 尚未生成；本轮不填假函数签名。后续必须固定：真实跨面事件的唯一 producer、成功提交边界、门版本/实体 serial/命令内序号、各 history 的空间与持有者、fall 等预测状态的生产/通知/生命周期、预测重放副作用、eye 更新时钟、callback 中排队规则和失效顺序。Hook 安装/解绑须覆盖当前进程寿命适配的限制，不能由场景 Reset 推断支持热卸载。

眼位/速度/视图阈值按普通运动基线及引擎容差制定。本轮只有 C02 的解析盒体使用预先固定 fraction 容差 0.002，且已失败；它不是游戏连续性的容忍阈值。

当前阶段结论：已知粘滞有因果证据和可复用修复契约，下一阶段重点转向 C02/C04/C05。C06 负责守住这项成果并验证新路径；仅出现新的差异时才追加定位实验，不重新泛查已收口的根因。
