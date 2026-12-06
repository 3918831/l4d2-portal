# REA 上游研究附录

研究日期：2026-10-19。结论：**适合做 L4D2 二进制静态分析的候选工具，优先试验 REA + Ghidra；尚未证明在本机或 L4D2 实际 DLL 上可用。** 本次只读文档、配置和源码，没有安装 REA、启动逆向引擎或执行外部代码。

## 核查基线

GitHub 最新 release 为 `rea-agents-6.7.0`，发布于 2026-10-18；tag 实际指向 `27dc42d10249f0410904a75c0997842eb03b931c`。下列关键源码均通过 GitHub connector 以该 tag 读取，而非只依据持续变化的 main。npm registry 请求失败，**没有核验当前 npm latest、发布 tarball 内容或安装包内的 Windows addon**。[发布记录](https://github.com/morluto/rea/releases/tag/rea-agents-6.7.0)、[tag 对象](https://api.github.com/repos/morluto/rea/git/ref/tags/rea-agents-6.7.0)。

## 它是什么

REA 是 Node/TypeScript 的 CLI 与本地 MCP 服务，把外部分析引擎的结果组织成可供 agent 查询的 Evidence。Ghidra 路径使用打包的 Java HeadlessScript；IDA 路径适配外部 IDA MCP；Hopper 路径使用 Python bridge。CLI/MCP 共享应用工作流。它使现有 agent 能调用逆向工具，并不自行提供一个替代 IDA/Ghidra 的反编译器。[架构图](https://github.com/morluto/rea/blob/27dc42d10249f0410904a75c0997842eb03b931c/docs/architecture.mermaid)、[入口与依赖](https://github.com/morluto/rea/blob/27dc42d10249f0410904a75c0997842eb03b931c/package.json)。

模型由连接它的 Codex、Claude 等 agent 提供；REA 的 Node 依赖清单没有要求另行部署专用 LLM。上游说明目标在本地分析，但工具结果会交给 agent，进而受该 agent 模型服务的数据政策影响；“本地分析”不能等同于所有结果始终离线。[README](https://github.com/morluto/rea/blob/27dc42d10249f0410904a75c0997842eb03b931c/README.md)、[package.json](https://github.com/morluto/rea/blob/27dc42d10249f0410904a75c0997842eb03b931c/package.json)。

## 对当前 Windows / x86 工程最重要的事实

| 路线 | 已核实的实现与限制 | 判断 |
| --- | --- | --- |
| Ghidra | 6.7.0 的 `WINDOWS_P0_NATIVE_PE_ARCHITECTURES` 包含 `x86`，并被 admission 检查实际使用。支持 native PE EXE/DLL。Windows 主机仍标为 experimental P0。 | 32 位目标与 64 位分析主机可组合，适合先做只读 POC。 |
| IDA legacy attached | 外部 `ida-pro-mcp` 1.4.0 GUI 契约；2.0.0 改名后的 attached 工具集不被直接兼容。 | 有既有稳定 IDA 环境时可用，须固定上游版本。 |
| IDA headless | 需要真实提供 `idb_open` / `idb_list` / `idb_close` 的 supervisor；版本字符串本身不足以保证兼容。 | 安装与生命周期依赖更多。 |
| IDA native bridge | 可选外部 `ida-free-mcp`，attached only；GUI 反编译可能改变焦点，IDA Free 云反编译另有联网行为。 | 不能推断 Windows IDA Free 已验证。 |
| GDB / Rizin debugger | REA 的持久调试会话限定 Linux；不能据此代替 Windows 游戏运行时调试。 | 本工程动态验证需保留原有 Windows 工具。 |

证据：[Windows 架构常量](https://github.com/morluto/rea/blob/27dc42d10249f0410904a75c0997842eb03b931c/src/ghidra/GhidraProviderCapabilities.ts#L13)、[实际 admission](https://github.com/morluto/rea/blob/27dc42d10249f0410904a75c0997842eb03b931c/src/ghidra/GhidraProvider.ts#L647)、[IDA 契约](https://github.com/morluto/rea/blob/27dc42d10249f0410904a75c0997842eb03b931c/docs/ida-provider.md)、[其他工具与主机限制](https://github.com/morluto/rea/blob/27dc42d10249f0410904a75c0997842eb03b931c/docs/reverse-engineering-tools.md)。

Windows Ghidra 前提为 Windows 10+ x64、本地固定 NTFS 目标和临时卷、受支持的 Node、Ghidra 12.1.x、完整的 64 位 JDK（当前 Ghidra 12.1 要求 21+，上游验证基线为 12.1.4 / JDK 21），以及匹配的 Windows x64 native addon。Node 要求 `^22.19.0 || ^24.11.0 || >=26.0.0`。这里的 **x64 是分析主机要求，不是目标 DLL 必须 64 位**。上游旧版本提示“npm <=5.0.0 只支持 Windows x64 PE”不应套到 6.7.0 源码。[固定版本 Windows 指南](https://github.com/morluto/rea/blob/27dc42d10249f0410904a75c0997842eb03b931c/docs/windows-ghidra-p0.md)、[Node 与打包文件](https://github.com/morluto/rea/blob/27dc42d10249f0410904a75c0997842eb03b931c/package.json)。

## 功能证据与本工程价值

固定版本 Java bridge 的请求分派实际包含字符串/函数搜索、函数伪代码、汇编、callers/callees、xref、字节读取/搜索、地址到文件偏移、类型/指令检查、间接调用目标解析与函数分析。反编译最终调用 Ghidra 的 `decompiler.decompileFunction`。Windows 分支明确拒绝重命名和函数注解等数据库修改。[bridge 分派](https://github.com/morluto/rea/blob/27dc42d10249f0410904a75c0997842eb03b931c/bridge/ghidra/ReaGhidraBridge.java#L430)、[Ghidra 反编译调用](https://github.com/morluto/rea/blob/27dc42d10249f0410904a75c0997842eb03b931c/bridge/ghidra/ReaGhidraBridge.java#L3327)。

因此，REA 可辅助“字符串定位 → 交叉引用 → 函数汇编/伪代码 → 调用关系 → 返回字节证据”的调查流程。对本工程的函数候选、调用链、字段访问偏移、vtable 槽候选和签名字节研究有实际匹配度。这是基于可调用接口的适配判断，**没有证据表明 REA 会自动正确生成 L4D2 gamedata，或能保证还原 Source SDK 类型、重载、调用约定和完整对象生命周期**。签名唯一性、重定位字节处理、ABI 和运行时对象语义仍需独立验证。

IDA 适配的能力更窄：`IdaProviderCapabilities.ts` 明确将 headless/native 的 `procedure_callers` 标为不可用，因为 code xref 不足以证明直接调用边；还声明完整函数 body ranges、typed references、未解析间接调用、referenced data、basic blocks 不可用。空结果必须解释为未知。故不能把“支持 IDA”推断成与 Ghidra 全功能对等。[IDA 能力与限制源码](https://github.com/morluto/rea/blob/27dc42d10249f0410904a75c0997842eb03b931c/src/ida/IdaProviderCapabilities.ts)。

## 成熟度、成本与未验证项

- 上游有 Windows x86 / DLL 专用 verifier 和独立 package lane；这些源文件证明验收入口存在，不等于我们已经执行或游戏级目标已通过。上游测试文档也明确区分 mock/integration 与真实引擎验证。[Windows verifier](https://github.com/morluto/rea/blob/27dc42d10249f0410904a75c0997842eb03b931c/scripts/verify-real-ghidra-windows.mjs)、[测试范围](https://github.com/morluto/rea/blob/27dc42d10249f0410904a75c0997842eb03b931c/docs/testing.md)。
- 近期 release 仍在修复配置、取消、清理、启动诊断等问题；Windows Ghidra 的正式状态是 experimental。首次导入可能较慢，不能将小 fixture 的成功外推到大型 L4D2 DLL。[6.7.0 release](https://github.com/morluto/rea/releases/tag/rea-agents-6.7.0)。
- REA 自有代码 MIT；第三方内容保留原许可证。IDA/Hex-Rays/Hopper 等商业工具授权须另备，REA 不提供授权。Ghidra 路线避免商业分析引擎费用，但仍有 agent 使用量与本地资源成本。[许可证](https://github.com/morluto/rea/blob/27dc42d10249f0410904a75c0997842eb03b931c/LICENSE)、[第三方说明](https://github.com/morluto/rea/blob/27dc42d10249f0410904a75c0997842eb03b931c/THIRD_PARTY_NOTICES.md)。
- 本机 Ghidra/JDK/native addon readiness、实际 npm 包、Codex 活跃 MCP 连接、L4D2 DLL cold import 时间、真实函数识别质量、调用边覆盖率均未由本研究验收。后续应先固定安装版本，在已知的 32 位 DLL 导出/函数上核对两次独立查询和原始字节，再转向一条真实游戏调用链。

建议验收标准：同时记录目标 SHA-256、引擎/REA 版本、image base/RVA/文件偏移；字符串/xref/字节/伪代码互相对应；已知 caller→callee 得到独立印证；关闭后分析进程/临时文件正常清理。`doctor` 或注册成功只是前置健康检查，不能代替这些内容验收。[MCP discovery 与 capability 契约](https://github.com/morluto/rea/blob/27dc42d10249f0410904a75c0997842eb03b931c/docs/mcp-contracts.md)。
