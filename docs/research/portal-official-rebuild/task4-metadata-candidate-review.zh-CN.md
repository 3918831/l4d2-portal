# 属性/骨骼矩阵候选的独立审查

通过 `superpowers:requesting-code-review` 调度独立上下文 reviewer，仅审查此轮元数据/模型姿态读取、凸体变换、采集集成、SDK setup 参数和分析器扩展，不重审全部历史分支。代码仍未提交，审查对象为当前工作树；HEAD `63656bb3e9be19cc22cc08823b9d6b639b15d18e`。

结论：当前默认渲染模式 1 的有界只读候选可供验证，范围内无 Critical/Important。reviewer 独立复跑分析器 14 项测试通过。

发现一项 Minor：模式 3 的 ObserveModel 调用仍为旧四参数，切换该模式会编译失败。已补齐 studio header、modelToWorld、boneToWorld 和主视图过滤；reviewer 复核三处调用均为七参数，问题已消除。默认 Debug x86 最终增量构建通过；未据此宣称模式 3 整体构建或运行验收。

本审查不关闭完整 Task 4、movement/query、实际孔径、C04 或历史准备失败，不覆盖未改动 extractor 的全面复审。观察到有效 metadata/matrix 仍需游戏实值，不能用离线测试代替。
