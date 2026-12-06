# C02 消费者候选：最终审查与修正

2026-10-25，独立只读审查 `/root/c02_consumer_final_review`，范围为本轮消费者包装、记录器集成、分析器、测试及已保存 REA 证据。未审查整个既有脏分支。

## Important：已修正

配套分组校验返回 partial 时，原分析器仍可能输出 conditional ground 候选、顶层 complete 和 CLI exit 0。审查用四象限合成配套捕获复现：只将 footer.errors 从 0 改为 1 即触发。

增加端到端用例，分别覆盖 errors、restartRequired、wrongThread、contention，另覆盖 CLI 状态；首先观察到五个预期断言失败（`review-fix-red.log`）。修正后配套问题进入顶层 issues 和每个候选的 gaps，不计算故障配套的 position scenarios 或 ground trace；顶层 partial，CLI exit 3。`originalQuality` 单独保留原函数观测质量。130 项 Python 全套通过；两个 x86 recorder/ABI 套件通过。修正只涉及 Python，不改变已构建 DLL。

## Minor：保留

Ground restore 原生判据为低 byte 非零，而当前分析器只接受 0/1。若实际出现 2–255，透传保持正确，但分析结果会保守降为 partial。后续可允许完整 byte 范围并校验 `d[16] == (d[64] & 255)`。本轮不据此丢弃原日志或归一化输入；先记录真实覆盖情况。

前阶段已记录的符号 entity=0 truthiness 边界也未在本轮扩改；当前真实解码使用非零地址，不据此批准完整实体适配。

## 仍需游戏证明

- x86 harness 验证的是转发包装，无法证明实际 MinHook 安装、游戏稳定性与性能。
- Ground 计数器身份门控需首轮实采确认双域覆盖；不能用静态入口替代运行证据。
- C04、ownership/readiness、BBox 后置 TraceEntity、实体过滤和完整几何仍保留，不宣称接管完成。

最终只进行一次独立审查与一次 RED→GREEN 修正回合，没有派发重复审查。
