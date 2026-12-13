# Task 4：蓝门固定机位对照与下一阶段入口（2026-12-11）

**结论：当前不需要补充游戏测试，不回退 24 点轮廓。** 三次操作确实保持同一机位，并按 A24→B12→A24 切换；但相机在门后约 **5.864** 单位，已越过近裁剪补面的 `-1` 接受边界，三段均未执行该补面。这组记录不能判定新旧轮廓的优劣。用户确认截图含菜单/控制台关闭瞬间的过渡画面，并接受这个越界位置不作为当前问题。

保留此前“门景只剩一条”的原始反馈，不追溯认定此前所有未知故障帧都在门后。现在取消的是针对这次越界状态的重复采集与猜测性修复；正常正面显示、正式穿越的相机交接及 R08 仍需在后续集成中验收。

## 1. 保全与本轮静态生产

候选仍为 **pe-6B197950**，SHA `5b7e9e0ca66cd2e2c1876678f5156fb32d2a8f792ecac33127a40ed20bce112d`。本轮仅分析和更新文档，没有修改产品源码、重新构建/替换 DLL、启动游戏、注入、提交或推送。

先将生产 JSONL、traversal、3 份 condump、3 张 JPG 共 **8** 个原文件保全到 `.superpowers/artifacts/task4-shared-render-ab-capture-2026-12-11/`，复制前后 SHA/大小一致。[归档清单](evidence/task4-shared-render-ab-capture-2026-12-11/archive.json)保留完整路径、8 个哈希与本轮工作区状态。

- `PortalProduction_20261210_164047_2312_1.jsonl`：3,795,981 字节，SHA `09388a40ca7743f9cb5f3a66dd5d2925877396daf115ffb9276944979adbb4dd`。
- `portal_l4d2_traversal.log`：3,409,409 字节，SHA `8b139391df6a1a091ff962647d5f68b2eb30dcbb2327b83de8c1fd679d744f65`。

用户/分析日期按香港时间 2026-12-11；采集器文件名保持原样。实际蓝门中心 `(903.90625,3679.46875,-913.96875)`，橙门中心 `(1046.15625,3679.46875,-913.96875)`，两门 yaw=-90。两向库存分别为 brush71/116、prop19/27、terrain20/9 三角形。

本轮 **48/48** 基础请求 CompleteStatic：44 个可比结果一致，4 个保留开洞后与原墙的预期差异。另有 **6/6 地形语义对照，其中 2 个精确可比**；比较继续使用已记录的点皮层、hull 浮点容差和双方 clear 的 scratch 字段规则，没有修改原始字段。模型 **817/817**、提取 **200/200**，0 unavailable、无 restartRequired、sharedPrepared=true、movementReplacement=false、bspWrites=0。[生产分析](evidence/task4-shared-render-ab-capture-2026-12-11/production-analysis.json)和[地形比较](evidence/task4-shared-render-ab-capture-2026-12-11/runtime-terrain-comparison.json)逐项保留。

本轮没有再次执行原生离线回放或全量构建。上一轮 **19,882** 次及更早 **44,014** 次回放属于各自的输入和原始证据，不能并入这次 48+6 个游戏请求，也不能当作真实玩家 Ground/Position 接入。

## 2. 固定机位是否构成有效 A/B

| 观测 | A24 | B12 | A24 返回 |
|---|---|---|---|
| condump 标记 | `task4_ab_A24` | `task4_ab_B12` | `task4_ab_A24_return` |
| placement | 1 | 0 | 1 |
| `getpos` 主视角坐标 | `(900.576355,3685.332764,-905.904724)` | 完全相同 | 完全相同 |
| 主视角角度 | `(14.519922,57.495449,-0.000110)` | 完全相同 | 完全相同 |
| `getpos_exact` 玩家原点 | `(900.576355,3685.332764,-967.904724)` | 完全相同 | 完全相同 |
| 相对蓝门有符号深度 | -5.864014 | -5.864014 | -5.864014 |
| 对照区间 near proxy applied | 0 | 0 | 0 |

`game/client/view.cpp::GetPos` 中，默认 `getpos` 读取 MainViewOrigin/Angles，`getpos_exact` 读取玩家 AbsOrigin/AbsAngles。因此这里使用相机坐标计算深度，不能把低 62 单位的玩家原点误当眼位，也不能把 getpos 输出直接当作能精确恢复玩家原点的指令。

两色法向均约 `(0,-1,0)`，故 `dot(camera-center,forward)=-5.864014`。仓库 `src/Portal/PortalRenderFixGeometry.cpp:146` 在 `eyeDepth < -1.0f` 直接拒绝；两份参考树的 `portalrenderable_flatbasic.cpp::DrawRenderFixMesh` 有同一门前条件。这是 Portal 参考目标的算法，不代表 L4D2/TERROR 自带 Portal 渲染器；没有新增 ABI 推断。

traversal 第 11590、12426、12738 行分别记录三段 status，第 12971 行记录最终 stop。整个区间没有 `applied=true`；**356** 条门模型 DrawOrder 采样全部 `proxyApplied=false`、eyeDepth=-5.8640。该日志有全局节流，区间内主要显示橙门标签，不能将缺少蓝门采样解释为蓝门未画；相机/蓝门几何已独立给出同一拒绝条件。

