# L4D2 TAS 工具入口与回放边界核查

研究日期：2026-09-08。范围：用户提供的四个链接及其作者直接关联的 Movement Reader；为“固定环境、单人一小关、先证明自动寻路优化”提供工具证据。本文是研究笔记，不是已批准的设计或实现规格。未安装插件、未运行游戏、未验证当前游戏版本兼容性。

## 四个入口分别是什么

| 用户链接 | 已核实身份与作用 | 源码和证据边界 |
|---|---|---|
| [AlliedModders 304789](https://forums.alliedmods.net/showthread.php?t=304789) | n491 的 **[L4D2] Speedrunner Tools**，SourceMod 插件。作者称其扩展 Workshop 版的 Nerd 模式；提供重启、客户端命令、快速装填、idle／接管、实体事件到 VScript 等能力。 | 作者主帖索引列出版本 `1.4.20`、`sm_speedrunner_tools.sp` 和 `st_signs.txt` 附件，要求 gamedata 签名；本次未取得附件内容。[可检索的作者主帖](https://forums.alliedmods.net/showthread.php?mode=threaded&p=2574530) |
| [Workshop 510955402](https://steamcommunity.com/sharedfiles/filedetails/?id=510955402) | **Speedrunner Tools**，作者列表为 シェイディ♑、vintik、sopor。包含脚本和 UI，关联 API、命令说明、Full Pack。 | [作者命令说明](https://steamcommunity.com/workshop/filedetails/discussion/510955402/1489992713712703885/) 区分 Nerd（分段／TAS）、RTA、SP；`!bhop2` 仅适用于房主，其客户端输入方案有范围限制。未找到经身份确认的作者 GitHub 仓库。 |
| [AlliedModders 291999](https://forums.alliedmods.net/showthread.php?t=291999) | n491 的 **[L4D2] Auto Bunnyhop**；按住跳跃键时辅助连跳，`!autobhop` 开关。 | 作者主帖索引列出 `1.3.2`、`sm_bhop.sp` 附件；这不是自动寻路或通用动作搜索器。[主帖索引入口](https://forums.alliedmods.net/showthread.php?p=2481018) |
| [AlliedModders 302498](https://forums.alliedmods.net/showthread.php?t=302498) | **[L4D2] Auto Commonboost (BETA)**；[SourceMod 官方插件目录](https://sourcemod.net/plugins.php?mod=6&order=0&search=1&sortby=title&title=l4d2) 列出作者 n491，ST 主帖也直接指向该链接。 | [作者 API](https://steamcommunity.com/sharedfiles/filedetails/?id=1455798758) 将此插件关联到普感借力跳及 `OnAutoCB` 事件。该帖正文／源码未取得，不能确认其算法、精度、当前版本。作者在 [Commonboost Instructor](https://steamcommunity.com/sharedfiles/filedetails/?id=511111948) 评论中另给出娱乐用途的更容易版本，不能据此声称原插件保证每次成功。 |

Workshop 页的抓取结果同时出现移除／不兼容提示、订阅 UI 和作者内容。这不足以确认实际下架状态或当前安装可用性，本研究不据这些通用页面提示作兼容性结论。

## 最相关的补充：Movement Reader

[作者主帖：Movement Reader，309141](https://forums.alliedmods.net/showthread.php?t=309141) 列出版本 `1.5.23`（主帖编辑日期 2024-12-25），用于动作录制、回放、分段；附件为 `sm_amovement_reader.sp`、`st_signs.txt`。

必须保留的证据：

- 文件字段含 `buttons:pitch:yaw:weapon:origin:velocity:flag`。
- `st_mr_exrec=1`、`st_mr_explay=1` 默认允许位置／速度向量的录制和回放。
- `st_mr_no_teleport` 只描述禁止回放**开始前**的传送；不能代替关闭上述向量回放。
- 作者注明 Legacy Mode 不使用 exrec／explay。
- `st_mr_save` 将 `default.txt` 复制为 `quicksave.txt`；这是动作文件备份，不是世界快照。
- `st_mr_goto` 跳转文件行；“逐帧交互”示例使用 `host_timescale 0.01/0.25`。说明中没有证明暂停后恰好推进一个服务器 tick。

以上均来自同一 [作者主帖](https://forums.alliedmods.net/showthread.php?t=309141)。**推论：默认回放成功不能作为纯输入经过原生运动／碰撞后成功的证明。** Legacy 可作为待核查入口，但没有源码和实测证据时，不能承诺它没有其他状态修正。

## 脚本层能做什么，不能由文档推出什么

[Speedrunner Tools API](https://steamcommunity.com/sharedfiles/filedetails/?id=1455798758) 提供 `ST_MR` 录制／回放／分段，`OnPlayLine` 按动作文件行回调，以及 `OnPlayEnd`；`g_ST.tick` 是速通计时 tick。API 还包含关停 Director、生成道具／感染者、实体传送等场景工具。文档区分部分控制台命令延迟一帧与基于 ConVar 的 `ST_*` 调用。**推论：脚本可编排测试场景，但这些接口名称本身没有保证动作文件行与模拟 tick 严格一一对应，也没有保证确定性。**

[作者简化教程](https://steamcommunity.com/workshop/filedetails/discussion/510955402/1327844097117371575/) 使用 `vs_st_speedrun.nut`、重启、物品布置和触发器执行动作，适合作为固定场景的参考。未发现这些已读作者说明承诺全世界 save/restore、RNG 全量恢复、自动搜索最优动作序列或最优性证明。

在本次已读材料中，速通录制便利、HUD、movement 文本和 `.dem` 创建不能等同。没有取得“搜索输出自动转换为原生 demo 并完整验收”的工具证据；demo 生成与验证应另做。关联仓库既有研究：[L4D2 demo 参考项目](2026-09-07-l4d2-demo-reference-projects.md)。

## 下一步最小验证清单（研究建议）

1. 固定实际游戏 build、地图、tickrate、插件与 gamedata；先取得并审查 `sm_amovement_reader.sp`，定位 `OnPlayerRunCmd`、`TeleportEntity`／位置／速度写入与 Legacy 分支。
2. 每轮从同一可验证初态重启。输入和实体状态分开记录；实体速度不可冒充输入移动量。
3. 独立记录每 tick 的原始动作、位置、速度、接地与碰撞结果；禁止中途位置／速度回填后重复执行候选动作，报告首次分歧 tick。
4. 只有上述重复执行稳定后，才把回放器接入动作搜索。自动寻路优化的成功条件应是相同规则下更短用时且真实通过碰撞检测。

证据获取限制：AlliedModders 直链、archive／print 变体及附件入口多次返回 403 或抓取错误；采用作者原帖的搜索索引内容交叉验证，并由 Steam 作者 API 补充。附件存在与附件源码已审计是不同结论；本文只确认前者。所有兼容性、Legacy 行为和重演确定性仍待目标环境实测。
