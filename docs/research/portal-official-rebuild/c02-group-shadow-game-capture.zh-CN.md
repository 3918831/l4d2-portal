# C02 官方分组：第一轮真实地图采集

2026-10-25 状态更新：用户已完成四段采集，见 [第一轮分析](c02-group-round1-analysis.zh-CN.md)。手动保存、门重放失效及后续新 start 符合预期；尚缺远端最终阻挡、实际 ground/position 阳性和带模型换图/关门。当前无需重复以下整套步骤；先完成下一阶段离线准备，再另给针对性指令。文末“游戏实测未进行”为当时交付记录。

2026-10-25。构建与部署身份见文末交付记录；重新启动游戏，从主菜单加载本轮 DLL。沿用本地单人、god 1 和现有 HDR 规避，不测可推动道具、不要求玩家穿墙。

## 初始化

```text
sv_cheats 1; god 1; director_stop; portal_bsp_phase1 0; portal_bsp_status; portal_physics_probe stop; portal_movement_probe stop; portal_group_probe status; portal_log_flush;
```

预期 BSP `enabled=false carvingActive=false modified=0`，group `active=0 pending=0`。本轮仅显式 `portal_group_probe` 启动；C04 不同时启动。

## A：墙面蓝门，出口先留空

放两扇门，等完全展开；蓝门放在普通平整 BSP 墙上，门底对地，橙门选前方有空间的普通墙面。站到蓝门前两三步以内。

```text
portal_group_probe start blue;
```

预期出现 `prepared entry=blue ... geometry=polyhedron8 surfaces=engine-values readonly=true` 和 `started ... diagnostics=22`、配套 movement started。建模在 start 时进行，记录是否有明显启动停顿；没有 started 或有 refused 时保存主日志即可，不开启 BSP 碰撞修改来绕过。

关闭控制台，约 10–15 秒内在蓝门中心小幅前进、后退、左右贴边、蹲下站起并原地跳一次。保持靠近门；采样区以门中心为中心、世界轴半宽 96，整个 hull sweep 须在区内。

```text
portal_group_probe status; portal_group_probe stop; portal_group_probe status; portal_log_flush;
```

预期 `realServer>0 realClient>0`，两份文件 saved，`created=destroyed errors=0 restartRequired=0`，之后 `active=0 pending=0`。**玩家仍被原墙挡住是正确结果**；差异发生在离线候选查询日志里，不发生在玩家运动上。不能从本轮画面判断真正门中占位已经通过。

## B：地面入口与出口实体几何观察

上一段保存后，蓝门放在平整 BSP 地面，橙门可仍放在墙上；优先在橙门前方 40–60 单位内有另一块 BSP 墙/柱的位置采一段，找不到合适位置则普通开阔出口也可。活动实体、模型道具暂不属于组碰撞，不用专门寻找。

```text
portal_group_probe start blue;
```

约 10–15 秒在蓝门附近走入/退出门面范围、蹲伏、原地跳落。地面仍支撑玩家。使用与 A 相同的 status/stop/flush 块保存。说明该段出口是否有 BSP 障碍；我会分别分析中线、占位、remote 命中与原世界 trace，不预设每种地图构型都应 clear。若日志分析出现 spatialCoverage=unproven，由我判断是否采样超出对应组的官方构建范围，不要求你反复测试到全部变为 bounded。

## C：失效与重建

在任意上述门位重新 start：

```text
portal_group_probe start blue;
```

开始后用原有射击方式重放任意一扇门到别处，预期自动保存 `reason=portal-pair-changed`、创建/释放平衡。两门重新完全展开后再 start/stop 一次，证明可重新建模。

```text
portal_group_probe status; portal_group_probe start orange;
```

站到橙门附近短暂移动后保存：

```text
portal_group_probe status; portal_group_probe stop; portal_log_flush;
```

若顺手测试换图：在 start 后通过平常方式换图，应先保存 `level-shutdown` 或相应失效原因；新地图重新放门后能 start。关门也应停止保存。首轮若时间不足，优先 A、B 和重放门，注明未测的关闭/换图即可。

## 交回日志

将本轮每段同名普通 `.jsonl` 与 `.groups.jsonl`，以及 `portal_l4d2_traversal.log` 放入 `TestLog\官方原理复刻测试\C02\官方分组\1\`。说明地图、入口/出口类型、出口是否有 BSP 障碍、各段停止方式及启动/移动卡顿情况。

30 秒自动结束后 stop 显示 idle 正常。出现 refused、errors 非零、restartRequired=1 或墙/地原本的阻挡消失，结束本轮并交回主日志；pending=1 且只是文件写入失败时，可 `portal_group_probe stop; portal_log_flush;` 重试。不需重复 C04 测试，继续保留该验证项。

## 交付记录

- 候选 build：`pe-6ADCDD46`；DLL SHA-256：`cb2f180a9f4133dc5dc3e43696eb441d044c90b8f0a9a7a126b3c29b0e3be9eb`。
- 9 组相关 C++ runner、91 项 Python 测试通过；同一内核原生复核 1,099 查询/383 检查通过。独立审查的 1 项空间覆盖问题已完成失败例→修正→通过，无另列 minor。
- Debug x86/v142 solution 构建成功；最终 DLL 单独链接到 `src/DebugC02GroupsCandidate/`，保留其对应 PDB，Launcher 使用已通过的 solution 产物。构建保留 MSB8028 共享中间目录提示；最后关闭增量链接另有 LNK4075，均未作为通过证据忽略错误。
- 已于 2026-10-25 00:32（UTC+8）确认游戏未运行后部署 DLL/EXE/PDB，目标 SHA 全部一致；未启动游戏或注入。需重新启动并从主菜单加载。
- 封存包 `.superpowers/artifacts/c02-group-shadow-2026-10-25/` 的 `manifest.json`、`deployment.json` 和 `evidence/` 保留源码身份、目标哈希、回归及 native 输出。319 份既有源码/策略基线无丢失，仅本轮授权接线/策略的 9 个旧文件发生变更；BSP ref 仍为 `f32267b7a16ce56b4505305fb97f44d4b25584e9`。未混合提交或清理既有成果。
- 游戏实测未进行；本轮交付是只读候选，C02/M2/C04 总门槛不提升。
