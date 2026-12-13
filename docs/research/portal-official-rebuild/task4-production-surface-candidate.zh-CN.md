# Task 4：表面属性修正后的生产候选（2026-12-09）

**已完成，勿按本页重复采集。** EAB实采已归档并完成[分析](task4-production-runtime-analysis.zh-CN.md)；当前候选与下一步见[地形/校准](task4-terrain-calibration-candidate.zh-CN.md)。以下保留当时说明。

**候选 pe-6B195EAB**，Debug x86，2,636,800 bytes，SHA256 `0f964a1239fc481fddfa2cd31c58903b0d5ee3d055f1514a6347a4868c009cb1`。目标是确认第 84 号 brush 的原始表面属性，以及修正后是否能继续完成生产快照和 48 次查询。[分析与证据](task4-production-surface-analysis.zh-CN.md)区分了已确认的合同错误和仍待实采确认的失败归因。

已安装到 `J:\Games\Left 4 Dead 2 v2.2.4.3\L4D2_Portal.dll`，launcher 保持原文件。包在 `.superpowers/artifacts/task4-production/pe-6B195EAB/`；`previous-game/` 保存上一版 DLL、launcher/PDB 和原日志，详见[部署回执](evidence/task4-production-diagnostics-2026-12-09/deployment.json)。agent 没有启动游戏或注入。

## 开始

使用全新游戏进程，在主菜单运行游戏目录的 `L4D2_Portal.exe`，沿用渲染模式 1，然后输入：

```text
portal_bsp_phase1 0;
map c2m1_highway;
god 1;
```

恢复刚才那面墙上的蓝、橙两门（大致 X=902/1081、Y=3680、Z=-914，不必逐小数还原），等待两门完全打开。

## 操作

```text
portal_source_probe start;
```

朝蓝门看约 2 秒，再朝橙门看约 2 秒，保持门位不变，然后输入：

```text
portal_source_probe status;
```

只做一轮，无需开启 `calibrate` 或穿门。预期是通过 brush 84 后继续采集；若整轮完成，状态为 `bounded-production-complete`、queries=48、模型创建/释放相等。若仍提前结束，新增日志会保留具体字段或下一个失败输入，直接停止即可，不要反复 start。若 `restartRequired=1`，停止后退出整个游戏进程。

## 停止

```text
portal_source_probe stop;
portal_source_probe status;
```

正常退出游戏后回复“已完成”。agent 会归档并读取新增日志。此次不接管玩家运动、不写 BSP；完整生产查询、原始 trace 对照、非空地形及实际放置校准仍按各自证据验收。

回滚：退出游戏后使用本包 `previous-game/L4D2_Portal.dll`，应为 pe-6B1952C5，SHA `a0e5b65a131432e586812daa324bb7e000d89e634d705134bcf479588757c9ce`；保留全部日志。
