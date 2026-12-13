# Task 4：生产采集提前退出的定向候选（2026-12-09）

**后续状态：** pe-6B1952C5 定向采集已完成，当前请读[表面属性分析](task4-production-surface-analysis.zh-CN.md)和[新的复测候选](task4-production-surface-candidate.zh-CN.md)。下文保留原记录，不再执行其中的旧采集安排。

上次反馈的贴地正常已登记。两次日志都完成了挂载/绘制身份检查，随后 `collection-unavailable`，未执行几何查询。此次只需一次短采集，定位失败阶段并保留其原始输入；无需重复前两次静态模型提取采集。详见[本次分析](task4-production-capture-analysis.zh-CN.md)。

## 候选

- **pe-6B1952C5**，Debug x86，2,634,240 字节，SHA256 `a0e5b65a131432e586812daa324bb7e000d89e634d705134bcf479588757c9ce`。
- 已安装 `J:\Games\Left 4 Dead 2 v2.2.4.3\L4D2_Portal.dll`，没有启动游戏或注入。launcher 保持原文件。
- 包：`.superpowers/artifacts/task4-production/pe-6B1952C5/`。`previous-game/` 保留上次实测 DC3、原 launcher/PDB 和 9 份 Portal 日志，[回执](evidence/task4-production-capture-2026-12-09/deployment.json)列出 12 个备份。
- 新增阶段记录和状态/校准消息落盘；几何筛选、预算、原生接口和失败拒绝规则保持不变。采集不接管玩家运动或修改 BSP。

## 开始

1. 使用全新游戏进程，在主菜单运行游戏目录 `L4D2_Portal.exe`，沿用渲染模式 1。
2. 进入上次的高速公路场景：

```text
portal_bsp_phase1 0;
map c2m1_highway;
```

3. 恢复刚才那面墙上的蓝、橙两门，保持两门分开，等待动画完全打开。上次两门大致位于 X=900/1100、Y=3680、Z=-914；用于确认位置，不必逐小数还原。不要为了这次测试另找地图或追求新的放置组合。

## 操作

```text
portal_source_probe start;
```

朝蓝门看约 2 秒，再朝橙门看约 2 秒，期间保持门位不变，然后：

```text
portal_source_probe status;
```

本次只执行一轮。正常结束可能仍是 `collection-unavailable`；此时新增消息会给出 `stage/side/source/reason`，JSONL 保留对应输入。若成功跑到末尾，则应为 `bounded-production-complete`、queries=48、模型创建/释放相等。两种结果都直接进入停止步骤，不用自行调整条件、反复启动采集或分析错误。

若出现 `restartRequired=1`，直接停止并退出进程，保留日志。此次无需开启 `calibrate`，也无需穿门测试。

## 停止

```text
portal_source_probe stop;
portal_source_probe status;
```

正常退出游戏，回复“已完成”即可。agent 会先归档新增 `PortalProduction_*.jsonl` 与 traversal 日志，再分析具体阶段；不需要上传文件或整理控制台输出。

如需回滚，退出游戏后使用本包 `previous-game/L4D2_Portal.dll`，其 SHA 为 `2e7d069e04d5640177a1c6d0e8192342981f72ab71139ee479b84533bf7e1f7c`。保留本次新旧日志。
