# Task 4 静态提取与模型尺寸候选（2026-12-07）

本次只回答：两扇门附近的 brush、static prop、displacement 能否完整提取；真实绘制的两种门模型 bounds 与 draw frame 是什么。不要求过门/跳跃/蹲伏，不恢复旧广泛验证。**这不是 Task 4 完成验收，也不是已接管移动的版本。**

**本次采集已完成：** `pe-6B15A96F` 实际采得墙—墙门对，数据已保全并完成[分析及实物凸体回放](task4-capture-analysis.zh-CN.md)。下列操作保留为历史记录，不再默认要求重采；后续根据属性/坐标的具体缺口准备新候选。

## 候选身份

- 构建：**`pe-6B15A96F`**，Debug x86，采集 schema 2。
- DLL SHA-256：`e041fb865f40d69aa47b43453c813c5250b5e583b61f89e2c0d739241f843c76`，2,133,504 字节。
- DLL 目标：`J:\Games\Left 4 Dead 2 v2.2.4.3\L4D2_Portal.dll`。只有[部署回执](evidence/task4-static-calibration-2026-12-07/deployment.json)确认后才表示已安装；游戏进程中的日志 build 仍需匹配上述身份。
- 保全包：`.superpowers/artifacts/task4-static-calibration-2026-12-07/pe-6B15A96F/`，含候选 DLL/PDB、launcher；`previous-game/` 保存本轮较早的候选，`baseline-game/` 保存上轮 `pe-6ADE08CC`（SHA `7882ed717b6c29cf0a3dfe8ddaa6a7516d624a52cad54c33b1be06f798c92cee`）。较早候选包与回执也保留。
- 候选的新命令默认关闭；未启动游戏或注入。沿用游戏目录中的 launcher；工作目录必须是游戏目录。不要向已加载旧 DLL 的进程再次注入。

部署回执已确认：游戏未运行时完成旧 DLL 备份及 SHA 核对，再将上述候选复制到游戏根目录；未覆盖原 launcher，未启动/注入游戏。

用户提供的模型已完成[离线轮廓测量和 VPK 身份核对](task4-model-assets.zh-CN.md)，本次仍需 bounds/draw frame 来核对实际运行时变换。新候选通过[独立审查及修正复审](task4-candidate-review.zh-CN.md)，原生累计预算计入部分失败，分析器要求完整 prop 形状数据。

## 开始

1. 使用新的游戏进程，在主菜单注入。按原来的方式启动游戏目录中的 `L4D2_Portal.exe`，等主菜单完成初始化，再进图。
2. 主菜单先关闭旧 BSP carving；然后进入原来的 `ssv1` 场景。若已在原图，也可退出本局后重新进图，确保原始场景。

```text
portal_bsp_phase1 0;
map ssv1;
```

3. 恢复你之前确认能恢复的场景/门位：蓝色墙门、橙色地面门。让两扇门完全打开，站在安全位置。必要时按原方式取得马格南传送门枪；无需改变其他宿主物理设置。
4. 开始一次采集：

```text
portal_static_probe start;
```

控制台应显示 `queued`，随后 `captured geometryComplete=...` 和输出文件路径。`refused` 表示前置条件没通过，不是采样成功；如出现 `restartRequired=1`，停止本轮并退出游戏，保留日志，不重试 native 操作。

## 操作

1. 朝蓝门看约 2 秒，再朝橙门看约 2 秒，确保两种模型都真正绘制。可以转身、轻微移位观察；不要穿门，也不要重放/关闭/移动门。
2. 查询状态：

```text
portal_static_probe status;
```

期望 `modelBounds=1/1`；正常提取期望 `geometryComplete=1`、`restartRequired=0`。若 bounds 仍为 0，朝对应门观察后再查一次即可；其他缺口无需猜原因或重复走跳，直接停止保存。

`geometryComplete` 只指本次固定区域的几何提取，不包含 prop trace 元数据、完整查询或孔径认证。没有 displacement/prop 的区域可以是完整空集合；分析时会同时检查全图 available 数量和候选数量，不能把空指针解释为无几何。

## 停止

```text
portal_static_probe stop;
portal_static_probe status;
```

此时应输出 `saved=1`、SHA-256 和路径，`active=0 pending=0`；临时 polyhedron `created==released`，`retained=0`。即使提取不完整也保存失败原因。之后正常退出游戏即可。

日志位于**游戏根目录**：`PortalStaticGeometry_*.jsonl`，同时保留通用日志 `portal_l4d2_traversal.log`（本次游戏目录没有 `TestLog.txt`）。回复“已完成”或告知停止时显示的异常即可，agent 直接读取，无需人工整理/上传。读取前先保全原始字节与 SHA，再运行：

```powershell
python tests/analyze_portal_static_capture.py '<日志绝对路径>' --build pe-6B15A96F --output '<分析 JSON 路径>'
```

本候选固定 `queryComplete=false`、`calibrationReady=false`，它们不是本次失败。bounds 只能提供尺寸观察；后续仍要将已测轮廓绑定到运行时坐标，并完成元数据、消费者阳性和 renderer/floor 共用校准。schema 2 中每个 VPhysics prop 的 solid 数量及形状必须逐项对应，保存的 piece 数量必须与 created 一致，累计 created 不超过 2,048。

## 恢复

完全退出游戏后，用保全包 `baseline-game/L4D2_Portal.dll` 恢复游戏根目录同名文件，按部署回执 baselineBackupSha256 核对。`previous-game/` 仅用于回到本轮较早的候选，不能代替上述上轮基线。仅新命令处于开启状态时，也可先执行 `portal_static_probe stop;` 关闭本次观察。不删除旧日志、不重置仓库、不恢复旧验证队列。
