# Task 4：地形原始对照与实际放门校准候选（2026-12-09）

**已完成并归档：** 用户完成两轮并反馈未发现异常；见[实采分析](task4-terrain-calibration-analysis.zh-CN.md)。当前部署已转到[共享近裁剪候选](task4-shared-render-candidate.zh-CN.md)。下文保留 pe-6B196CDC 当时的完整操作，不再重复执行。

**候选 pe-6B196CDC**，Debug x86，2,682,368 bytes，SHA256 `eb53570a896a8b328d6a64ab9b02765538790f7a157d8caa8b4f4e5647835773`。本次修正静止 brush 占位与源平面字段，并增加有界地形原始 trace 对照。[已完成的实采/离线分析](task4-production-runtime-analysis.zh-CN.md)与本轮待测范围分开记录。

已安装到 `J:\Games\Left 4 Dead 2 v2.2.4.3\L4D2_Portal.dll`；包在 `.superpowers/artifacts/task4-production/pe-6B196CDC/`。上一版 DLL、launcher/PDB 和原日志均在 `previous-game/` 校验备份，launcher 保持原文件。[部署回执](evidence/task4-production-surface-capture-2026-12-09/deployment.json)。agent 未启动游戏或注入。

## 开始

使用全新游戏进程，在主菜单运行游戏目录的 `L4D2_Portal.exe`，沿用渲染模式 1，控制台输入：

```text
portal_bsp_phase1 0;
map c2m1_highway;
god 1;
```

恢复刚才同一面墙上的两门，蓝门约 `(894,3679,-914)`，橙门约 `(1063,3679,-914)`；不必逐小数还原，但请保持原区域、靠近地面，等待完全打开。

## 操作

1. 第一轮保持门位不变：

```text
portal_source_probe start;
```

朝蓝门看约 2 秒，再朝橙门看约 2 秒，然后输入：

```text
portal_source_probe status;
```

应看到 `bounded-production-complete`、`active=0`、`queries=48`、模型创建/释放相等、`restartRequired=0`。新增地形请求另写 JSONL，当前场景预计蓝侧 6 项、橙侧 0 项；这不是控制台 queries 的一部分。位置改变可能改变数量，结果由日志判读。

2. 仅在第一轮正常完成后，启用共享校准：

```text
portal_source_probe calibrate;
```

等约 1 秒，依次把蓝、橙两门各重新放置一次，仍在原墙靠近地面，只需小幅调整。记录是否贴地正常、有无明显悬空或埋入；不要穿门。日志应出现两色 `PortalSharedCalibration placement`，包含 outline=24 与贴地前后距离。

3. 等两门完全打开，再进行第二轮：

```text
portal_source_probe start;
```

同样朝两门各看约 2 秒，输入：

```text
portal_source_probe status;
```

第二轮把实际放置后的门位与绘制骨骼、共享轮廓及生产快照对应起来。它是本轮新增验证，不重复此前仅有主观“贴地正常”的观察。不要在任一轮 active 时移动/替换门或重复 start。

## 停止

若任一步提前结束、显示错误或 `restartRequired=1`，不继续后续步骤、不反复重试；直接执行停止并退出整个游戏。两轮正常完成后也执行：

```text
portal_source_probe stop;
portal_source_probe status;
```

正常退出后回复“已完成”，附一句重新放门后的贴地表现。日志自动保存在游戏根目录 `PortalProduction_*.jsonl` 与 `portal_l4d2_traversal.log`，无需手动整理；agent 会先归档再分析。`stop` 关闭后续 placement 校准，但不会回退已经放置的门。

本候选不接管玩家运动、不修改 BSP。预期对照为 48 个基础查询完整；地形深层点允许暴露差异，不预先判作通过。旧准备故障和 C04 不由本次释放平衡或地形命中关闭。

回滚：退出游戏后恢复本包 `previous-game/L4D2_Portal.dll`，应为 pe-6B195EAB，SHA `0f964a1239fc481fddfa2cd31c58903b0d5ee3d055f1514a6347a4868c009cb1`；保留所有原始日志。
