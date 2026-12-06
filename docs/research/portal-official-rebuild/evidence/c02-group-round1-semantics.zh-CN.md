# C02 官方分组首轮：独立语义核对

2026-10-25。范围：`TestLog/官方原理复刻测试/C02/官方分组/1/` 四份 `.groups.jsonl`、当前 `PortalGroup*` 源码和本地 Portal 源码。只读分析，未修改产品代码、日志、游戏状态或二进制；没有新增 ABI 推断。这里的“官方”指仓库内 `Reference Code/portal-sdk-2013`，不等于已证明零售 Portal/L4D2 二进制逐位一致。

**目前证据支持 brush-only 分组查询的内层选择与记录合同；不支持把 candidate 直接写回玩家查询。** 本轮特别需要避免把 `selected`、入口材质、hole 命中、模型释放计数误读为实际阻挡来源、完整出口覆盖或 C04 通过。

## 五组职责及选择

组号定义见 [PortalGroupGeometry.h:37](../../../../src/Portal/PortalGroupGeometry.h#L37)。下表的官方源码均在 `Reference Code/portal-sdk-2013/src/game/shared/portal/`。

| 组 | 官方职责与当前对应 | 解释边界 |
| --- | --- | --- |
| 0 world | 门前 +0.1 半空间；候选包含 solid brush、playerclip、monsterclip。官方 [PortalSimulation.cpp:1853–1861、1923–1930](../../../../Reference%20Code/portal-sdk-2013/src/game/shared/portal/PortalSimulation.cpp#L1853)；当前 [PortalGroupGeometry.cpp:123–129](../../../../src/Portal/PortalGroupGeometry.cpp#L123)。 | 空模型是合法情况，不是加载失败。地面门包 2/3 的 world 确为空。 |
| 1 wall | 门后 −0.01，保留不碰洞的墙，碰洞者裁为上下左右。官方 [PortalSimulation.cpp:2040–2049、2087–2118、2121–2212](../../../../Reference%20Code/portal-sdk-2013/src/game/shared/portal/PortalSimulation.cpp#L2040)；当前 [PortalGroupGeometry.cpp:130–137](../../../../src/Portal/PortalGroupGeometry.cpp#L130)。 | 当前采用官方“模拟 VPhysics 时建整墙”的分支形状，但尚未接入 VPhysics 玩家环境。 |
| 2 tube | 深 1、后移 0.01、厚 0.1 的四片薄边框。官方常量 [PortalSimulation.cpp:61–66](../../../../Reference%20Code/portal-sdk-2013/src/game/shared/portal/PortalSimulation.cpp#L61)；当前 [PortalGroupGeometry.cpp:138–140](../../../../src/Portal/PortalGroupGeometry.cpp#L138)。 | `startsolid` 的 tube 不参与替换；它是最后的边界引导，不应令玩家卡在 tube 内。 |
| 3 hole | 缩小至半宽/高的 0.98，深度 −0.5 至 −500；只判定远端资格。官方 [PortalSimulation.cpp:252–299、586–590](../../../../Reference%20Code/portal-sdk-2013/src/game/shared/portal/PortalSimulation.cpp#L252)；当前 [PortalGroupGeometry.cpp:141](../../../../src/Portal/PortalGroupGeometry.cpp#L141)。 | `inHole=true` 只表示此 Ray/hull 与检测体相交，既不是玩家已进入环境，也不是碰撞应停在 hole 表面。 |
| 4 remote | 出口的 world 模型，使用 linked→entry 的 origin/QAngle 查询同一个原始 Ray。官方 [portal_util_shared.cpp:640–647](../../../../Reference%20Code/portal-sdk-2013/src/game/shared/portal/portal_util_shared.cpp#L640)；当前 [PortalGroupProbe.cpp:127–148](../../../../src/Portal/PortalGroupProbe.cpp#L127)。 | 仅当 hole 命中才有选择资格；模型存在、查询 clear 不证明出口静态道具/感染者可通行。 |

内层顺序为 world 初始化，tube 在非 startsolid 且 fraction 更小时替换，再 wall，更后是有 hole 资格的 remote；比较为严格 `<`，相等时保留前者。官方 [portal_util_shared.cpp:585–649](../../../../Reference%20Code/portal-sdk-2013/src/game/shared/portal/portal_util_shared.cpp#L585) 与当前 [PortalGroupPolicy.cpp:74–95](../../../../src/Portal/PortalGroupPolicy.cpp#L74) 一致。**`selected` 是获选 trace 的组，不保证该 trace 命中**：world 空时 tube 的 clear fraction=1 也能把初值 2 替换掉。这解释包 2 `seq=7`（第 35 行，server/site=2）的 `selected=2`、candidate clear，而原 world fraction=1/6；不能统计为“tube 阻挡”。[记录](../../../../TestLog/官方原理复刻测试/C02/官方分组/1/portal_movement_probe_20261024_165129_37956_2.groups.jsonl#L35)

## 元数据与来源不能混为一项

官方先用入口背墙探针保存 SurfaceProperties，再把它的 `surface/contents/entity` 回填到上述 brush 查询结果；包括 remote 胜出，也包括已经得到的 clear trace。它并不按每个裁剪面取材质。[PortalSimulation.cpp:1698–1726](../../../../Reference%20Code/portal-sdk-2013/src/game/shared/portal/PortalSimulation.cpp#L1698)、[portal_util_shared.cpp:652–656](../../../../Reference%20Code/portal-sdk-2013/src/game/shared/portal/portal_util_shared.cpp#L652)。当前使用对应入口、对应 domain 的原引擎 back trace，[PortalGroupProbe.cpp:96–107、151](../../../../src/Portal/PortalGroupProbe.cpp#L96) 和 [PortalGroupPolicy.cpp:89–93](../../../../src/Portal/PortalGroupPolicy.cpp#L89) 符合这个有限合同；因此 clear candidate 中保留 contents=1、surfaceProps=35/41 本身不是错误。

但这还不是完整官方表面/实体适配：官方 back probe 是 +1→−500，当前是视觉门位 +8→−32，且要求近距离平面命中；官方 server 还可用 simulator `pCollisionEntity` 覆盖 entity，当前保留原引擎实体。现有平面 BSP 样本支持当前采集用途，不能外推到道具贴门、薄墙背后第二表面或正式 simulator 实体身份。出处同上；当前碰撞 frame 的 server/client 位置核对及视觉偏移处理见 [PortalGroupProbe.cpp:119–125](../../../../src/Portal/PortalGroupProbe.cpp#L119)。

`sources` 是当前实现的几何候选，不是 native 返回的 brush/side ID。定位按 hull 支撑距离 ≤0.125、法线同向查找；startsolid/allsolid 直接不给来源；bevel 法线也可能没有对应原面。[PortalGroupPolicy.cpp:48–72](../../../../src/Portal/PortalGroupPolicy.cpp#L48)。本轮有两个可明确解释的例子：

- 包 2 `seq=4528`（第 204 行）：tube raw fraction=0、startsolid=allsolid=1、sources 为空；最终选 wall，flags 均为 0。这是官方 tube 例外实际出现，不能把 raw tube flags 合并进 candidate。[记录](../../../../TestLog/官方原理复刻测试/C02/官方分组/1/portal_movement_probe_20261024_165129_37956_2.groups.jsonl#L204)
- 包 4 `seq=3869`（第 113 行）：tube 来源 `[1,0]`、`[2,0]` 都是生成 Tube 面；wall 又同时匹配原 brush 4 的 box face 与生成 WallBack 面。多候选符合边角/共面兼容性，不应强行挑一个原面。此次查看到的“命中但来源为空”例子均为重叠 flags；不能据此宣称本轮已经覆盖了 bevel 无来源分支。[记录](../../../../TestLog/官方原理复刻测试/C02/官方分组/1/portal_movement_probe_20261024_165222_37956_4.groups.jsonl#L113)

## 生命周期证据及其上限

包 3 header 是 `reason=portal-pair-changed`，footer 为 created=destroyed=4、errors=0；这支持本次门位改变触发自有模型结束与释放。当前实现在 [PortalGroupProbe.cpp:43–52、109–113、243–246](../../../../src/Portal/PortalGroupProbe.cpp#L43) 检查门对/地图并释放；native fault 会 poison，避免在所有权不明时继续释放，[PortalGroupNative.cpp:51–61](../../../../src/Portal/PortalGroupNative.cpp#L51)。该包 world 为空，所以 4 个而非 5 个 native 模型也正常。[原始包](../../../../TestLog/官方原理复刻测试/C02/官方分组/1/portal_movement_probe_20261024_165207_37956_3.groups.jsonl)

这只证明该执行路径中的调用平衡，不证明 allocator 无泄漏、换图/卸载全路径或 C04。官方实体所有权涉及回调、物理 ownership、hole flags 与 `CollisionRulesChanged()`，进出洞时还更新克隆过滤；见 [PortalSimulation.cpp:669–705、863–889、2396–2429](../../../../Reference%20Code/portal-sdk-2013/src/game/shared/portal/PortalSimulation.cpp#L669)。当前捕获本来就标为 world-brush-only，并把 C04-proxy-lifecycle、static-prop、dynamic-entity、displacement 列为 unsupported，[PortalGroupProbe.cpp:173](../../../../src/Portal/PortalGroupProbe.cpp#L173)。不得据释放平衡关闭 C04。

## 下一步建议

建议先补齐可独立判定的只读证据，再决定最小替换候选：

1. **出口阻挡阳性**：本轮没有 remote 获选记录。需要出口非对称 BSP 障碍实际胜出，与清空出口、hole 外、双域及倾斜门对照；把 `coverageGaps=0` 只解释为有界 brush 空间覆盖，类型缺口仍保留。覆盖实现见 [PortalGroupPolicy.cpp:28–46](../../../../src/Portal/PortalGroupPolicy.cpp#L28)。感染者/动态实体必须有独立阻挡路径，官方实体枚举和过滤并不包含在五组 brush 模型里，[portal_util_shared.cpp:662–684、690–759](../../../../Reference%20Code/portal-sdk-2013/src/game/shared/portal/portal_util_shared.cpp#L662)。
2. **明确外层消费合同**：官方 `UTIL_Portal_TraceRay_With` 还比较原 trace、读取 force 状态；PlayerMove 按玩家环境设置/清除 force；ground 四象限保存 full fraction/end；位置检测消费 startsolid/entity/contents。这些不是五组最小 fraction 的同义操作。[portal_util_shared.cpp:357–385](../../../../Reference%20Code/portal-sdk-2013/src/game/shared/portal/portal_util_shared.cpp#L357)、[portal_gamemovement.cpp:141–152、397–488、682–728](../../../../Reference%20Code/portal-sdk-2013/src/game/shared/portal/portal_gamemovement.cpp#L141)。应先以实际 command/tick/调用点串起这些消费者，尤其门中占位、退回与地面阳性；synthetic 诊断只证明构造 Ray 的环境结果。
3. **保持 C04 独立**：在任何实际移动回写前，明确玩家代理/接触过滤、反馈和销毁生命周期如何闭合。进入后续替换实验也只能限于已证明的场景，未覆盖输入保持原查询；本轮不批准 replacement，也不需要重复无目标地采集同一组中心 clear 样本。

本说明核对的是源码与原始日志语义；总样本数、配套 C03 身份/计数、性能及完整格式验收以主分析器报告为准。
