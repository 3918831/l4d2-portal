# C03 第二轮：列表查询与跳跃状态采集

2026-10-23。分支 `codex/portal-official-mechanism`。本轮继续只读观察原版移动；不放门、不测试穿越、不寻找可推动道具，不改变 BSP 或玩家碰撞行为。

**已完成：** 用户两次均手动保存，无明显卡顿／抖动。第二轮基线关联通过，详见 [日志分析](c03-round2-analysis.zh-CN.md)。下文保留为已执行的操作说明；第二段实际使用手动保存，不能记录成 timeout 已测。现在无需按本说明重测。

## 准备

1. 完全退出旧游戏，再从游戏根目录 `L4D2_Portal.exe` 启动本次部署版本，在主菜单完成注入后进入本地单人地图。不要在同一进程重复注入。
2. 保持原 HDR 临时规避设置，输入：

```text
sv_cheats 1
god 1
director_stop
portal_bsp_phase1 0
portal_bsp_status
portal_physics_probe stop
portal_movement_probe status
```

BSP 应为 `enabled=false carvingActive=false`；C04 stop 显示 idle 正常。C03 状态应显示 `schema=2 active=0 pending=0`。不更改物理代理相关 CVar。

## A：走动、跳跃，手动保存

输入 `portal_movement_probe start`，看到 starting 后应有：

```text
[PortalMovementProbe] started schema=2 ... readonly=true listQuery=installed oldButtons=enabled groundOffsets=.../... ... path=...
```

关闭控制台后：站约 2 秒，向前／侧向走几步；松开跳跃键后分别跳两次，正常落地；再贴墙走几步。约 15—20 秒后输入：

```text
portal_movement_probe stop
portal_movement_probe status
```

预期 `saved ... reason=console`，随后 `active=0 pending=0`。墙仍照常阻挡，走跳感觉应与平时一致。groundOffsets 中有 0 表示该域未成功绑定落地字段，保留日志即可，不必自己排查或反复重测。

## B：蹲伏、贴墙、跳落，自动保存

再次 start。站立／蹲下切换、蹲走、贴墙移动；附近有台阶或小高度差就上下走／跳落一次，没有则平地操作即可。可以短暂按住跳跃再松开一次，用于比较按钮历史。约 35 秒后输入：

```text
portal_movement_probe status
portal_movement_probe stop
portal_log_flush
```

预期已经 `saved ... reason=timeout`；状态为 `active=0 pending=0`，再 stop 显示 idle 属于正常。如果先到容量，`reason=capacity` 也直接交回；新增查询会增加事件数，不必为了凑满 30 秒重试。

## 交回文件

将游戏根目录本次新生成的两份 `portal_movement_probe_*.jsonl` 和 `portal_l4d2_traversal.log` 放到：

```text
TestLog\官方原理复刻测试\C03\2\
```

顺便注明地图、A 是否手动保存、是否出现明显卡顿／抖动。出现 refused、无 started、事件数为 0、nonzero dropped/incomplete 或崩溃时，保留日志并描述动作，不改其他开关。write failed/pending=1 可以再 stop 重试保存。

## 我会从日志检查什么

- 每次 BBox 的 slot5／slot8 后代，列出任何漏采；列表内部 fallback 单独记录但不重复算一次 BBox。
- 两端列表查询 caller 是否对应 `server+0xf56c4`、`client+0xff454`，内部 fallback 是否为 `engine+0x17a325`。
- 绕过 BBox 的查询按真实 caller 和 movement／command 上下文汇总，再核验 ground/stuck 等语义，不先套用函数名。
- 按 cmd/tick 对照入口／出口位置、速度、当前／旧按钮、ground handle；无效 ground handle `0xffffffff` 与读取失败、未绑定分开处理。两域实体 handle 的原始数值不是跨域身份匹配证明。
- 读取失败、容量／锁竞争损失、未闭合节点仍明确报告；不会把 C03 通过解释为 C02 组合几何或 C04 代理生命周期已经通过。

候选身份、源码快照和部署回执位于 `.superpowers/artifacts/c03-list-coverage-2026-10-23/`；实际游戏覆盖仍待本次采集确认。
