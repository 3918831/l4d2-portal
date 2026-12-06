# REA + Ghidra 使用说明

适用环境：当前 Windows x64 开发机，L4D2 Windows x86 DLL 静态分析。部署与实测记录见 [C04 复核报告](research/2026-10-19-rea-c04-validation.zh-CN.md)。

## 它安装在哪里

REA 是开发工具，不是游戏插件，不加入 `l4d2_base.sln`，不复制到游戏目录。

| 部件 | 本机位置 |
| --- | --- |
| Node.js | `C:\Program Files\nodejs\node.exe` |
| REA 6.7.0 | `C:\Users\Administration\AppData\Roaming\npm\node_modules\rea-agents` |
| Ghidra 12.1.4 | `C:\Users\Administration\AppData\Local\Programs\ghidra_12.1.4_PUBLIC` |
| 复用的完整 JDK 21 | `C:\Program Files\Java\jdk-21.0.12.1` |
| Codex MCP 配置 | `C:\Users\Administration\.codex\config.toml` 的 `[mcp_servers.rea]` |
| 配套技能 | `C:\Users\Administration\.agents\skills\reverse-engineer-anything` |

调用关系：Agent → REA MCP → Ghidra headless → 目标 DLL 的静态副本。这里没有加载 DLL 到游戏、执行 DLL 入口或自动开始游戏测试。

日常使用不需要克隆 REA 源码，也不需要先手动打开 Ghidra 窗口：Codex 启动注册的 REA 服务，第一次需要深度分析时，REA 再按需启动 Ghidra headless。当前注册是用户级配置，可供这个用户的 Codex 项目使用；它不是仓库里的 npm 依赖。

此前本工程已存在 DLL/启动器部署和 C04 调查资料，但 REA MCP 与配套技能尚未配置。安装历史和最终验收状态以复核报告为准。

## 在 Agent 中开始

完成配置后重启/重连 Codex，让新会话加载 `rea` MCP 和配套技能。配置文件存在、独立 MCP 客户端调用成功、当前聊天实际获得工具，是三个不同状态。不要在缺少工具时反复安装全部依赖。

可直接提出明确任务，例如：

> 使用 REA 的 Ghidra 后端，对当前测试安装的 server.dll 做只读分析。先记录 SHA-256 和映像基址，搜索 sv_turbophysics_shadow，查字符串和对象引用，复核 C04 的初始化/创建/销毁链。分别列出汇编事实、反编译推断、未解析虚调用和还缺的运行证据。结束前导出 Evidence 并关闭会话。

不必每次先运行 doctor 或 setup；工具已连接时直接分析。仅出现环境/连接错误时做针对性检查。新版本游戏 DLL 必须重新记录哈希，不能沿用旧 RVA。

## 在 PowerShell 中开始

MCP 注册中的环境变量只传给 REA 服务；独立 PowerShell 命令需要设置本次 shell 的变量，不改变系统默认 Java。

```powershell
$env:JAVA_HOME = 'C:\Program Files\Java\jdk-21.0.12.1'
$env:GHIDRA_INSTALL_DIR = 'C:\Users\Administration\AppData\Local\Programs\ghidra_12.1.4_PUBLIC'
$env:REA_ANALYSIS_PROVIDER = 'ghidra'
$env:REA_GHIDRA_STARTUP_TIMEOUT_MS = '900000'
$env:GHIDRA_HEADLESS_MAXMEM = '2G'

$reaEntry = 'C:\Users\Administration\AppData\Roaming\npm\node_modules\rea-agents\scripts\rea.mjs'
& 'C:\Program Files\nodejs\node.exe' $reaEntry --version
& 'C:\Program Files\nodejs\node.exe' $reaEntry doctor --provider ghidra --json
& 'C:\Program Files\nodejs\node.exe' $reaEntry --help
```

若 npm 的命令目录在 PATH，也可以使用 `rea` 代替上面的 Node + 入口路径。

常用命令示例：

```powershell
$target = 'J:\Games\Left 4 Dead 2 v2.2.4.3\left4dead2\bin\server.dll'
Get-FileHash -LiteralPath $target -Algorithm SHA256
& 'C:\Program Files\nodejs\node.exe' $reaEntry inspect $target --provider ghidra --json
& 'C:\Program Files\nodejs\node.exe' $reaEntry search $target sv_turbophysics_shadow --kind strings --provider ghidra --json
```

先看本机版本的 `--help`/工具 schema，再调用陌生操作。连续调查优先使用同一个 MCP 会话：单独启动多条 CLI 命令可能重复承担 Ghidra 导入和自动分析成本。

