# C03：本地玩家命令、移动与碰撞查询关联

**2026-10-23 最新结果：** [第二轮](c03-round2-analysis.zh-CN.md)4,364 次 BBox→ListRay 全覆盖，1,019 对移动结果一致，基线关联子项收口。已确认绕过 BBox 的辅助查询；完整替代语义与 C02/C04 仍独立验收。以下前期记录保留历史日期和边界。

2026-10-21 交付，2026-10-22 实测更新，`codex/portal-official-mechanism`。**第一轮已证明双域命令→移动→BBox 的关联，并观察到少量 BBox→TraceRay；主要列表查询 slot8 尚未覆盖，C03 未闭环。** 见 [第一轮分析](c03-round1-analysis.zh-CN.md)。BSP 分支固定在 `f32267b7a16ce56b4505305fb97f44d4b25584e9`。下文保留交付时的设计与验收边界。

## 为什么先做这一轮

[C04 第二轮](c04-round2-analysis.zh-CN.md)观察到普通玩家有效无物理代理基线，TraceBox 记录没有命令归属。它不能回答玩家 movement 实际用了哪些查询，也不能证明门洞替代碰撞接入点。此次先补调用关联，C04 的创建／销毁、启用条件、过滤和 shadow 回写验证继续保留。

## 记录的调用关系

服务端以实际 `PlayerRunCommand(player, command)` 建立根，客户端以实际 `Prediction::RunCommand(player, command)` 建立另一根。每次调用有独立 ID；同一个 command_number/tick_count 的客户端重放保留多条根，不能假定与服务端一一对应。

```text
Command root（server 或 client）
 ├─ SetupMove / FinishMove（已挂钩的客户端入口）
 └─ ProcessMovement(player, move)
     └─ PlayerMove / WalkMove / FullWalkMove / 已验证其他阶段
         └─ TracePlayerBBox
             └─ EngineTrace::TraceRay（最终引擎 trace）
                 └─ VPhysics::TraceBox（若真实调用；单个模型原始 trace）
```

这是一张待验证的调用路径图，记录器保留实际树形关系，包括跳过某层的调用。Query 在根内、但没有经过 ProcessMovement→BBox 的路径时单独报告，不算“已观察到玩家 hull 查询链”。根外查询只计为 unscoped，绝不补最近命令。客户端 Categorize/Try/Step 和 CheckStuck 具体命名未验证，明确列入缺口；不能由本探针推断这些阶段不存在。

阶段只围住原函数调用。ProcessMovement 的真实参数提供 player 与 CMoveData，不使用未经验证的 gameMovement+4/+8 推断参与者。记录原调用前后的 origin/velocity/buttons/stepHeight，属于现有 SDK 布局下的观察值，仍需实测合理性校验。

## 新入口的静态证据

见 [manifest](evidence/c03-static-manifest.json) 与生成脚本 `evidence/collect_c03_static.py`。冻结游戏版本的三个模块 SHA、PE、vtable 项和入口字节写入 `PortalMovementProbeFingerprint.h`。

| 模块／入口 | 已核对证据 |
| --- | --- |
| engine TraceRay | 服务端表 RVA `0x3873fc` 和客户端表 `0x387474` 的 slot 5 均指向 `0x179760`；thiscall，四个栈参数，`ret 0x10`，函数尾 `0x179e2b` |
| server ProcessMovement | 表 `0x68d66c` slot 1 → `0x2d40d0`；thiscall(player, move)，`ret 8`，函数尾 `0x2d411e` |
| client ProcessMovement | 表 `0x5bdb44` slot 1 → `0x278870`；复用已有 hook，本轮不重复安装 |
| native TraceBox | 复用 C04 已验证 slot 36 的唯一 trampoline；不再创建第二个同地址 hook |

新增两个 hook 安装前核验磁盘全文件 SHA、内存 PE、实际接口选中的目标以及带重定位掩码的入口。校验失败拒绝开始。C04 的只读安装负责固定 DLL 驻留；停止采集不卸载 hook，测试结束应退出游戏。新代码不改变 trace、Ray、玩家、CVar 或 BSP；C03/C04 采集互斥。

## 数据协议及解释

`portal_movement_probe start|stop|status`，默认关闭。每次最多 30 秒墙钟／65536 事件。回调只写固定内存，不格式化文本或写文件。停止后输出游戏 DLL 同目录 `portal_movement_probe_UTC时间_PID_epoch.jsonl`；写失败保留缓冲，可 stop 重试。

