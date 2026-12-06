# REA：当前聊天接入验证

2026-10-21，Asia/Hong_Kong。承接 [10 月 19 日部署验收](2026-10-19-rea-c04-validation.zh-CN.md)。

**当前聊天已经实际获得 REA 工具，并通过 Ghidra 对本项目使用的 x86 server.dll 完成只读查询。** 此结论补上了此前“独立 MCP 客户端已通过，但原聊天需要重连”的缺口。本轮没有安装、升级或修改 REA 配置，也没有修改产品源码、部署 DLL、启动游戏或附加游戏进程。

## 部署和实际调用

| 项目 | 当前结果 |
| --- | --- |
| REA MCP | `rea-agents 6.7.0`，207 个工具入口已向当前聊天暴露；不代表全部工具已逐项验收 |
| 技能 | `reverse-engineer-anything` version 42，与服务报告一致 |
| Ghidra | `12.1.4`，headless、Windows x64 native decompiler 和完整 JDK 检查通过 |
| Java | `C:\Program Files\Java\jdk-21.0.12.1`，实际服务诊断版本 `21.0.12.1` |
| 注册 | 用户级 `[mcp_servers.rea]` 使用绝对 Node/REA 路径；工具超时 1,020 秒，Ghidra 启动预算 900 秒；无 C04 专用 seed |
| 身份对齐 | 包版本、服务入口路径与工具目录 digest 的当前 `binary_session` 校验为 `aligned` |
| IDA | REA adapter 为 `not_configured`；这不是整机未安装 IDA 的结论 |

目标：`J:\Games\Left 4 Dead 2 v2.2.4.3\left4dead2\bin\server.dll`，PE x86；打开时身份与关闭后文件哈希均为 `278a48dbc2668d6a9e826b3ba47ce798e343b46d4f8b26eda30e8ccc72f1d3dd`。

| 已实际完成的查询 | 观测结果 | Evidence ID 前缀 |
| --- | --- | --- |
| `analyze_function(0x102ffe50)` | 返回完整 34 字节函数体、汇编、伪代码、CFG 和已解析的 `0x10241180` 关系；条件读取 `DAT_1084de6c + 0x30` | `ev_2d7a2506…` |
| `read_bytes(0x10697af4, 4)` | 完整返回 `50 fe 2f 10`，对应既有 CTerrorPlayer slot464 目标 `0x102ffe50` | `ev_2ffc364a…` |
| `xrefs(0x1084de6c)` | 返回 `0x102dd667`、`0x102ffe53` | `ev_fd628eaa…` |
| `procedure_pseudo_code(0x10241180)` | 返回向 `0x10170fb0` 的调用和随后 `this+0x1dd8` 的非空检查 | `ev_d9580178…` |

完整身份、Evidence ID 和操作索引见[验证清单](rea-c04-2026-10-21/verification.json)，实际返回内容见[四条 Evidence](rea-c04-2026-10-21/current-session-evidence.json)。本次使用无 seed 的默认配置，成功检查上述两个函数；没有重复验收全部六个 C04 入口，旧报告中注册函数需要 seed 的覆盖限制仍保留。

## 能力边界与使用方式

- 当前可用静态能力包括函数反编译、指令、交叉引用、调用关系、数据库字节及结构化证据导出；已实测范围以上表为准。
- Windows Ghidra P0 不支持本次会话中的命名、注释等数据库修改。临时项目在关闭后清理，依靠导出的 Evidence/分析快照保留成果。
- `0x102ffe6c` 的虚调用仍未自动解析，关系覆盖明确为 partial；不要把 `callers=[]` 当成不存在虚调用者。恢复原型也不完整，不能直接作为 hook ABI。
- PDB 引用存在，但工具报告 load state unknown；不能据此声称原始类型/符号已经加载。
- 数据库字节与静态分支均不证明游戏运行时开关值或 controller 生命周期。Windows 动态调试、Frida 等入口本轮没有验收。
- 首次原生查询需要导入和全模块自动分析。连续问题应在一个会话中处理，完成后统一导出、关闭；既有部署验收曾实测约 6 分钟的首次查询，不应对每个问题重复启动 CLI。

关闭成功并保存分析快照，最终 `open=false`、`cleanup_pending=false`。第一次导出因目标目录尚未创建而失败；已从成功保存的快照提取原始 evidence_bundle，经 REA 导入验证 4 条记录，再规范导出为上述 65,892 字节文件。没有重新运行目标分析或补造证据。

后续 C04 可直接采用当前 REA/Ghidra 环境；先完成已确定的探针反馈、空 controller 可观测性及运行开关值记录，再按具体缺口使用静态查询。无需为了继续这条主线另外配置 IDA。
