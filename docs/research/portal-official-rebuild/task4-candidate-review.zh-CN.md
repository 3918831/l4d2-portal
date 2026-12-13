# Task 4 采集候选审查（2026-12-07）

独立 reviewer 对未提交工作区进行只读审查，随后针对修正复审。结论：**可以进入这次限定的游戏提取观察**；不是 Task 4 完成、完整 movement 查询或合并验收。最终身份见[候选说明](task4-static-calibration-capture.zh-CN.md)，部署字节由主 agent 核对。

## 发现与修正

| 级别 | 可复现问题 | 修正与证据 |
| --- | --- | --- |
| Important | 采集器只在 `Extractor::Copy` 成功时扣预算；前几个凸体已转换、后一个失败时，累计创建数可能超过 2,048。 | 预算下沉到 extractor，以真实 `created` 限制剩余容量，失败也消耗预算。独立 x86 原生测试在自有模型的第二个 convex 注入已核实 count 字段错误，先复制/释放一个后失败；恢复字段，再证明剩余预算不足的两凸体模型拒绝分配、最后一个额度可用、耗尽后拒绝。RED `native-budget-red.log` → GREEN `native-budget-green.log`，2/2；原有 6/6、189 hull 对比仍通过。 |
| Important | 分析器只比较 prop inventory 与 prop-begin 数量；只有 begin、缺失实际形状仍可返回 usable。 | schema 2 记录 solid 声明数量及 side/index/solidIndex；验证唯一的 begin/shape、完整 box/convex payload、累计 piece 与 created 对应。缺失、重复、空形状、错 solidIndex、错 side 均拒绝。RED `analyzer-payload-red.log` → GREEN `analyzer-payload-green.log`，9 项通过。 |

复审确认两项 Important 均关闭，未发现新增 Critical/Important。reviewer 重跑孔径 9、校准 10、提取 13、SAT 7、owner 11 组既有可执行文件，及修正后的分析器 9 项；主 agent 完成原生故障注入、149 项 Python 测试与最终 Debug x86 构建。日志在 `.superpowers/verification/task4-static-calibration-2026-12-07/`。原生故障注入只修改隔离测试进程创建的模型，恢复字段后才断言/销毁；没有启动游戏或修改游戏模型。

## 明确保留的范围

主 agent 接受以下审查排除范围，并保留在实施计划中，不能从验收中删掉：

- 完整移动/静态查询、Ground/Position/remote 阳性、C04 与旧准备故障：当前候选只采集数据，相关验收仍开放。
- 运行时孔径认证及 renderer/floor 接线：离线 24 点夹具和 bounds 观察尚不能完成生产接入。
- 完整 DLL 卸载/重复注入：已有进程寿命 Hook 限制仍待后续生命周期任务处理；本轮审查覆盖采集 stop/换图失效。
- 最终部署身份：reviewer 不与主 agent 并行修改或部署，改由[部署回执](evidence/task4-static-calibration-2026-12-07/deployment.json)和[交付校验](evidence/task4-static-calibration-2026-12-07/verification.json)明确证明。
