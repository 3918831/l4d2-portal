# C04 第二轮采集：反馈与无代理基线

2026-10-21，官方机制分支。第一轮原因见[分析](c04-round1-analysis.zh-CN.md)。本轮验证命令反馈、controller 状态与开关运行值；不放门、不测穿门、不寻找可推动道具。BSP 挖空必须关闭。

本轮已完成：三次采集正常保存，结果见[第二轮分析](c04-round2-analysis.zh-CN.md)。以下保留为已执行步骤，无需重复；下一次测试待 movement 关联或生命周期探针准备好后另行说明。

## 启动与准备

1. 完全退出原游戏进程，使用本轮候选。部署身份见仓库 `.superpowers/artifacts/c04-baseline-2026-10-21/manifest.json` 和 `deployment-latest.json`；不能在旧进程内重复注入。用户已明确不需要备份旧 DLL。
2. 从游戏根目录 `J:\Games\Left 4 Dead 2 v2.2.4.3` 运行 `L4D2_Portal.exe`，主菜单注入完成后进入熟悉的本地单人地图。保持原 HDR 临时规避设置。
3. 输入：

```text
sv_cheats 1
god 1
director_stop
portal_bsp_phase1 0
portal_bsp_status
portal_physics_probe status
portal_physics_probe stop
```

预期 BSP 为 `enabled=false carvingActive=false`；探针 status 在控制台可见，显示 `active=0 pending=0`；未采集时 stop 明确显示 `idle: no active capture or pending data`。

## 两轮短采集

每轮输入 `portal_physics_probe start`，应依次看到：

```text
[PortalPhysicsProbe] starting: validating readonly probe bindings.
[PortalPhysicsProbe] start ... controllerState=absent ... bindingValid=1 sv_turbophysics=... sv_turbophysics_shadow=...
[PortalPhysicsProbe] started epoch=... duration=15s readonly=true path=...
```

`controllerState=absent` 是允许记录的结果，不应导致拒绝；实际显示 `present` 也正常。两个开关按当前实际值报告，读取失败显示 `unknown`。不要为了匹配示例而修改开关。

1. **地面/跳跃，手动停止**：看到 started 后关闭控制台，走几步、跳跃落地，再执行 stop，尽量约 5–10 秒内完成。应显示 `saved=...jsonl events=... reason=console`，随后 status 为 `active=0 pending=0`，`baselineSamples` 至少为 1。若已超过 15 秒，先自动保存为 timeout、stop 显示 idle 也正常。
2. **蹲伏/贴墙，自动停止**：再次 start，关闭控制台，切换站立/蹲伏、贴墙走并跳一次，活动约 20 秒。原墙应保持阻挡，未新增明显卡顿或抖动。再执行下列命令，应已有独立文件 `saved=... reason=timeout`，status 为 `active=0 pending=0`，stop 显示 idle。

```text
portal_physics_probe status
portal_physics_probe stop
portal_log_flush
```

如果一直开着控制台，请先关闭控制台让普通帧继续推进，再观察超时结果。

## 异常与反馈

- start 显示 refused：停止重复尝试或改开关，执行 `portal_log_flush` 并提供日志。拒绝信息应明确可见。
- 出现 write failed：缓冲保留，允许再次 stop 重试保存；status 的 `pending=1` 表示未保存成功。无需人为制造磁盘写入失败。
- 仍完全无反馈：提供 flush 打印的构建 ID、模块路径和日志，先确认实际加载产物。
- 出现明显抖动、卡顿或崩溃：说明动作，保留日志及可获得的 dump。

提供游戏根目录本次新增的两份 `portal_physics_probe_*.jsonl` 和 `portal_l4d2_traversal.log`，说明地图、命令是否有回复及体感异常。无需录像。结束后完全退出游戏；stop 只停采，不卸载 DLL。

## 数据解释边界

schema 2 新增 baseline（kind 9）：启动时、普通帧检测到字段变化时及每 250 ms 记录。读取有效位独立于原值，区分有效空指针与读取失败。这里只观察采样点，不能证明采集前或两次普通帧之间的完整创建/销毁过程。

解析器 `tools/analyze_portal_physics_probe.py` 兼容 schema 1。退出码 0 仅表示数据和指定回调覆盖满足检查；3 表示读取/丢样/覆盖仍有缺口。**有效无代理基线也可能因缺少 controller/solver 回调而返回 3，须继续分析，不能改成通过。** 退出码 2 表示格式、身份或记录矛盾。任何结果都不等于官方穿越通过。