固定机位前有蓝门 outline24 成功记录，最终 stop 后移动离开时有 outline0 成功记录；机位不同，不能拼接成同机位成功 A/B。[逐阶段、行号、原文及用户反馈](evidence/task4-shared-render-ab-capture-2026-12-11/render-ab-analysis.json)。

三张 JPG 均已检查。用户明确其更像菜单关闭瞬间画面；这限制了最终正常游戏像素判断，即使其中仍可见条带，也不能据此认定遮罩、RTT、深度或轮廓为根因。先前操作把 `toggleconsole` 和 `jpeg` 连续提交，未保证正常游戏帧已恢复；这项采集方法缺陷由实施者承担。以后若需要正常门前图像，应在 UI 关闭、实际游戏画面恢复后另行触发截图，而非重复本次同批命令。

## 3. 渲染预算警告的边界

三份 condump 都包含同一累计历史中的 100 条 `Scene too complex. Exceeded threaded render data budget!`，各自 A/B 标记之后为 0。不能累加为 300 次独立故障，也不能用缺少后续警告证明预算问题消失。

新参考 `src/materialsystem/cmatrendercontext.cpp:172,213–239` 的 `MarkRenderDataUnused` 在帧开始检查栈用量超过 `1600*1024`，以 `ExecuteNTimes(100, Warning(...))` 报警，然后继续交换/清理栈；这个报警分支本身没有丢弃场景、返回失败或裁掉门景。记录为性能调查线索，不视为本次条带的已证根因，不据此修改游戏预算。参考阈值也未重新认证为当前零售版数值。

## 4. Task 4 验收核对

| 原计划项 | 已有证据及本轮处置 | 仍保留的边界 |
|---|---|---|
| render/collision frame、实测轮廓与贴地共源 | [地形/校准分析](task4-terrain-calibration-analysis.zh-CN.md)保存两次真实放门到 query/draw 的关联、24 点 gap0、1/32 坐标量化；离线斜面/roll 用例与共享渲染实际执行均已完成。该子项可勾选。 | 开门动画仍旧路径；全姿态正常穿越与 R08 在 Task 5/6 验收。此次越界截图不扩展认证范围。 |
| 完整 hull、擦边/占位、任意姿态值几何 | [查询合同](task4-static-query-contract.zh-CN.md)、[进度](task4-static-query-progress.zh-CN.md)及已归档 RED/GREEN 覆盖 24 点、非对称 hull、远端变换、roll 和中途穿面。该子项可勾选。 | Fits 不是 clear；不得缩小 hull 或以中心射线替换。 |
| brush/prop/displacement 及消费者合同 | [生产进度](task4-production-progress.zh-CN.md)、[地形分析](task4-terrain-calibration-analysis.zh-CN.md)和本轮 48+6 证明完整有界静态库存及属性；Ground/Position 值消费已有阳性。 | **此复选框继续开放：实际游戏消费者尚未接入。** world token 回放不产生当前域 native handle/接触响应；在 Task 5 接入后闭合，不能宣称已完成 movement。 |
| 支撑提前退出、Position handle、remote 获选、窄边界 | 值消费者 10 组与多轮原生模型回放覆盖阳性/反例，非全 clear；复用既有证据。该子项按值合同可勾选。 | 实际原生 Ground/Position 的最终效果仍随上项验收。 |
| 封存、失败注入、poison、所有权/失效 | owner 16 组与多轮释放检查；当前 817/817。未知所有权要求重启，失效旧版本拒绝查询。该模块子项可勾选。 | 历史准备故障未复现，继续保全；不能把模型释放平衡写成 C04 或全部 Hook 生命周期通过。 |
| 纯值/native 回放及 renderer 早期显示、BSP 零写 | 已有完整构建、Python176、geometry6/mesh writer、两色 outline24 游戏证据；本轮静态复查通过。该阶段子项可勾选。 | 本轮没有重跑这些旧测试；全局 BSP 深体积等价、玩家/动态实体、正式视角切换没有获证。 |

**Task 4 的静态查询与共享校准已具备向后交付条件；Task 4 总项仍开放到实际消费者闭合，Task 5 可以先推进离线接入基础。** 不再把这次已接受的门后观察列作阻塞原因。这符合既定“未证 native 边界只阻止其调用者”的政策，并未降低原目标。

## 5. 下一步与何时需要用户

执行 [Task 5 命令作用域与静态查询接入基础计划](../../superpowers/plans/2026-12-11-portal-task5-query-entry.zh-CN.md)：先做实体完整 handle/serial、客户端/服务端、map/pair、命令与 execution 身份及失效规则，再将已验证 owner 和 Ground/Position 值消费者接到同步借用服务。全部先离线验证，保留原调用及原 hull/mask/filter；旧 probe 不直接升级为产品控制器。

后续再完成真实消费者 materialization、两端动态阻挡与 C04 的自然代理/无代理分支、唯一跨面提交，按总计划依赖逐项推进。只有存在离线检查通过的具体候选和需要游戏回答的问题，才安排进入/停留/退回、障碍、下一物理步及正常正面显示的有限验证。当前无需橙门补采、无需重复两次放门、无需再次 A/B。

[交付核验](evidence/task4-shared-render-ab-capture-2026-12-11/verification.json)记录旧证据链、8 份新原件、候选及本轮未改源码的核对；报告与计划的限制应随实现继续保留。
