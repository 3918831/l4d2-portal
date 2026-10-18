# M2-A：连续性资产承接记录

日期：2026-10-18。目标分支 `codex/portal-official-mechanism`，本轮起点 `cd636baeb5baf2568b2ed1d29827ac38a8439d1e`；来源 `codex/bsp-portal-traversal@f32267b7a16ce56b4505305fb97f44d4b25584e9`，累计实现与证据提交 `eec85ad`。

**已完成按职责承接、依赖注册、确定性回归和 Debug x86 构建；未部署或进行官方分支的游戏回归。** BSP 分支引用保持不变。这份交付是新机制的资产基础，不是对 BSP 候选 `pe-6AD2590C` 全部运行行为的复制证明。

## 恢复点

本机 `.superpowers/backups/portal-official-mechanism-2026-10-18/` 独立于 10 月 11 日备份：

| 文件 | 保存内容 | SHA-256 |
| --- | --- | --- |
| `history.bundle` | 两个分支的历史；bundle verify 通过 | `f0c3ffd9e4a2e1d0a2564203a2b8e209c1d517a37074706675ba7be90e5b7dd4` |
| `bsp-source.zip` | f32267b 跟踪源码；ZIP 完整性验证通过 | `0d9848b4f2caa90dddac6a17acf61e368cf10581100e0ae817e5a9ad2c2c0739` |
| `workspace-assets.zip` | 33 项未跟踪文档、原 Debug DLL/Launcher、第 27—29 轮日志；每项读回校验 | `97ba38dcc2426beae89e8dd5b75462948f01c2e5ef7ae9212fbdaadc00fec7e3` |

`manifest.json` 记录实际路径、长度、哈希和模块身份，`status-before.bin` 保留切换前状态。旧的大型参考源码/游戏模块备份继续位于 10 月 11 日目录。恢复应在新的空目录先验证；不得覆盖当前改动或自动覆盖游戏目录。备份仅在本机，未上传。无关 demo/TAS 文档只做备份，未纳入此变更。

## 逐职责迁移

[逐文件清单](evidence/continuity-adoption-2026-10-18.json) 记录 83 项来自 f32267b 的原始字节 SHA-256。Git 的换行规范化可能改变 checkout 字节，不能据此误判来源代码不同。

| 类别 | 已承接内容 | 当前接入边界 |
| --- | --- | --- |
| 功能适配 | `PortalFallWrite.*`、Policy/Fingerprint、`PortalNativeFallProbe.*`/Policy，共 7 文件 | 保留精确 caller、PlayerMove scope、身份/字段/指纹校验、通知→存储→读回；不是只迁移一个写字段函数 |
| 可复用机制与证据契约 | `PortalEyeContinuity.*`、`PortalViewReorientation.*`、native cadence/interpolation/origin/reset/prediction-error/field/logging policies 与 fingerprints，共 14 文件 | Eye 接口保持旧调用兼容；回正模块纳入编译。新 eye seed/回正/输入实验的全部运行接线没有同时启用 |
| 记录基础设施 | `PortalFileLog.h` | 保留可选记录与功能开关隔离 |
| 测试与分析 | 14 项测试、runner、字节 fixture、fall 证据分析器 | 定义语义、拒绝边界、原生解码和回归依据；不是新的游戏捕获 |
| 文档资产 | 47 项技术资产、跨方案索引、历史实验与分析 | 保留已证伪尝试和最终候选身份，避免重走定位过程 |

本轮手工接线只有以下职责：

1. `CCSGameMovement.cpp` 在 server PlayerMove 建立命令 scope，并从原生 PlayerMove 入口初始化 fall 能力。
2. `PortalPlayerTeleport.cpp` 在现有 Teleport 调用返回后 Arm，携带本地玩家、提交命令和 traversal epoch。
3. `PortalTransitionSimulator.cpp::Reset` 停止 fall 作用域并清理功能字段发现缓存；未迁移重型 `PortalNativeDiagnostics`，因此显式保留这个清理依赖。
4. `PortalBspCommands.cpp` 注册 `portal_server_fallfix` 查询/开关；project/filter 注册新编译单元及头文件。

这些入口仍属于现有过渡运行路径，**新的官方局部碰撞链尚未实现**。新路径若已原生维护 signed fall 和通知，M3/M6 必须只保留一个写入者，不能默认叠加适配。

## 刻意保留在 BSP 基线的内容

- 未整体合并 129 文件累计提交；未迁移新增 BSP carve 行为和与旧方案绑定的 Transition/Simulator 实验主循环。
- 输入角度 Hook、view reorientation 的完整运行接线、eye shadow/release tail 等实验保存在 BSP 源码及归档。新机制接入应按官方命令/空间责任重建，不能把模块已编译写成体验已恢复。
- 重型 native 诊断 Hook 未整体承接；已迁移取证方法、策略、fixture 和证据索引。`PortalNativeFallProbe` 是功能依赖，已承接。
- 现有 BSP 产品代码仍留作对照，未在本轮删除；C02 独立探针不链接或调用它，新产品路径继续要求原 BSP 不变。

## 验证结果

11 个适用 runner 全部 exit 0：fall write、native cadence、native interpolation、eye continuity、view reorientation、file log policy/runtime、transition decision、transform、physics mode、visual continuity tracker。逐项记录及日志见 [阶段验证记录](evidence/validation-2026-10-18.json)。

Debug x86 全解决方案构建通过，v142/C++17/SDK 配置不变。默认目录的两次链接遇到 `LNK1101: MSPDB140.DLL`；随后使用新的 `DebugC02Fresh` 中间/输出目录及 x64 host 工具完成全量 DLL 构建（5 条既有 convar C4355 警告），再完成 solution/Launcher 构建。没有通过关闭调试信息或改工具集规避；尚未区分旧 PDB 缓存和 host 工具的独立影响，不声称默认构建环境已修复。

从仓库根复现本轮成功配置：

```powershell
& 'D:\Program Files\Microsoft Visual Studio\2022\Community\MSBuild\Current\Bin\MSBuild.exe' 'src/l4d2_base.sln' /p:Configuration=Debug /p:Platform=x86 /p:PreferredToolArchitecture=x64 '/p:IntDir=DebugC02Fresh\' '/p:OutDir=DebugC02Fresh\' /m:1 /nologo
```

本轮没有启动游戏、注入或替换部署 DLL。当前 process-lifetime MinHook 限制仍在：不支持运行中 FreeLibrary/重复注入；统一 Hook 生命周期仍归 M3/M8。新物理链形成后，再做同门位对照、普通下落/立即落地、墙门双向、3500 循环及失配拒绝；不能拿旧 BSP 日志作为新链已通过的证据。
