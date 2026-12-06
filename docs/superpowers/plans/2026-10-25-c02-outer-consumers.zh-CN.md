# C02 外层消费与阳性回归 Implementation Plan

> **For agentic workers:** Use superpowers:executing-plans task-by-task in the existing official checkout. Steps below are the execution record.

**Goal:** 解释真实分组输入在官方 BBox、ground、position 消费链中的结果，形成可复现的只读合同和下一次有目标的采集条件。

**Architecture:** 复用 `portal_trace_contract` 的内外层值选择与既有 native 阳性；新增消费者值模块、真实捕获的条件化回放和报告。不从距离猜测 portal ownership，不将采样缺口当作 force 的真实时序，不写游戏查询。

**Tech Stack:** Python 3.14/unittest、仓库内 Portal 源码、C03/C02 JSONL、已冻结的 L4D2 原生查询；新的二进制问题通过 REA。

**Spec:** `docs/research/portal-official-rebuild/c02-group-round1-analysis.zh-CN.md` 的下一步建议及用户本轮继续授权。

## Global Constraints

- 当前 `codex/portal-official-mechanism` checkout 继续；保留 BSP ref 和所有既有未提交资产，不混合提交。
- 原 BSP 不改、原 trace 不替换、C04 独立；本轮范围为离线研究和可执行消费合同。
- 无 ownership/force 运行证据时，输出条件化结果与未知项，不能声称玩家环境已接管。
- ground 不错误套用 BBox `_With`；保留 startsolid/allsolid、表面回填和完整原 trace。
- 实测只在候选与阳性预期具体后提出，控制台命令以 `;` 结尾。

## Task 1: 官方消费者值合同

**Files:** 新增 `tools/portal_movement_contract.py`、`tests/test_portal_movement_contract.py`；源码研究写入 `evidence/c02-outer-consumer-source.zh-CN.md`。

**Interfaces:** 复用 `portal_trace_contract.Trace/with_environment/ground`；新增 `MovementScope`（显式 owner、allow/force 和退出清理）、`bbox_followup(trace, followup, touched, enabled)`、`position(trace, mask, server, simulator_entity)`；所有输出为值，不执行游戏调用。未提供必须的后续查询时拒绝完整判定。

- [x] 写失败测试：无 owner 不假定门环境；scope 退出/异常后清理；force 写入范围按官方源码（未发现 CheckStuck 临时例外）；BBox followup 只接受严格更近的非重叠命中；position mask/entity/startsolid 和服务端 proxy 特殊分支。
- [x] 运行 `python -m unittest discover -s tests -p test_portal_movement_contract.py`，确认因未实现合同失败。
- [x] 实现值合同，核对每条源码规则；新增 ABI 事实使用 REA，保留导出。
- [x] 重跑上述测试通过，记录边界和未覆盖项。

## Task 2: 真实捕获条件化消费回放

**Files:** 新增 `tools/analyze_portal_group_consumers.py`、`tests/test_portal_group_consumers.py`。

**Interfaces:** `analyze(rows, movement)` 先调用严格分组分析器；按调用站点区分 BBox、ground、position、辅助未命名路径；输出无环境/有环境非 force/有环境 force 的值结果差异、位置判据和未知的跨门后续查询，不把场景假设当实采状态。

- [x] 写失败测试：损坏配套输入拒绝、合成/真实分开、ground 无外层表面覆盖、force 未被采样序列推断、BBox clear 的未采后续查询不能标完整、调用者不明保留 unknown。
- [x] RED→实现→GREEN；完整保存四包的回放结果与输入 SHA，原日志不改。

## Task 3: 阳性固定例、证据与下一阶段入口

**Files:** 新增 `docs/research/portal-official-rebuild/evidence/collect_c02_outer_consumers.py`、`c02-outer-consumers.zh-CN.md` 与对应 JSON；更新阶段结论/能力矩阵。

**Interfaces:** 消费已经通过的原生几何输出（出口非对称障碍、四朝向、支撑、占位/退回），复用 Task 1 的合同；明确固定原生输出回放与本轮新执行的区别。若需原生重跑，沿用经验证适配器，不新增逆向工具。

- [x] 固定 positive/negative/force/no-owner/回填/退回顺序断言，包含 remote 真正胜出、hole 外不引入、ground 正常支撑及 position 的真实原生重叠标志。
- [x] 执行全 Python 回归与证据 collector；校验模块、输入、产品源码和 BSP ref 未变。
- [x] 一次新上下文最终审查，重要问题先失败用例再修正，证据入账。
- [x] 写阶段结论和下一次可执行候选的具体接入点；未完成运行接入前不要求用户重复游戏测试。

## Review Focus

- 门位接近不能替代拥有环境；Task 1/2 显式状态与 unknown 用例。
- 四象限可能没有外层选择且会恢复 full hull 的 fraction/end；Task 2/3 对照用例。
- BBox clear 仍可能有跨门实体检查；Task 1/2 缺 followup 必须不完整。
- 原生 overlap 标志不得为获得“可穿越”而清零；Task 1/3 保留并检查。
- 只读采样并不包含所有调用或真实 force 顺序；Task 2 不推演实际全命令状态，Task 3 报告限制。

用户已同意上述阶段方向并授权继续；执行采用本会话直接实现、源码研究与最终审查各一次独立上下文。当前混合工作区保留快照/ledger，不提交或删除其他阶段资产。
