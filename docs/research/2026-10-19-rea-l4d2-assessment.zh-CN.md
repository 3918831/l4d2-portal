# REA 对本工程的适用性评估

日期：2026-10-19（Asia/Hong_Kong）。研究对象：[morluto/rea](https://github.com/morluto/rea)。

> 后续状态：同日已完成安装、Codex MCP 注册和带已知入口 seed 的 C04 静态实测，见 [部署与复核报告](2026-10-19-rea-c04-validation.zh-CN.md)。下文保留安装前评估时的状态与边界。

**结论：适合试用，优先采用 REA + Ghidra，承担 Windows x86 L4D2 DLL 的静态逆向调查；尚不能称为本机已经可用。** 它能补上目前 PE 读取脚本和 objdump 缺少的交互式反编译、交叉引用及函数关系查询，但运行时对象身份、调用约定及实际执行路径仍须独立验证。本次没有安装 REA、注册 MCP、启动 Ghidra/IDA、分析游戏 DLL 或修改产品代码。

## 证据范围与版本

- 已核查 README、安装与 provider 文档，并通过 GitHub connector 读取固定标签 `rea-agents-6.7.0` 的 package 和 Ghidra 源码。
- [6.7.0 发布页](https://github.com/morluto/rea/releases/tag/rea-agents-6.7.0)日期为 2026-10-18，对应提交 `27dc42d10249f0410904a75c0997842eb03b931c`。发布说明特别指出 6.6.0 曾打标签但未发布 npm，说明 Git 标签、README 和实际安装包需要分别核对。
- 本次网络环境不能解析 npm registry，未下载或验收 npm tarball。因此下述“源码支持”不等于已验证分发包或本地端到端运行。
- 更详细的上游证据见 [REA 上游研究](rea-upstream-research.md)。不使用星数或宣传语作为成熟度证明。

## REA 实际提供什么

工作关系为：代理 → REA 的本地 MCP/CLI → 已安装的分析引擎 → 目标文件。REA 本身是工具与工作流适配层，反编译依赖 Ghidra、IDA 或 Hopper；安装一个技能不等于安装分析引擎或建立 MCP 连接。[README](https://github.com/morluto/rea/blob/rea-agents-6.7.0/README.md)、[安装说明](https://github.com/morluto/rea/blob/rea-agents-6.7.0/docs/installation.md)。

固定标签下的实际实现可核对：

| 源码 | 本次确认的事实 |
| --- | --- |
| [package.json](https://github.com/morluto/rea/blob/rea-agents-6.7.0/package.json#L1) | 版本 6.7.0，MIT，Node.js 版本约束，CLI 入口与 Java bridge 打包清单 |
| [GhidraProviderCapabilities.ts:14](https://github.com/morluto/rea/blob/rea-agents-6.7.0/src/ghidra/GhidraProviderCapabilities.ts#L14) | Windows 原生 PE admission 列表包含 `x86`、`x86_64`、`arm`、`arm64`，不是仅支持 64 位目标 |
| [ReaGhidraBridge.java:430](https://github.com/morluto/rea/blob/rea-agents-6.7.0/bridge/ghidra/ReaGhidraBridge.java#L430) | 实际分发字节读取/搜索、函数与字符串目录、汇编、调用者/被调用者、伪代码、类型、指令和 xrefs 请求 |
| [ReaGhidraBridge.java:463](https://github.com/morluto/rea/blob/rea-agents-6.7.0/bridge/ghidra/ReaGhidraBridge.java#L463) | Windows transport 明确拒绝数据库命名和注释修改 |

结果保留目标身份、地址、证据来源和覆盖限制，适合与本工程已有 SHA-256/RVA/指令证据清单配合。这里的“memory reads”是 Ghidra 导入映像里的字节，不是读取正在运行的 L4D2 进程。类型查询也只反映数据库已有/恢复的类型，不能保证还原无符号 C++ 类布局。[原生调查说明](https://github.com/morluto/rea/blob/rea-agents-6.7.0/docs/native-investigation.md)。

## 后端选择

| 路线 | 对当前工程的判断 | 关键限制 |
| --- | --- | --- |
| REA + Ghidra headless | 首选试点；Windows x64 主机可以分析 x86 PE DLL | 上游仍标 experimental P0；需指定版本 Ghidra、完整 JDK、配套 Windows native bundle，以及本地固定 NTFS 路径 |
| REA + 已有 IDA Pro MCP | 已有许可和稳定环境时可考虑 | REA 再适配一个外部 MCP，必须匹配工具目录和生命周期契约 |
| REA + IDA Free native bridge | 可作后备试验，不作为首选 | 实验性 GUI 接入、云反编译和函数切换问题；能力不等同于 IDA Pro headless |
| Hopper | 当前 Windows 环境不优先 | 上游 Hopper 安装/运行路线主要面向 macOS/Linux |

Ghidra Windows 路线在固定发布标签中已明确接受 x86 DLL，并提供 `--x86 --dll` 的源码/打包验证入口；不能误读为只有 main 才有该功能，也不能把极小夹具验证扩大为对大型 L4D2 DLL 的保证。Windows P0 只读，不控制 Ghidra GUI，不复用用户现有 Ghidra 项目，临时分析项目会在关闭时删除。应导出 Evidence/合适的快照来保存成果。[Windows P0 文档](https://github.com/morluto/rea/blob/rea-agents-6.7.0/docs/windows-ghidra-p0.md)。

IDA 接入有三个独立边界：

1. attached 模式已知匹配 `ida-pro-mcp` 1.4.0 legacy GUI 工具名，不能默认兼容上游 2.0.0 的新目录。
2. headless 要求 supervisor 真正提供 `idb_open`、`idb_list`、`idb_close`；仅看版本号不够。固定标签的适配源码还将 headless/native 的直接 callers 标为不可用，不能假设与 Ghidra 对等。
3. 可选 `ida-free-mcp` 是另一套 native attached 协议，不要求 IDAPython/idalib，但不能 headless，直接 callers 不可用；文档还记录旧插件的监听范围和切换伪代码窗口问题。

来源：[固定版本 IDA provider 文档](https://github.com/morluto/rea/blob/rea-agents-6.7.0/docs/ida-provider.md)、[IDA 能力源码](https://github.com/morluto/rea/blob/rea-agents-6.7.0/src/ida/IdaProviderCapabilities.ts)。[Hex-Rays 当前官方 IDA Free 页面](https://hex-rays.com/ida-free)列出 x86-32/x86-64 和云端反编译，但不提供 IDAPython API，且有单独使用许可。不能把 REA 的 MIT 许可证视为附带 IDA 许可。

## 对本工程的具体价值

当前源码和既有调查表明，我们需要的是从固定目标 DLL 建立可复核的函数/字段证据链。

| 现有需求 | REA 可以辅助的步骤 | 仍要另外证明 |
| --- | --- | --- |
| `Offsets.cpp` 的签名、函数定位 | 字节/字符串搜索，检查匹配点所属函数、指令和引用；辅助挑选候选签名 | 所有目标版本中的唯一性、重定位敏感字节和真实 ABI；没有证据证明它自动产出可靠 gamedata |
| `engine.dll` 的 BSP 对象与字段 | 从接口/虚表入口追踪函数、全局地址与字段访问 | 字段布局、多字段一致性、多地图运行数据；不能沿用 Linux 偏移 |
| C02 的碰撞查询 overload 与模型表示 | 对照 engine 的实际 call site、参数准备和 vphysics 实现 | 隐式 `this`、栈清理、结构布局、对象来源和调用实验；不能只相信反编译原型 |
| C04 的玩家物理代理缺失 | 从 `sv_turbophysics_shadow` 字符串及引用追初始化、创建、销毁和字段清零 | 开关运行值、实际生命周期与回调覆盖；静态路径存在不等于本次游戏执行 |
| 更新后的定位维护 | 对固定哈希版本重复查询、导出证据并比对候选函数 | 它不自动保证跨版本语义等价，也不消除人工核对 |

本地依据：

- [Offsets.cpp](../../src/Util/Offsets/Offsets.cpp)：大量运行时 pattern 查找，且部分服务端函数的签名仍有不正确的注释。
- [IDA BSP 分析方案](../../openspec/changes/add-bsp-portal-collision-carving/ida-engine-bsp-analysis-plan.zh-CN.md)：既定产出要求虚表 → RVA → 指令 → 字段 → 多字段/多地图验证。
- [C02 查询验证](portal-official-rebuild/c02-local-query-validation.zh-CN.md)：此前选错 overload/模型表示的教训，说明工具输出必须落实到 ABI 与模型契约。
- [C04 第一轮分析](portal-official-rebuild/c04-round1-analysis.zh-CN.md)：目前 controller 读值为零；静态开关/生命周期链已找到，但没有对应运行观测。
- [基线与资产](portal-official-rebuild/baseline-and-assets.zh-CN.md)：已有 PE32 读取脚本、objdump 和模块哈希；多个安装目录二进制不同，不能混用 RVA。

## 不能据此期待的能力

- 自动恢复全部原始源码、类名、虚表和参数类型。间接调用、别名与无符号结构可能仍为未知。
- 在 Windows Ghidra P0 中自动改名、注释或保存一份人工整理后的 GUI 工程。
- 直接用它确认 C04 回调实际发生，或者替代运行调试器和本工程探针。已核查的原生调用观测文档描述的是 Mach-O/LLDB 路线，不是 Windows L4D2 进程调试。
- 把 `open_binary` 成功、doctor 通过或一次夹具反编译，视为大型游戏模块端到端验收。

上述边界依据：[Ghidra 安装/生命周期](https://github.com/morluto/rea/blob/rea-agents-6.7.0/docs/installation.md#ghidra)、[原生调查](https://github.com/morluto/rea/blob/rea-agents-6.7.0/docs/native-investigation.md)。REA 在本地执行分析；结果交给哪种模型、是否联网，仍由使用的代理及后端决定。

## 本机准备情况与成本

本次只做有限的只读检查：

| 检查 | 结果 |
| --- | --- |
| 操作系统位数 | .NET 报告 64 位 |
| Node.js | `v24.14.0`，满足固定标签 `^24.11.0` 的要求 |
| `GHIDRA_INSTALL_DIR` / `JAVA_HOME` | 当前 shell 未设置 |
| PATH 中的 Ghidra/IDA 命令 | 未找到；这不证明机器其他目录没有安装 |
| Java | PATH 存在 Oracle `java.exe` shim，但 `java -version` 未返回有效结果，已中断该次查询；不能确认完整 JDK 可用 |
| 分析卷与临时目录 NTFS、native bundle、实际 MCP 工具连接 | 未验证 |
| npm 发布包 | 当前沙箱 DNS 无法解析 registry，未验收 |

建议匹配上游已验证组合 Ghidra 12.1.4 + 64 位完整 JDK 21，再检查选定 REA 发布包。Ghidra 是独立开源逆向框架，REA 使用 MIT 许可；IDA/Hopper 则单独准备许可。来源：[Ghidra 官方仓库](https://github.com/NationalSecurityAgency/ghidra)、[REA LICENSE](https://github.com/morluto/rea/blob/rea-agents-6.7.0/LICENSE)、[安装要求](https://github.com/morluto/rea/blob/rea-agents-6.7.0/docs/installation.md#ghidra)。

主要使用成本是初次导入/自动分析时间、JVM 内存和模型读取大结果的上下文成本。上游 Ghidra 默认启动预算为 330 秒，实际大型目标可能要提高；MCP 客户端超时还需独立设置。保持同一目标的分析会话，先做局部函数/指令查询，按需导出证据，避免每条 CLI 查询重新承担启动成本。一个会话只包含一个 Program；跨 client/server/engine/vphysics 的关系仍需要分别定位和拼接证据。[安装与超时说明](https://github.com/morluto/rea/blob/rea-agents-6.7.0/docs/installation.md#ghidra)。

## 推荐的最小试点与验收

不把 REA 链接进 DLL 或 Launcher；把它作为开发环境的独立分析服务。先验证一条已有可靠答案的链路，再用来调查未知问题。

1. 固定 REA 发布包版本和 Ghidra/JDK 版本，确认包中 Windows native artifact 就绪；对选定 provider 做 doctor，并检查客户端实际获得的工具目录。先验证命令行，再注册需要的客户端。
2. 从当前真实测试安装复制 `server.dll` 到稳定的本地 NTFS 分析目录，记录源与副本 SHA-256。不要混用另一 Steam 安装；旧文档哈希仅作历史对照。
3. 在同一会话搜索 `sv_turbophysics_shadow`，查 xrefs，并复核已有初始化候选（历史 RVA `0x2ffe50`）、创建链与清零 controller 的候选（历史 RVA `0x16aa60`）。地址只对相同模块哈希有效；调用工具前按其坐标要求转换，不能把 RVA 当 VA。
4. 对照已存指令，要求反编译、汇编和引用互相一致；明确标注自动推断名称、原型、未解析虚调用。至少查询两个不同函数，排除错误目标/重复内容。
5. 导出证据，关闭会话，确认输入哈希不变、正常清理；记录冷启动时间、重复查询时间和响应大小。到这一步才可称为“本机静态分析试点通过”。
6. 后续再研究哪些路径实际参与本地玩家运动；开关运行值、controller 生命周期和 solver 回调继续由只读探针提供。静态试点不以改变游戏开关或强制创建物理代理作为验收条件。

**采用建议：将 REA + Ghidra 列为优先试点工具，先验证 C04 的一条已知调用链。若本机能稳定返回准确证据，它对后续签名维护、接口 ABI 核查和原生机制调查都有实际价值。现阶段已确认源码/格式适配，尚未确认本机运行可用性。**
