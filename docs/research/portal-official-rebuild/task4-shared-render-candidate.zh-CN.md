# Task 4：共享 24 点近裁剪显示候选（2026-12-09）

**操作及后续蓝门A/B均已完成（2026-12-11）：** 见[最新分析](task4-shared-render-ab-analysis.zh-CN.md)。两色outline24实际执行的旧证据保留；本次固定条带机位已在门后5.864单位，用户接受越界观察不算当前问题。没有有效轮廓A/B像素结论，不代表正常穿越/R08已通过。当前无需补测；下文只保留原操作，不重复整轮。

**pe-6B197950**，Debug x86，2,693,120 bytes，SHA256 `5b7e9e0ca66cd2e2c1876678f5156fb32d2a8f792ecac33127a40ed20bce112d`。已安装到 `J:\Games\Left 4 Dead 2 v2.2.4.3\L4D2_Portal.dll`；包在 `.superpowers/artifacts/task4-production/pe-6B197950/`。上一版 DLL/launcher/PDB 与 13 份原日志共 16 文件校验备份；launcher 未变，agent 未启动游戏或注入。[部署回执](evidence/task4-terrain-calibration-capture-2026-12-09/deployment.json)。

[上一候选的两轮采集已完成](task4-terrain-calibration-analysis.zh-CN.md)，不再要求重复重放门/第二轮校准。此次只需一次生产采集确认地形适配，再观察两色共享轮廓的近裁剪显示。后者只有 `PortalRenderFix applied=true ... outline=24` 才算实际执行；仅打开 calibrate 或远处观看不算。

## 开始

使用全新游戏进程，在主菜单运行游戏目录的 `L4D2_Portal.exe`，继续使用渲染模式 1。控制台：

```text
portal_bsp_phase1 0;
map c2m1_highway;
sv_cheats 1;
god 1;
```

恢复刚才同一面墙的两门，蓝约 `(923,3679,-914)`、橙约 `(1113,3679,-914)`，靠近地面，等完全打开。不必精确到小数；保持这个区域即可。

## 操作

1. 只采集一次，期间不替换门：

```text
portal_source_probe start;
```

朝蓝、橙门各看约 2 秒，再输入：

```text
portal_source_probe status;
```

应为 `bounded-production-complete`、`active=0`、`queries=48`、创建/释放相等、`restartRequired=0`。地形 6 或 12 项另写 JSONL，随位置变化。若未完成或要求重启，跳到停止步骤，不反复重试。

2. 启用共享轮廓，不必重新放门：

```text
portal_source_probe calibrate;
```

等约 1 秒，应显示 `shared measured placement enabled=1`。该开关现在也控制近裁剪轮廓的读取。

3. 临时用游戏自带 noclip 将相机靠近门面，只验证显示，不测穿越。先查询并记下原速度：

```text
sv_noclipspeed;
noclip;
```

先以正常速度靠近蓝门正面，离门约一步时设置慢速：

```text
sv_noclipspeed 0.01;
```

正对门中心，轻按前进，让相机非常贴近门面，直到出现极近距离的门景；停留 2 秒，轻微左右转头，再退回。无需穿到门后。观察是否出现黑块、墙面突然盖住门景、门景越出门框等异常。

在橙门重复。两门间移动时可先恢复刚才记下的速度，到近处再设 `0.01`；不要改门位。慢速仅用于稳定停在近裁剪范围，临时 noclip 不属于产品穿越实现或碰撞验证。

## 停止

先退到正常可站立的地面上，再关闭临时 noclip；若第 3 步没有开启，则不要执行此切换命令：

```text
noclip;
```

将 `sv_noclipspeed` 恢复第 3 步记下的值。原值若为默认 5，使用：

```text
sv_noclipspeed 5;
```

最后：

```text
portal_source_probe stop;
portal_source_probe status;
```

退回正常距离再退出整个游戏。回复是否完成、两色门极近处是否有异常即可；日志自动保存，agent 负责先归档、核实 `outline=24` 和分析。`stop` 关闭 placement 与共享 proxy 入口，不撤回已放置的门。

本候选没有接管玩家运动或修改 BSP。地形 fraction 的 VPhysics 余量保留，不预期与原游戏逐位相同；任何 poison/restartRequired 都要求停止并退出。Task 4、C04 与历史准备故障仍开放。

回滚：退出游戏后恢复本包 `previous-game/L4D2_Portal.dll`，应为 pe-6B196CDC，SHA `eb53570a896a8b328d6a64ab9b02765538790f7a157d8caa8b4f4e5647835773`，保留全部日志。
