# C02 真实查询只读对照：第一轮实测

**本轮已分析（2026-10-23）：** 实际收到三组配套文件，见 [结论与下一步](c02-round1-analysis.zh-CN.md)。当前无需重复下列原步骤；先补逐调用点采样和差异取证，再安排定点覆盖。下文保留当时操作说明。

本轮测试普通移动的真实碰撞查询，不需要放门或穿门，不需要寻找可推动道具。局部模型只用于对照，墙、地板和台阶仍应正常阻挡。C04 代理生命周期不在本轮顺带验收。

本次候选 build：`pe-6ADB7B95`。可用 `portal_log_flush` 核对已加载版本；不同版本的日志不要混入本轮文件夹。

启动修正版：旧候选 `pe-6ADB7813` 在未放门的新地图会因快照未初始化而拒绝。新候选在 start 内主动初始化只读快照；不需要通过放门或开启 BSP 挖空触发。仍需看到完整 prepared/started 后才执行动作。

## 进入游戏

完全退出旧游戏；部署候选后用游戏根目录 `L4D2_Portal.exe` 从主菜单启动/注入，再进入本地单人地图。保持此前 HDR 临时规避设置，不改物理代理 CVar。

```text
sv_cheats 1
god 1
director_stop
portal_bsp_phase1 0
portal_bsp_status
portal_physics_probe stop
portal_movement_probe stop
portal_query_probe status
```

预期 BSP 为 `enabled=false carvingActive=false`；探针 `active=0 pending=0`。没有活动采集时 stop 显示 idle 正常。

## A：普通地面和墙角，约 15—20 秒

站在普通平整地面、附近有墙的位置，输入：

```text
portal_query_probe start
```

必须看到下列三类反馈（数字按实际情况变化）：

```text
[PortalQueryProbe] prepared ... ownedModels=... halfExtent=192 ... readonly=true
[PortalQueryProbe] started ... pairedMovement=... path=...
[PortalMovementProbe] started schema=2 ... readonly=true listQuery=installed ...
```

开始后在当前位置附近小范围移动：站 2 秒、前后/侧向几步、贴墙及墙角移动、松开跳跃键后跳两次并正常落地。**保持在开始位置周围约一个小房间内，单方向不走出约 128 游戏单位**；不确定距离时只走几步便折返。对照区域半宽为 192，超出范围会被明确排除。

```text
portal_query_probe stop
portal_query_probe status
```

预期同时出现 movement 和 query 两条 `saved`，`reason=console`；query 的 `samples` 大于 0、`created=destroyed`、`errors=0`；随后两个状态均 `active=0 pending=0`。

## B：蹲伏、地面边缘和台阶，约 15—20 秒

移动到附近带墙角/低台阶的位置，再 start，使区域重新以当前位置建立。站立/蹲下切换、蹲走、贴墙移动；有低台阶则上下走或从低处跳落一次，没有则继续平地操作，不必找特殊地图。仍在开始位置附近活动。

```text
portal_query_probe stop
portal_query_probe status
portal_log_flush
```

预期同 A。若超过 30 秒自动保存，`reason=timeout` 后再 stop 显示 idle 正常；记录实际是手动还是自动即可。

## 交回材料

将本次生成的 **两组配套 JSONL（总计四份，包括 `.c02.jsonl`）** 和 `portal_l4d2_traversal.log` 放入：

```text
TestLog\官方原理复刻测试\C02\1\
```

说明地图、测试位置是普通墙地还是台阶/斜坡、保存方式，以及 start 时或采集中是否出现明显停顿/抖动。start 会编译局部模型，首轮需要单独观察这一步是否有停顿。

若出现 `refused`、没有完整 started、`comparison-fault`、`errors` 非零或 `restartRequired=1`，保留主日志和已生成文件即可；不要反复 start。`write failed`/`pending=1` 可以再 stop 重试保存。若墙体不再正常阻挡，停止本轮并描述发生动作。

本轮不要求肉眼看到新传送效果，也不要求对照结果完全一致。我会分析角色覆盖、实际尺寸/mask、同次调用内不变性、局部/世界结果差异和开销，再决定后续几何/过滤接入。