## 本工程的调查规则

- 同时记录 DLL 哈希、PE machine、image base、RVA、VA 与必要的文件偏移。RVA 不能直接作为 Ghidra 的 VA 使用。
- 由字符串、xref、汇编、伪代码及调用现场交叉核验。`FUN_...` 是分析器标签，SDK 对应名称是研究推断。
- Ghidra Windows P0 是只读边界。不要把未提供的改名、注释、结构编辑或 GUI 控制能力当成已经支持。
- Ghidra 数据库字节不是游戏进程内存。静态读取不证明运行时 controller 非空、开关取值、solver 调用或碰撞正确。
- 结束前导出 Evidence；需要时保存分析快照，再 `close_binary`。确认清理完成，保留超时和未覆盖项。
- 本机分析环境需要对选定本地 NTFS 目录、Java 进程和本地回环通信有正常权限。受限沙箱中的拒绝不等于 Ghidra 不支持目标。

## 已知入口没有被自动识别时

本次默认导入找到了 C04 开关字符串，却没有把已知的静态注册入口识别为可反编译函数。这属于自动分析覆盖限制，不能把查询失败解释成目标中没有该函数。

REA 支持 `REA_GHIDRA_SEED_FILE` 指向 TSV，在自动分析前声明已核实的函数/代码入口。格式为 `0x地址<TAB>function`，地址是目标的 VA。seed 的 SHA-256 会进入分析配置；提供入口不等于证明函数名称、参数类型或行为。

seed 必须与目标 DLL 哈希绑定，用目标专用 CLI/独立 MCP 进程应用，不应把某一游戏版本的地址永久写进用户级通用 MCP 环境。正常 Agent MCP 注册保持无 seed，供其他目标使用。此次复核的 seed 和驱动程序保存在 `.superpowers/rea-c04/`，实际应用及复核结果见报告。

REA 自有代码为 MIT；Ghidra/Node/JDK 按各自许可使用。采用这条路线不需要另购 IDA，也不需要单独给 REA 配置模型 API key；推理由现有 Agent 环境承担。

## 更新与恢复

### 2026-10-25 客户端超时后的复核

本次 `client.dll` 的 `analyze_function` 返回 `provider_timeout`，超过已配置的 900,000 ms；日志显示 headless 启动约 5 秒后已进入 `ANALYZING all memory and code`，不是未找到 Java 或 Ghidra。服务端同配置自动分析用时 342 秒并成功提供指令证据。客户端错误包含导入资源/缺少 PDB 等提示，但现有截断日志不能确认具体慢分析器或内存瓶颈，不能将最后一条 warning 直接当作根因。

后续 `binary_session` 实测 `alignment=aligned`、Ghidra prerequisite 各项检查通过、`open=false`、`cleanup_pending=false`；此前关闭请求已成功返回。因此没有基础安装或持续遗留会话的证据。详见[部署复核](research/portal-official-rebuild/evidence/c02-outer-2026-10-25/deployment-followup.json)及[原始超时诊断](research/portal-official-rebuild/evidence/c02-outer-2026-10-25/client-timeout-diagnostic.json)。

当前 provider 要求全模块默认自动分析完成后才提供结果；改用 `inspect_native_instruction` 不能绕过这一前置条件。超时/取消后重新查询可能重新导入，不能当作低成本降级。后续应保存完整分析日志，定位耗时分析器，在目标专用配置中验证必要的预算或 analyzer 调整；不因本次超时重装整个工具链，也不未经验证就全局关闭分析器。本次未改任何部署配置。

本次先固定 REA 6.7.0 与 Ghidra 12.1.4，保持复核可重现。不要在调查中途自动升级整个工具链。需要更新时先确认发布包、Windows native bundle、工具 schema 和样本查询，再刷新 MCP 注册并重连。

REA setup 会为原有 Codex 配置生成备份。恢复时先保存当前配置，只移除或恢复本次 REA 条目，保留其他 MCP/模型/插件设置；不要直接覆盖之后发生过其他修改的整份配置。

一手说明：[REA Windows Ghidra](https://github.com/morluto/rea/blob/rea-agents-6.7.0/docs/windows-ghidra-p0.md)、[REA 安装与生命周期](https://github.com/morluto/rea/blob/rea-agents-6.7.0/docs/installation.md)、[Codex MCP 配置](https://learn.chatgpt.com/docs/extend/mcp?surface=cli)。
