# C03 第一轮游戏采集

已部署候选：`pe-6AD8E120`（DLL SHA-256 `0cc9ff99828d831b03e708ae5f59e329bf0352ea733b9dc0724bc10389586146`）。

2026-10-22：本轮已采集并分析，两份均以 console 保存。双域基础关联成立，slot8 列表查询待补。见 [第一轮结果与下一步](c03-round1-analysis.zh-CN.md)。以下作为已执行的测试说明保留；现在无需按原版重复采集。

目的：观察本地玩家服务端命令、客户端预测和实际碰撞查询的对应关系。**无需放门或测试穿越，无需寻找可推动物理道具。** C04 生命周期验证继续保留。

## 准备

1. 完全退出旧游戏，使用本轮部署的 DLL。部署身份见 `.superpowers/artifacts/c03-correlation-2026-10-21/manifest.json` 与 `deployment-latest.json`。不能在同一游戏进程重复注入。
2. 从 `J:\Games\Left 4 Dead 2 v2.2.4.3\L4D2_Portal.exe` 启动，在主菜单注入完成后进入熟悉的本地单人地图。保持原 HDR 临时规避设置。
3. 输入：

```text
sv_cheats 1
god 1
director_stop
portal_bsp_phase1 0
portal_bsp_status
portal_physics_probe stop
portal_movement_probe status
```

预期 BSP `enabled=false carvingActive=false`；C04 stop 显示 idle 正常；C03 status 显示 `active=0 pending=0`。不改 `sv_turbophysics` 或 shadow 开关。

## 采集 A：走动、跳跃，手动停止

输入 `portal_movement_probe start`。应先看到 starting，随后：

```text
[PortalMovementProbe] started epoch=... duration=30s capacity=65536 readonly=true serverPlayer=... clientPlayer=... path=...
```

立即关闭控制台，向前／侧向走几步，跳跃落地，靠墙走两三步。约 10—15 秒后打开控制台，输入：

```text
portal_movement_probe stop
portal_movement_probe status
```

预期 saved 指向 JSONL，`reason=console`，事件数大于零；随后 `active=0 pending=0`。正常情况下 incomplete/dropped 为 0；非零也保留文件，不必反复重测。墙应照常阻挡。

## 采集 B：蹲伏、台阶／斜坡，自动停止

再次 start，关闭控制台；站立／蹲下切换、贴墙移动、跳一次。附近有普通台阶／斜坡就上下走，没有则平地蹲走即可，不必寻找特殊地图。活动约 35 秒后输入：

```text
portal_movement_probe status
portal_movement_probe stop
portal_log_flush
```

预期此前已输出 `saved ... reason=timeout`，status 为 `active=0 pending=0`，再 stop 显示 idle。**idle 只说明已无活动采集，不等于刚才没有记录。** 若事件过多先到容量，会显示 `reason=capacity`，同样交回，不要为凑满 30 秒重试。

## 交回的内容与异常

将游戏根目录本次新增的两份 `portal_movement_probe_*.jsonl` 与 `portal_l4d2_traversal.log` 放入 `TestLog\官方原理复刻测试\C03\1\`。注明地图、手动停止是否成功、是否明显卡顿／抖动；不需要录像或额外 C04 文件。

- start 输出 refused：执行 `portal_log_flush` 后提供日志，不更改额外开关，不重复注入。
- write failed／pending=1：可以再次 stop 重试保存。
- 没有 started、事件为 0、缺域或出现非零 incomplete/dropped：保留原始日志，供定位覆盖缺口。
- 出现崩溃：提供动作、日志及可取得的 dump；不要把“游戏能移动”当探针已经成功。

测试结束退出游戏。此轮接受条件是自然移动不变、命令有反馈、文件身份与调用树可验证；具体双域链路覆盖由日志分析确认。
