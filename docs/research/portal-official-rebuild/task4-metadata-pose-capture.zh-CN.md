# Task 4：属性与根骨骼变换定向采集

**2026-12-08 已完成：** 用户已执行本候选，两项扩展观察完整；原始日志已保全，并完成轮廓映射和 860 次带属性的离线原生回放。见[本轮分析及后续入口](task4-metadata-pose-analysis.zh-CN.md)。以下命令保留为执行历史，**不再是待办采集要求**。

上次 `pe-6B15A96F` 的静态提取已完成，并用于 739 次真实凸体离线比较。本候选回答它没有记录的两个问题：**实际 prop 的 contents/surface 是什么；两色门的 modelToWorld 与根骨骼矩阵如何对应已有 24 点门面。** 不需要重复旧走跳、过门或物理代理验证。

## 候选与安装

- build：**`pe-6B16E1AD`**，Debug x86，默认渲染模式 1。
- DLL SHA256：`5a6475e6b922324991d32bffbdb2f4097e850d898eb29824f83b9642216f0328`，2,156,032 字节。
- 已安装到 `J:\Games\Left 4 Dead 2 v2.2.4.3\L4D2_Portal.dll`；[部署回执](evidence/task4-static-metadata/deployment.json)记录复制前无游戏进程、前后 SHA 相同、launcher 未覆盖。没有自动启动游戏或注入。
- 包：`.superpowers/artifacts/task4-static-metadata/pe-6B16E1AD/`。`previous-game/` 为你刚测过的 `pe-6B15A96F`；`baseline-game/` 为更早的 `pe-6ADE08CC`。旧候选包、源码、原始日志均保留。
- schema 仍是 `portal-static-geometry-2`，新 header 声明 `features=["prop-studio","model-pose"]`。新字段单独保存，不改旧捕获内容；`queryComplete=false`、`calibrationReady=false` 固定保留。

已通过完整 Debug x86 Rebuild、最终增量构建、154 项 Python 测试，以及元数据 13 / pose 5 / 几何 10 / 提取 13 组行为验证。实采凸体离线查询含命中、未命中与静止重叠，资源全部释放；独立审查未发现 Critical/Important，一处模式 3 遗留旧参数调用已修正并复核。这不是模式 3 的整体运行验收，也不是 Task 4/C04 验收。

[最终核验清单](evidence/task4-static-metadata/verification.json)记录安装/备份/launcher、7 份原始日志归档、冻结模块与分支指针、测试日志 SHA 和文档链接检查。所有代码保持未提交状态，无推送。

## 开始

1. 使用新的游戏进程，在主菜单运行游戏目录的 `L4D2_Portal.exe` 完成注入；不要在已经加载旧 DLL 的进程再次注入。
2. 关闭旧 BSP carving，并进入刚才的地图：

```text
portal_bsp_phase1 0;
map ssv1;
```

3. 沿用**刚才采集的那对墙门**即可，不必恢复更早的墙—地门对。尽量保留同一门位，使橙侧仍覆盖刚才的 static prop。上次蓝门中心约 `(-582.22,-1520.47,-65.97)`、angles `(0,90,0)`；橙门约 `(-780.47,-1325.38,-65.97)`、angles `(0,0,0)`，供辨认位置，不是让玩家传送到这些坐标。
4. 两门完全打开后，执行：

```text
portal_static_probe start;
```

控制台应先显示 `queued`，随后显示输出文件。若 `refused` 或 `restartRequired=1`，停止这轮并退出游戏，保留日志；不要重复触发 native 操作。

## 操作

朝蓝门看约 2 秒，再朝橙门看约 2 秒，让两种模型在主视图实际绘制。无需穿门、跳跃或蹲伏；采集期间不要重新放置/关闭门。

```text
portal_static_probe status;
```

期望 `geometryComplete=1`、`propMetadata=1`、`modelBounds=1/1`、`modelPose=1/1`、`restartRequired=0`。属性完整也可能是“没有选中 prop”的空集合，agent 会结合逐项记录判断，不能仅凭状态行计数通过。pose/bounds 不完整或出现失败时，无需自行排查或多轮重试，直接停止保存。

## 停止

```text
portal_static_probe stop;
portal_static_probe status;
```

期望 `saved=1`、`active=0 pending=0`、created 与 released 相等、retained 0。然后正常退出游戏，回复“已完成”；agent 直接读取游戏根目录最新 `PortalStaticGeometry_*.jsonl` 和 `portal_l4d2_traversal.log`，你无需整理或上传。

下一轮先保存原始字节与 SHA，再用 `--build pe-6B16E1AD` 分析；新扩展缺失、重复、非法矩阵或不完整 footer 必须被拒绝。该观察本身不把 SMD 24 点直接当成已认证的运行时孔径，也不关闭完整查询、旧准备故障或 C04。

## 恢复

退出游戏后，可用包内 `previous-game/L4D2_Portal.dll` 恢复刚测过的候选，其 SHA 为 `e041fb865f40d69aa47b43453c813c5250b5e583b61f89e2c0d739241f843c76`；更早基线使用 `baseline-game/`，SHA 见部署回执。仅需停止观察时执行 `portal_static_probe stop;`。不要删除日志或重置仓库。
