# Task 4：生产快照、非空地形与共享校准候选（2026-12-09）

**本次操作已经完成，下面保留历史步骤。** 实际交付并加载的是最终 `pe-6B183DC3`，SHA `2e7d069e04d5640177a1c6d0e8192342981f72ab71139ee479b84533bf7e1f7c`；下方 B9B 为此前中间包，不能代表本次加载身份。[实采分析](task4-production-capture-analysis.zh-CN.md)记录两次挂载/绘制身份通过、两次 collection 提前退出（0 查询）及用户贴地正常反馈。当前改用 [pe-6B1952C5 的一次诊断步骤](task4-production-diagnostics-candidate.zh-CN.md)，不要重做本页全部步骤。Task 4/C04/旧 preparation 保持开放。

## 候选

- **`pe-6B183B9B`**，Debug x86，DLL SHA256 `7ebc1d121b2248fa5bef8a5510a05af6b087a0d399cf559b391b0deabdde321d`，2,621,440 字节。
- 已安装到 `J:\Games\Left 4 Dead 2 v2.2.4.3\L4D2_Portal.dll`；launcher 未覆盖，未启动游戏或注入。[部署回执](evidence/task4-production-2026-12-09/deployment.json)记录复制前无游戏/launcher 进程、10 个原文件备份及哈希。
- 包：`.superpowers/artifacts/task4-production/pe-6B183B9B/`；`previous-game/` 保留 `pe-6B16E1AD`、launcher/PDB 和原始 Portal 日志。更早候选、原始输入、REA 证据及分支均保留。
- 自动观察和查询不替换玩家 movement、不写 BSP。`calibrate` 明确开启后，**后续新放置的门**才改用测量轮廓贴地，并把同一 render frame 交给现有实体/renderer；`stop` 关闭该开关。

## 开始

1. 使用全新游戏进程，在主菜单运行游戏目录的 `L4D2_Portal.exe`。沿用默认渲染模式 1。
2. 为本轮非空地形验证，进入有自然坡地的地图。建议先用已安装的“黑色狂欢节—高速公路”，在靠草坡的公路/建筑平面墙附近放置两门；门附近尽量同时有静态道具。这只是测试位置选择，是否存在 displacement 以实际库存日志为准。

```text
portal_bsp_phase1 0;
map c2m1_highway;
```

3. 放好蓝、橙两门，等动画完全停止。门不能放在同一位置；优先让一门靠近地面，另一门略高。执行：

```text
portal_source_probe start;
```

控制台应显示 `bindings model=1 convex=1 soup=1 extractor=1 filesystem=1 map=1`，接着等待两门的主视图绘制。若绑定拒绝、资源不匹配、构建失败或 `restartRequired=1`，直接停止并退出，保留日志即可，**不要反复重试**。

## 操作

1. 朝蓝门看约 2 秒，再朝橙门看约 2 秒。采集过程中保持门位不变，无需穿门、跳跃或蹲伏。
2. 候选自动封存输入、依次构建两个方向、执行每方向 24 条有限查询（下扫 point/hull、静止占位、正面穿过门平面），同时记录原游戏 world/props trace，然后释放模型。执行：

```text
portal_source_probe status;
```

应看到 `bounded-production-complete`、`queries=48`、模型 created/destroyed 相等、`restartRequired=0`；状态 `active=0 seen=1/1 shared=1`。`unavailable` 非零是待分析结果，不要求你修复或反复采集。日志中每侧有 `displacementAvailable/triangles`，agent 会判断是否真正非空；计数为空不算地形验收。

3. 只有第一轮自动完成且没有要求重启时，开启共享校准：

```text
portal_source_probe calibrate;
```

应显示 `shared measured placement enabled=1`。在同一附近区域重新放置门：至少一扇墙门尽量靠地，观察底边是否悬空或明显埋入；另一扇可放平地或倾斜的平面，观察是否保持原表面朝向。新放置日志应有 `[PortalSharedCalibration] outline=24`、snapped/gap 和 render frame。

4. 两门再次完全打开后执行一次，分别看两门：

```text
portal_source_probe start;
portal_source_probe status;
```

这次用于核对**校准后的实际绘制姿态与生产几何**。不要求玩家穿门。任一阶段失败就停止，不需要自行排查。

## 停止

```text
portal_source_probe stop;
portal_source_probe status;
```

随后正常退出游戏，回复“已完成”，并简单说明门底边和倾斜门的观感。agent 会直接读取根目录最新 `PortalProduction_*.jsonl` 与 `portal_l4d2_traversal.log`；无需上传或整理文件。停止开关不挪动已放置的门。

如需恢复旧候选，退出游戏后把包内 `previous-game/L4D2_Portal.dll` 复制回游戏根目录，SHA 应为 `5a6475e6b922324991d32bffbdb2f4097e850d898eb29824f83b9642216f0328`。不要删除新旧日志。

本轮不会据离线结果宣称挂载孔径、实际 Ground/Position 调用接管、C04 或历史 native preparation 失败已解决。三角网格查询与宿主全 BSP 的深层地形占位判定仍有对应差异需要原游戏 oracle 分析。
