# 源码指导重构：工作基线与任务 0 完成记录

日期：2026-12-06（Asia/Hong_Kong）。依据：用户要求先提交/推送官方机制分支，说明分支状态，再创建新分支准备按新计划实施。

**当前分支为 `codex/portal-source-guided-rebuild`，从已推送的检查点 `c10f9a0d06b708b3bedb359b0253d3dc01774b4a` 建立。任务 0 保全已完成；后续执行已完成[新计划](../../superpowers/plans/2026-12-06-portal-source-guided-rebuild.zh-CN.md)任务 1—3 与 4a 离线几何；2026-12-07 增加[4b 资源核心、定向采集分析和实采重放](source-guided-preparation-analysis.zh-CN.md)。当前进度见[实现合同](source-guided-contracts.zh-CN.md)，SDK 修正见[审计](sdk-audit.zh-CN.md)；完整局部环境和实际产品接入尚未完成。下文保留建分支时的基线。**

## 分支与工作区身份

| 项目 | 核对结果 |
| --- | --- |
| 旧官方机制分支 | 本地与 `origin/codex/portal-official-mechanism` 均为 `c10f9a0d06b708b3bedb359b0253d3dc01774b4a`，已用 `git ls-remote` 核对 |
| 旧 BSP 分支 | `f32267b7a16ce56b4505305fb97f44d4b25584e9`，未改变 |
| 新分支 | `codex/portal-source-guided-rebuild`，在当前 checkout 创建并切换，起点与旧官方检查点相同；目前为本地工作分支 |
| 工作区 | `G:/Code_Project/Visual Studio 2022 Project/3918831/Github/l4d2-internal-base`；保留原工作区和引用路径，没有额外 worktree |
| 分支建立时状态 | 暂存区、已跟踪差异及非忽略未跟踪列表均为空；没有 stash/reset/clean |
| 本分支准备增量 | 仅本记录、README、AGENTS 与新计划的状态/任务 0 更新，单独提交；产品源码与检查点一致 |

检查点内容及尚未闭合能力见[分支状态说明](2026-12-06-branch-checkpoint.zh-CN.md)。该提交包含 321 个文件，保存累计源码、测试/工具、计划、报告与证据；不是宣称旧实现已完成官方机制。

## 资产保全与可恢复性

- 362 个提交前修改/未跟踪文件已归档到 `.superpowers/backups/portal-official-checkpoint-2026-12-06/worktree-before-checkpoint.zip`；逐文件核对哈希，内含原始 Git 状态、tracked diff 与清单。
- 734 个原始日志/既有候选归档文件另备份到同目录 `retained-local-assets.zip`，逐文件验证解包字节。恢复包 SHA-256 为 `e331fa7dc9559126f37db17c2bb0ba9f915d4bd6ec50e5cdcd3b6ca2f10b4b1d`。
- 原始 `TestLog/`、`.superpowers/artifacts/`、参考目录和生成产物均留在原地；恢复包及这些忽略资产不随 Git 推送。完整相对路径/哈希见[本地资产清单](evidence/checkpoint-2026-12-06/retained-local-assets.json)。
- 149 份本次暂存的 JSON/JSONL/TSV/disasm 证据已核对 Git blob 与工作区字节相同；不重排或规范化原始捕获。仅清理两份历史计划文末的多余空行，原始文件仍可从恢复包恢复。
- 本轮没有修改产品源码、测试源码或工具源码。测试生成的临时 receipt 在忽略目录中更新，原文件已归档。

## 参考和目标身份

新参考树 `Reference Code/left4dead2_src` 为干净的独立 checkout，提交 `c6e36f88f0ce10ee115451060d56d3efe0b46c82`；`src/lib` 子模块 `3bd99127aac44bdfc7ad235840b7a8f47c285880` 未初始化。旧 `portal-sdk-2013` 的 9 个相关实现文件已记录当前字节哈希；此清单不等同于旧参考树原版认证，后续读取其他文件时继续补映射。

| 当前本地目标模块 | SHA-256 |
| --- | --- |
| engine.dll | `677bbdc3430879a3c2bf25bd3a181791f2286e540260c946425746456cd3ce2f` |
| vphysics.dll | `fb67731de574e015cfcbd5c2544098f4a2305695bbcd3c529356bc22890323bf` |
| client.dll | `d2553cca3a63bdd844864f5fee2c20a233ab19dee816463a90857b95309982a2` |
| server.dll | `278a48dbc2668d6a9e826b3ba47ce798e343b46d4f8b26eda30e8ccc72f1d3dd` |

文件位置、大小、参考文件清单和检查命令见[验证摘要](evidence/checkpoint-2026-12-06/verification.json)。这些身份用于匹配旧 REA/运行证据，不能据此推定整份新源码 ABI 与零售版本一致。

## 提交前验证与下一行动

已运行并通过 140 项 Python 测试、15 组 C++ runner，以及 Debug x86 solution 完整重建。构建保留 5 条现有 C4355 警告，输出在独立目录；旧候选 DLL/PDB/launcher 归档哈希仍与历史回执一致。暂存空白检查通过，机器证据按原始字节而非代码格式要求验证。

没有部署、启动游戏或重新运行加载游戏模块的 native harness。C02 准备失败、C04 代理/过滤/生命周期及其他运行门槛保持原状态，旧采集队列继续暂停。

后续先建立 `source-guided-contracts.zh-CN.md` 和 `sdk-audit.zh-CN.md` 的源码/现有实现/证据映射，再按已确认接口修正 SDK。任务 0 不需要从头重做；开始新的源码任务前只核对分支、工作区差异及相关模块/参考身份是否变化。
