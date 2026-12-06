# C02 离线原生重放与官方结果契约

执行依据：[第二轮分析 §6](../../research/portal-official-rebuild/c02-round2-analysis.zh-CN.md#6-下一步建议与停止点)，用户已明确要求按该顺序继续。采用当前会话直接执行，最终一次独立审查；无需再次目标确认。

## 约束与交付边界

- 继续 `codex/portal-official-mechanism` 当前工作区，保全既有未提交成果和 BSP ref `f32267b7a16ce56b4505305fb97f44d4b25584e9`；不提交混合改动、不清理历史证据。
- 本轮交付离线原生重放器、冻结 L4D2 REA 证据、可执行的官方结果选择/字段契约及阳性固定用例。产品 DLL 仍保持只读探针行为，不回写查询、改 BSP、开代理、启动/注入游戏或重新部署。
- 原生重放进程只加载已哈希的 vphysics 及其依赖，沿已验证 slot2/14/16/36 构模/查询/释放；不加载 engine/client/server 执行代码。REA 对 engine.dll 只做静态分析。
- 完整记录原生 flags 和位级差异；既有报告容差不扩大，不自动修饰 allsolid，不以 raw native 与原 BSP 全字段相等为验收目标。
- schema2 日志、paired C03、几何/mask/创建次序必须先验证。记录版本、生成输入、工具、源码、输出 SHA；不要把进程独立的指针当成身份。

## Task 1：冻结快照并重放原生查询

**Files / interfaces:** `tools/portal_c02_replay.py` 提供 `prepare(captures) -> dict`、`emit_header(bundle) -> str`、`compare(bundle, rows) -> dict`；`tests/test_portal_c02_replay.py` 验证；研究目录新增 `collision_capture_replay.cpp` 和构建/执行脚本。header 只生成经过验证的数值数组，查询使用原始 Ray80、mask、nativePlanes、中心、模型次序。

- [x] RED→GREEN：两段共701个查询/19个模型/6546个逐模型调用；坏配对/坏几何拒绝；生成输入稳定，缺行/重复/错误模型/保护失败不可报告成功，实际原生差异保留而非吞掉。
- [x] 复用已验证的模型包装/ABI，在独立 x86 进程完成两段所有样本重放，保存逐模型 raw trace84；创建/销毁平衡，输入/输出护栏通过。若不逐位一致，明确差异与浮点环境边界，不自行降级验收。
- [x] 固定墙地近零、临界终点、brush118 顶边三类反例；保留客户端不同 delta 的阳性对照。与参考公式并列，而非替代实际 native 输出。

## Task 2：REA 冻结二进制核对

**Artifacts:** `docs/research/portal-official-rebuild/evidence/c02-offline-2026-10-24/` 内 REA Evidence、必要汇编/伪代码及身份清单。

- [x] 从已知 engine slot8/slot5 入口沿直接调用定位 brush clip 与列表/完整查询的选择路径；核对0.03125、进入/离开比较、同分更新及 world-only 早退。
- [x] 区分明确汇编事实、反编译推断和未解析间接调用；未知入口不猜 ABI、不调用执行。必要时使用证据绑定的已知地址，不自动升级/重装 REA。
- [x] 导出 Evidence 并 close_binary，记录覆盖与剩余未知。

## Task 3：官方最终结果契约与固定阳性用例

**Files / interfaces:** 研究用纯值模型 `tools/portal_trace_contract.py` 及 `tests/test_portal_trace_contract.py`；`c02-offline-replay-and-contract.zh-CN.md` 说明证据与后续接入界面。不是产品组合器，不含借用游戏指针。

- [x] 逐层核对官方 local world / tube / local wall / remote / props 与外层 RealTrace；明确每个字段的来源和例外，未建模的分支列出而不是默认为支持。
- [x] RED→GREEN固定例：严格同分选择、tube startsolid排除、surface/contents/entity回填、主hull落点保留的ground象限成功/陡面/全miss；原生重叠反例仍可见，不能凭回填变成通过。
- [x] 核对输入历史现有证据并规定下一步最小观测；本轮不猜测修复按钮链。
- [x] 运行相关原生重放和完整 Python suite，一次独立最终审查；固化结果、更新阶段/能力表，明确是否需要玩家实测。若需要，指令全部以分号结尾。

## Review Focus

1. 实测原生回放、参考数学计算、官方契约模拟不得混称为真实游戏验证。
2. 缺失逐模型行、重复seq、坏mask/几何/配对、护栏失败必须拒绝。
3. 序号、模型次序和原始float words不可在导出/重放中重排或舍入。
4. 源码官方顺序/例外不能被“地面优先”“固定plane偏移”取代，allsolid保持原始。
5. 原生载入身份/ABI和进程边界明确，局部调用平衡不代表玩家代理寿命已验证。
