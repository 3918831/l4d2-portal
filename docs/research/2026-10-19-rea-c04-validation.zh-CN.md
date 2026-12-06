# REA + Ghidra 部署与 C04 实测

日期：2026-10-19，Asia/Hong_Kong。承接 [适用性评估](2026-10-19-rea-l4d2-assessment.zh-CN.md)。

**结论：开发机依赖、Codex MCP 注册和配套技能已就绪；通过实际注册参数启动的 MCP 已完成当前 `server.dll` 的 C04 静态复核。REA 可以帮助这项逆向工作，但默认自动分析不能保证识别全部入口，本次完整复核使用了六个已有证据支持的函数入口 seed。**

本次不是游戏运行验证：没有启动游戏、注入、部署新 Mod 或改变开关。创建/销毁路径存在及其静态字段访问得到复核，实际 controller 生命周期、运行开关值和 solver 回调仍未观测。

## 部署结果

| 部件 | 结果 |
| --- | --- |
| Node.js | 复用 `v24.14.0` |
| 完整 JDK | 复用 `C:\Program Files\Java\jdk-21.0.12.1`；java/javac 都实际运行通过 |
| REA | 从官方 npm registry 安装固定版本 `6.7.0`；用户全局 CLI，带匹配的 Windows native bundle |
| Ghidra | 安装官方 `12.1.4`，位于 `C:\Users\Administration\AppData\Local\Programs\ghidra_12.1.4_PUBLIC` |
| MCP | `C:\Users\Administration\.codex\config.toml` 新增 `[mcp_servers.rea]`；使用绝对 Node/入口路径，provider 为 ghidra |
| 技能 | 安装 `C:\Users\Administration\.agents\skills\reverse-engineer-anything`；版本 42，与 207 个工具对齐 |
| 备份 | `C:\Users\Administration\.codex\config.toml.rea.backup`，10,278 字节 |

下载的 Ghidra 官方文件为 `ghidra_12.1.4_PUBLIC_20260921.zip`，569,649,598 字节；SHA-256 与 GitHub release asset 元数据一致：

```text
ddac49f903da9d5bac833e5cc79395098b9c33cfd3279be5f31bd00387d2d4db
```

REA native artifact 摘要与包内 manifest 一致。原 Codex 配置与备份经过 TOML 解析比较，删除新增的 rea 条目后语义一致。未配置其他 Agent 客户端，未改变系统默认 Java。`codex mcp get rea --json` 实际返回 enabled/stdio；最终 `doctor --provider ghidra --client codex --skill --json` exit 0、healthy=true。

当前 MCP 设置为 startup 30 秒、每次工具调用 1,020 秒，Ghidra 启动预算 900,000 毫秒。通用注册没有写入 C04 专用 seed。

