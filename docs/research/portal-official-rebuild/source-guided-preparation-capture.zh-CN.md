# 原生模型准备失败：本次定向采集

> **2026-12-07 已完成并分析：** 本次墙→地门对准备成功，4 个模型正常释放，未复现旧故障。已保全完整输入并完成独立原生重放；暂不要求重复采集，其他旧队列继续暂停。详见[分析与后续实现](source-guided-preparation-analysis.zh-CN.md)。下方是这次已经执行的历史步骤，不是新的测试要求。

2026-12-06。用户已确认能够恢复原场景和门位。本次只恢复新计划 Task 3 重评后仍必要的一项检查，其余旧游戏采集队列继续暂停。

**要回答的问题：** 后续门位的模型准备失败发生在 create-convex、compile-model 还是 validate-model；失败前到底传入了哪些网格，随后释放了哪些已知资源。继续复用同一 native 构建路径，故必须解决。成功场景的旧快照不能代替失败输入，新源码也没有 VPhysics 后端实现。

## 候选与环境

- 直接使用游戏目录现有诊断候选 **`pe-6ADE08CC`**，不用复制本轮新构建。`J:\Games\Left 4 Dead 2 v2.2.4.3\L4D2_Portal.dll` 已重新核验 SHA256：`7882ed717b6c29cf0a3dfe8ddaa6a7516d624a52cad54c33b1be06f798c92cee`，1,424,896 bytes，与[原部署回执](evidence/c02-preparation-2026-10-25/deployment-current.json)一致。
- 四个游戏模块 SHA 与冻结目标相同。Native/Preparation/Capture/GroupProbe/ConsumerProbe 五个源文件逐字节匹配该候选 manifest；本轮新增的 SDK 声明修正和纯几何模块不影响这条采证链。
- 本次检查时游戏进程数为 0；这是磁盘身份核查，仍需用新会话的日志/输入头确认实际加载 build。见[本次复用回执](evidence/source-guided-2026-12-06/preparation-candidate.json)。
- 当前候选保持原 trace/movement 返回；准备过程会创建并销毁自有查询模型。只测试本地单人，保持原普通物理配置和既有 HDR 规避，不测试真正穿墙。

## 开始

1. 完全退出旧游戏进程，从上述游戏目录运行现有 `L4D2_Portal.exe`，按原流程在主菜单加载 DLL，再进入原地图。不要在旧已注入进程里重复注入。
2. **放门前**执行：

```text
sv_cheats 1; god 1; director_stop; portal_bsp_phase1 0; portal_physics_probe stop; portal_movement_probe stop; portal_bsp_status; portal_consumer_probe status; portal_log_flush;
```

预期 BSP 修改关闭、采集 idle。若显示 module/vtable mismatch、初始化失败或 restartRequired，保留日志并结束，不改配置绕过保护。

## 操作

1. 恢复当时的地面门组，等两门完全展开，执行一次：

```text
portal_consumer_probe start blue; portal_consumer_probe status; portal_log_flush;
```

2. 根据结果处理：

   - **拒绝/失败：** 保留 reason、stage、group、piece、exception、restartRequired 等日志，直接进入“停止”。不需要反复 start；自动保存的输入才是这次需要的证据。
   - **成功 started：** 附近轻微移动约 5 秒后停止。成功不代表旧故障修复；如果仍记得原来的“墙组成功→地面组失败”顺序，可在同一进程仅补这一次顺序：墙组 start/5 秒/stop，再恢复地面组 start/stop。任一步失败立即结束，不跑完整三组动作。

成功准备应先记录 input/receipt 路径，再出现 movement `started schema=3 consumers=1` 和 group `started`。原墙继续阻挡玩家是预期；如果出现意外穿墙、明显卡顿或其他异常，立即停止。

## 停止

无论成功或拒绝，执行：

```text
portal_consumer_probe stop; portal_consumer_probe status; portal_log_flush;
```

若出现 restartRequired，停止后退出游戏；不要在同一进程再次尝试。硬崩溃时直接保留已落盘文件，即使没有 receipt 也有价值，不为凑齐文件重复操作。

**完成后告诉我“已完成”，以及“直接地面组”或“墙→地顺序”。** 不用手工整理或上传日志。我会从游戏目录读取本次新增的 `portal_group_preparation_*.input.jsonl`、对应 `*.receipt.json`、`portal_l4d2_traversal.log`，以及如有的 movement / `.groups.jsonl`，核对 build、SHA、首次错误与 cleanup，并归档到新阶段证据目录。

本轮只收准备故障证据；不会凭 ready 回执、计数平衡或成功短走提升 C02/C04/C05 验收。若没有复现，记录实际门位和顺序，再决定是否需要下一次，不扩大成泛采样。