schema `c03-movement-1`：header 保存 epoch、模块身份、两域 player/movement、QPC frequency 和未验证阶段；event 保存 seq/root/parent、domain、cmd/tick、线程、frame、caller、原始 80 words、读取有效位、进入/退出时间及 complete；footer 保存总数、容量损失、锁竞争、未闭合与根外查询计数。事件按进入顺序排列，不能将它误认为退出顺序。

| Kind | payload（word 下标）与有效位 |
| --- | --- |
| Command=0 | buttons 0（bit 0）；viewangles＋forward/side/up 1—6（bit 1）；hasbeenpredicted 7 的低字节（bit 2） |
| Process=1 至 Categorize=7、Setup=11、Finish=12 | 前态从 0、后态从 16 开始：move 指针、origin 3 words、velocity 3 words、buttons、stepHeight；两态各占 bit 0—3 / 4—7 |
| BBox=8 | start 0—2（bit 0），end 3—5（bit 1），mask 6，group 7；trace84 在 29—49（bit 3） |
| Engine=9 / Native=10 | Ray80 在 0—19（bit 0），mask 20，filter/convexInfo 21；Native 另有 model 22、origin 23—25（bit 1）、angles 26—28（bit 2）；trace84 29—49（bit 3）；输入 Ray 复读成功 bit 5，word 50 标记逐字节相同；可选 axis 52—63（bit 4） |

原生模型查询与最终引擎结果分别保留，不能要求两者所有 flags 相同；引擎会组合查询。玩家 BSP hull 也不一定经过 TraceBox，原生调用数为零是要解释的观察，不是自动开启代理的理由。

解析命令：

```powershell
C:\Python314\python.exe tools/analyze_portal_movement_probe.py <采集文件> --output <分析.json>
```

- 退出 2：格式、身份或调用树矛盾。
- 退出 3：丢样、未闭合、读取失败、异常停止或双域／共同命令覆盖不足。
- 退出 0：本次完整数据观察到两域的 Process→BBox→Engine 链及共同 cmd/tick。**不代表完整 movement 阶段已验证，更不代表官方传送门机制通过。**

发生容量或帧边界停止时，仍在执行的节点保留 incomplete，不伪造返回结果。线程竞争宁可报告丢样，不能接到错误的父节点。

## 实测后如何决策

1. 先看两域身份和共同 command/tick、预测重放数量、实际链路及 origin/velocity 的合理性。
2. 分析贴墙、落地、蹲伏时 BBox 与 Engine 的 hull/flags，判断 native 查询是否参与；用真实 caller 补查未命名的 stuck/ground 路径。
3. 再用这些真实玩家查询作为 C02 组合几何的对照输入，解释 `allsolid`、初始重叠及 ground 约束。此时才有依据设计替代查询接入，不直接接管碰撞。
4. C04 仍独立验证代理生命周期、启用与过滤。只有替代查询和物理反馈两条链同时成立，才进行“原 BSP 不变、玩家可停在门洞并退回”的最小闭环。

游戏操作见 [C03 第一轮步骤](c03-game-capture.zh-CN.md)。现有视觉、signed fall／眼位连续性资产保留；此次不重测穿门体验。

## 交付前验证（10 月 22 日收尾）

- 记录器 C++、C04 记录策略、日志策略与日志运行测试通过；Python 全发现 29 项通过（其中 C03 14 项）。合成测试均明确不作为游戏运行证据。
- DLL 与 Launcher 均按 solution 的 Debug x86→Win32 映射、v142/x64 host 独立构建通过；DLL 仅保留 convar.cpp 原有 5 个 C4355 警告，0 错误。初次自定义中间目录构建遇 MSB6003／C1041，失败日志保留，最终改为固定的绝对项目目录；没有修改项目工具集或生产构建设置。
- 一次独立只读审查发现解析器的重叠兄弟节点与非有限浮点值可误判完整，均先补失败回归再修正，全套 29 项通过。没有遗留的审查阻塞项；实际双域覆盖、自然移动和采集性能仍须游戏确认。
- 候选以工作区源码快照、文件哈希和部署清单保全，未把此前未提交研究混入新提交。BSP 分支保持原 ref。此次不推送、合并或启动游戏。

## 2026-10-23 第二轮增量

slot8 列表查询、逐条 BBox 覆盖和 old-buttons/ground 观察已进入新候选；上文 schema1 和两 hook 记录为历史设计。当前协议与边界见 [列表查询增量](c03-list-query-extension.zh-CN.md)，实测见 [第二轮步骤](c03-round2-game-capture.zh-CN.md)。C03 运行覆盖仍待第二轮日志验收。