需要区分两个状态：**独立 MCP 客户端已按真实 Codex 注册参数完成端到端分析**；本次原聊天是在注册之前启动的，不能据此声称其工具列表已热更新。重启/重连 Codex 后，新的 Agent 会话才可直接发现 `rea` 工具和新技能。现有客户端的配置方式见 [官方 MCP 文档](https://learn.chatgpt.com/docs/extend/mcp?surface=cli)。

## 目标与证据身份

实际目标是：

```text
J:\Games\Left 4 Dead 2 v2.2.4.3\left4dead2\bin\server.dll
SHA-256: 278a48dbc2668d6a9e826b3ba47ce798e343b46d4f8b26eda30e8ccc72f1d3dd
大小: 9,130,176 字节
PE machine: 0x14c / x86
Image base: 0x10000000
```

与此前 C04 目标一致。复制到 `.superpowers/rea-c04/inputs/server.dll` 后校验；Ghidra 再导入 REA 私有不可变副本。源路径和分析临时卷的实际 native admission 都报告 NTFS。分析结束后重新计算游戏原文件与副本 SHA-256，保持一致。

可持久复核的资料：

- [验证索引](rea-c04-2026-10-19/verification.json)：20 项交叉检查、21 次调用耗时、15 条 Evidence ID、分析 profile digest 和未解析调用。
- [Evidence bundle](rea-c04-2026-10-19/evidence-bundle.json)：392,856 字节，包含实际返回的伪代码、汇编、引用和覆盖限制；已用 `rea evidence-import` 验证，返回 imported=15、unknowns_added=0。
- [独立 PE 读取](rea-c04-2026-10-19/independent-pe.json)：原文件的槽位指针、入口字节、默认值与文件偏移。
- [入口 seed](rea-c04-2026-10-19/c04-known-entries.tsv)：六个已有入口，仅声明函数，无名称或原型。
- [安装核验](rea-c04-2026-10-19/installation.json)及[最终就绪/清理](rea-c04-2026-10-19/readiness.json)。

Evidence bundle SHA-256：`fcb05d6ddfde392e97c5d4512a388185211c48822df538792c5df17a3a5f2b80`。完整驱动、调用计划、失败记录、原始响应和分析快照保存在本机 ignored 目录 `.superpowers/rea-c04/`，不把它们误认为已纳入 Git 的文件。

## 三次执行分别证明什么

| 执行 | 结果与解释 |
| --- | --- |
| run1 | 验收脚本误用旧版 SDK 的第三参数位置，实际落入 60 秒超时。修正为 SDK v2 的第二参数 options；不是 Ghidra 目标不兼容。失败、导出和关闭记录保留。 |
| run2，默认导入 | 完成自动分析并找到开关字符串，首次查询 355,050 ms；对象 xrefs 12 ms。随后查询已知注册入口失败，默认分析未将该入口识别为可反编译函数，数字选择器又回退到文件偏移解析。保留这项覆盖限制，不称为自动复核全部通过。 |
| run3，已知入口 seed | 六个函数全部创建成功，零失败、零未映射，无人为命名或原型。21 次 MCP 调用全部成功，形成 15 条分析 Evidence；20 项交叉检查全部通过，关闭后 cleanup_pending=false。 |

run3 的 seed 摘要为 `c9d4f150c81b5a7fd2d10faa98b21676228664546d4cfe91602f8b5636793b9b`，被纳入返回的 analysis profile。它支持“已知入口上的语义复核”，不证明 REA 能在完全未知目标里全自动找齐这六个函数。seed 机制与 Windows 只读边界见 [上游 Windows Ghidra 指南](https://github.com/morluto/rea/blob/rea-agents-6.7.0/docs/windows-ghidra-p0.md)及[导入配置说明](https://github.com/morluto/rea/blob/rea-agents-6.7.0/docs/installation.md#ghidra-import-language-and-analysis-seeds)。

## C04 已知链路的复核

下表均为 RVA。`FUN_...` 才是本次分析器标签；CTerrorPlayer、CCSPlayer、CBasePlayer、SetupVPhysicsShadow 等语义名称沿用既有指令/虚表/参考源码对应，不是新找到的 PDB 符号。

| 环节 | 本次返回及独立核对 |
| --- | --- |
| 开关注册 `0x599a50` | 字符串位于 RVA `0x68f014`，引用在 `0x599a5f`。伪代码包含开关名称和说明；对象引用在 `0x599a64`。独立 PE 字节证实这里设置 ECX 为 `0x1084de50`，默认值指针 `0x105c6138` 指向 `30 00`，即字符串 `0`。 |
| CTerrorPlayer 初始化 `0x2ffe50` | 读取 `DAT_1084de6c` 的 parent `+0x30` 整数值；非零尾跳 `0x241180`，为零通过虚表 `+0x294`，即 32 位 slot165 调用。 |
| CCSPlayer 路径 `0x241180` | 调用 `0x170fb0`，然后检查 `this+0x1dd8` 的 controller 指针并进行后续虚调用。 |
| CBasePlayer 路径 `0x170fb0` | 调用者列表包括 `0x241180`；被调用者包括 `0x170d60`。伪代码把 `player_stand`、`player_crouch` 与这次 setup 调用关联起来。 |
| SetupVPhysicsShadow 对应 `0x170d60` | 可见站立/蹲伏对象写入 `+0x1ddc`、`+0x1de0`；通过环境虚表 `+0x6c` 调用得到的指针写入 `+0x1dd8`。 |
| 销毁路径 `0x16aa60` | controller 非空时通过环境虚表 `+0x70` 调用，随后明确写零 `this+0x1dd8`；还分别清理并清零 `+0x1ddc`、`+0x1de0`。 |

以既有 CTerrorPlayer 虚表 RVA `0x6973b4` 为基准，两处槽位使用 Ghidra `read_bytes` 与原始文件独立比对：

| 槽位 | 表项 RVA | 原文件 / Ghidra 字节 | 目标 RVA |
| --- | --- | --- | --- |
| slot464 | `0x697af4` | `50 fe 2f 10` | `0x2ffe50` |
| slot165 | `0x697648` | `60 aa 16 10` | `0x16aa60` |

初始化关键汇编为：

```asm
0x102ffe53: MOV EAX, [0x1084de6c]
0x102ffe58: CMP dword ptr [EAX + 0x30], 0x0
0x102ffe5c: JZ 0x102ffe64
0x102ffe5f: JMP 0x10241180
0x102ffe66: MOV EAX, dword ptr [EDX + 0x294]
0x102ffe6c: CALL EAX
```

销毁函数在 `0x1016aa8b` 明确执行 `MOV dword ptr [ESI + 0x1dd8], 0x0`。这些结果与 [C04 第一轮静态证据](portal-official-rebuild/c04-round1-analysis.zh-CN.md)吻合，增强了已知生命周期链和字段定位的可信度。

## 可用性收益与限制

**已经测得的收益：** 对固定目标和入口，Agent 可以在同一会话中读取结构化引用、调用关系、伪代码与指令，给每条结论保存 Evidence ID，再与原文件字节比对。此次不再需要逐段手工拼接 objdump 输出才能看到条件分支和三处对象字段的关系。

**不能外推的结论：** 这没有证明本次游戏会话执行了该初始化/销毁路径，也没有证明两个相关开关的实际值，更没有证明默认值是 C04 controller 读零的唯一原因。探针读取有效位、运行值与回调样本仍要补齐。

工具输出本身也展示了需要人工判断的边界：

- 初始化虚调用 `0x102ffe6c` 仍报告 unresolved；我们通过既有虚表身份和独立槽位字节把它与销毁函数联系起来，不能称为 REA 自动解析了所有虚调用。
- 没有匹配 PDB。初始化 dossier 的原型仍为 `undefined FUN_102ffe50()`，而汇编有 `RET 0x8`；setup 的伪代码调用处和定义处显示的参数数量也不完整。不能直接把反编译原型当成 hook/调用 ABI。
- 部分函数 dossier 附带大量引用和 p-code。此次初始化 dossier 约 113 KB、清理 dossier 约 270 KB，而单独汇编/伪代码查询更小。后续宜先用 focused 工具，必要时分页读取 retained Evidence。
- Windows provider 仍是实验性只读 P0；没有借此建立可人工持续编辑的 Ghidra GUI 项目，也没有验证全部 26 项 provider 操作。

## 时间、稳定性与清理

run3 首个查询包含导入、自动分析和桥接启动，耗时 338,674 ms，约 5 分 39 秒；run2 默认导入约 5 分 55 秒。这是两次具体观测，不是性能保证或 seed 加速证明。Java 工作集曾观测到约 1.3 GB，不是完整峰值或硬上限。

同一 run3 会话中，普通引用、字节和单独伪代码查询约 6–36 ms；首次函数 dossier 约 99–159 ms；相同初始化 dossier 再读 15 ms，函数身份、汇编和伪代码一致。这支持持续保留一个分析会话，避免每个问题重新启动 CLI。

关闭前已导出 Evidence 和约 659 KB 的分析快照。关闭后会话 open=false、cleanup_pending=false；本次 Java PID 和受控临时目录均不存在。游戏原文件 SHA-256 未改变。

## 如何开始使用

按 [REA + Ghidra 使用说明](../rea-ghidra-usage.zh-CN.md)操作。无需把 REA 加入 C++ 工程，也无需每次先启动 Ghidra GUI；它属于开发机/Agent 环境，Ghidra headless 按需启动。

此前本机已有 Node/JDK 和游戏目录中的 Mod DLL/启动器，缺少 REA/Ghidra/MCP 接入。现在依赖与注册均已部署；当前原聊天仍需重连后才能直接发现新工具。后续优先用于 C04 生命周期调查和签名/调用现场核查，继续保持静态事实与运行证据分开。
