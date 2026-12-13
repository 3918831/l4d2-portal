# Task 5 首轮真实命令/消费者对照候选（2026-12-11）

> 本候选两轮采集已完成，本文保留为执行历史；当前不要求重复。现安装减负版 pe-6B1B8CFE，最新结果、限制和下一步见[实采/卡顿分析](task5-participant-capture-analysis.zh-CN.md)。


候选 **pe-6B1AF443**，DLL SHA256 **`997572930854633952295ea490179c209792841fa683ec4775321cfbe5610e69`**，2,795,520 bytes。已安装到 `J:\Games\Left 4 Dead 2 v2.2.4.3\L4D2_Portal.dll`；包为 `.superpowers/artifacts/task5-participant/pe-6B1AF443/`。[安装与18项备份记录](evidence/task5-query-entry-2026-12-11/deployment.json)。启动器未改，agent 未启动/注入游戏，也未 commit/push。

## 本轮要回答的问题

真实 server/client 命令能否分别用完整 handle/serial、地图/门版本和独立 invocation 获得有效票据？真实 BBox/辅助 hull/列表、Ground 和 Position 参数能否进入新服务？新服务退出后原 ray/trace 是否逐字未变、模型是否全部释放？

观察器独立于旧 C03 recorder；只在新的有限命令显式开启时运行。每轮30秒、总计最多96条，按域、调用点和 hull/离面距离分组限额。静态对照使用明确的 world-and-props 条件，另外保留实际原 filter/list 和结果；Ground 的初始 trace 来自实际调用，Position 使用两次实际 mask。**没有替换 movement 返回值**，没有新增玩家写入、传送或 BSP 修改。过滤/动态阻挡差异、C04、下一物理步及真正穿越仍未验收，不能把两份结果有差异一律判为错误。

## 开始

1. 从已完全退出的游戏重新用原 `L4D2_Portal.exe` 启动；进入单人本地幸存者场景，恢复可正常走近的原蓝/橙门。两门完全打开后停止改门位，保持正常移动，关闭先前临时 noclip。
2. 关闭旧 BSP 实验开关，启动一次生产输入收集：

```text
portal_bsp_phase1 0;
portal_source_probe start;
```

3. 关闭控制台，用普通视角先后看见两扇门，等待几秒，再检查：

```text
portal_source_probe status;
```

应见 `outcome=bounded-production-complete`、`active=0`、`restartRequired=0`。本次收集给新进程建立当前门位的不可变几何输入；不重复旧双轮放门/24→12→24流程，也不需要重新校准后再次放门。若未完成，再看一下未被主视角绘制的门；出现 failed/refused/restartRequired 时停止本轮并保留日志。

## 动作

在蓝门前约两三步、可站立的位置执行：

```text
portal_participant_probe start blue;
```

关闭控制台，在约20秒内：正常步行靠近门面，停留约2秒；蹲下再站起，左右小移；安全地小跳一次，再退回两三步。可重复靠近/退回一次。无需强行穿门，也不用 noclip 或逐帧截图。期间不射击、关闭或移动门位，不切图、不重启生产探针。

然后停止并查状态：

```text
portal_participant_probe stop;
portal_participant_probe status;
```

在橙门附近按同样动作再做一轮，只有启动命令改成：

```text
portal_participant_probe start orange;
```

每轮到30秒或96条上限会自动结束保存；如果你操作较慢，结束后仍执行 stop/status 即可。没有采到某类罕见消费者不要求你自行补测，先保留实际结果交给 agent 分析。若明显卡住、异常移动、游戏错误或 `restartRequired=1`，直接进入停止，不反复 start。

## 停止

```text
portal_participant_probe stop;
portal_participant_probe status;
portal_source_probe stop;
```

最后一条会撤销生产输入，因此放在两轮对照都结束之后。关闭控制台等待一帧再退出整个游戏。回复是否完成、是否卡顿/异常即可；无需手工整理数据。

agent 下次应**先归档**游戏根目录新增 `portal_participant_probe_*.jsonl`、对应生产 JSONL 和 traversal/log，再读取分析。使用 `tools/analyze_portal_participant_probe.py` 核查：

- 两个域的真实请求及 invocation；static / Ground-value / Position-value 的实际覆盖与缺口。
- input→result→preservation→summary 链、`originalUnchanged`、canonical oracle 是否成功。
- owner cleanup、created/destroyed、原生失败阶段/输入和 restartRequired；没有结果不冒充 clear。
- ordinary 与 remoteRelevant 请求分别看差异，保留 terrain/deep-volume 和真实 filter/list 的已知限制，不用宽松容差自动判全通过。

## 回滚及边界

退出整个游戏后恢复本包 `stable-baseline/L4D2_Portal.dll`，应为 pe-6B197950，SHA `5b7e9e0ca66cd2e2c1876678f5156fb32d2a8f792ecac33127a40ed20bce112d`，所有日志保留。成功运行本候选只增加真实请求与寿命证据；Task4实际 native 消费者项、Task5整体、C04、历史准备失败和正常穿越显示继续开放。

中间候选 pe-6B1AF278（SHA `6c4d734b61535ec209fdc93f49518a1b2b641bd0ffdcb4a2234beebc7c7deb6d`）已封存，未由 agent 启动/注入；最终版本修正了同批 stop/status 互相覆盖的问题，操作说明仅用于 pe-6B1AF443。两次安装各自18项备份保留，稳定回滚副本已额外放入最终包。包内另封存477个源码/测试/工具/project文件的 ZIP，与构建清单核对。
