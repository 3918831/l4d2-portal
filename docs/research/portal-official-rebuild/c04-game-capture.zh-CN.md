# C04 第一轮游戏采集

目的：确认原生玩家物理代理与过滤链。**这轮不测穿门，不放门，关闭 BSP 挖空。** 使用本地单人游戏，约 5–10 分钟。

## 准备

1. 完全退出 L4D2。先把游戏根目录原来的 `L4D2_Portal.dll` 和 `L4D2_Portal.exe` 复制到自己的备份目录。官方机制分支不会覆盖 BSP 分支；测试候选尚未自动部署。
2. 测试包位于仓库 `.superpowers/artifacts/c04-readonly-2026-10-18/`，其 `manifest.json` 记录 SHA-256。将其中同名 DLL 和 EXE 复制到游戏根目录 `J:\Games\Left 4 Dead 2 v2.2.4.3`。不要把两个版本注入同一进程。
3. 从**游戏根目录**运行 `L4D2_Portal.exe`，先停在主菜单完成注入，再加载熟悉的本地地图（例如控制台 `map c2m1_highway`）。启动器按工作目录寻找游戏和 DLL，不能从测试包目录直接启动。
4. 地图加载后执行：

```text
sv_cheats 1
god 1
director_stop
portal_bsp_phase1 0
portal_bsp_status
portal_physics_probe status
```

确认状态中的 BSP `enabled=false`、`carvingActive=false`。`status` 应显示 `active=0`。保持原先的 HDR 临时规避设置即可；本轮不验证光照。

## 三轮短采集

每轮用 `portal_physics_probe start` 开始，看到 `started ... readonly=true` 后关闭控制台。每轮最多 15 秒会自动保存，也可执行 `portal_physics_probe stop` 提前结束。每次生成独立文件。

1. **地面/跳跃**：站在平地开始，前后走几步，跳跃并自然落地两次，停住。关注是否出现基线没有的抖动或明显卡顿。
2. **蹲伏/墙面**：开始后切换站立与蹲伏，贴墙走，贴墙跳一次。用于观察站立/蹲伏代理切换及原墙阻挡。
3. **物理道具**：在可推动的物理道具旁开始，走近并顶住它，侧向移动，再退开。道具必须确实能被推动；普通静态装饰模型可能不触发相关 solver。找不到时先跳过并说明，不必为测试创建新实体。

如果 `start` 显示 `refused`，不要反复尝试或改偏移；执行下面的 flush 并提供日志。读取绑定不足、某类回调未触发、配额丢样都是本轮要调查的有效结果。

## 反馈材料与结束

```text
portal_physics_probe stop
portal_log_flush
```

提供游戏根目录新生成的 `portal_physics_probe_*.jsonl` 和 `portal_l4d2_traversal.log`，说明每个文件对应哪轮、地图、道具及体感异常。无需录像；若出现崩溃，保留已有日志和能找到的 crash dump，说明当时动作。

本轮探针安装后随进程驻留；停采不会卸载 DLL。测试结束完全退出游戏，需返回 BSP 版本时再恢复备份并重启。

日志由我分析即可；也可从仓库根运行：

```powershell
C:\Python314\python.exe tools/analyze_portal_physics_probe.py 'J:\Games\Left 4 Dead 2 v2.2.4.3\portal_physics_probe_具体文件.jsonl' --output '.superpowers/c04-summary.json'
```

退出码 0 仅表示文件完整且必要观测类别齐全；3 表示缺样/读数不足/观测类别未出现；2 表示文件或身份不合格。三者都不等同于“官方穿越已通过”。真实地图语义、出口阻挡、完整模型寿命及穿门连续性尚待后续验证。
