# C03 第二轮：列表查询覆盖与跳跃历史观察

依据：用户已批准继续补齐；规格为 `c03-round1-analysis.zh-CN.md` 第 5 节和 `evidence/c03-round1-query-path-research.zh-CN.md` 第 4 节。

目标：让下一轮实测可以判断每次本地玩家 BBox 查询实际走向，区分 slot8 列表查询、slot5 普通查询及嵌套 fallback，定位未经过 BBox 的辅助查询。保留 L4D2 原运动和候选缓存行为。

约束：仅在 `codex/portal-official-mechanism` 当前工作区增量修改；保全既有未提交资产及 BSP 分支。只读记录，原函数原参数调用一次；不改变 BSP、碰撞结果、候选列表、玩家或代理状态。C02 组合查询、C04 生命周期独立验收。游戏测试由用户执行。

## Task 1：协议与解析器（RED → GREEN）

- 先添加合成协议测试：列表路径、列表到普通查询的 fallback 去重、部分 BBox 缺失、辅助查询、缺失读取、旧协议兼容、跳跃历史前后状态。
- 新事件 `list-ray=13`；新协议 `c03-movement-2`，保留旧协议读取。列表地址存 d[22]，只记录不解引用。
- 移动快照 d[9]/d[25] 为 CMoveData old-buttons，valid bit8/9；d[10]/d[26] 为 ground handle，valid bit10/11。ground 在 start 时复用服务端 native datamap 资产和客户端现有 RecvTable 查找绑定，零偏移表示未知；duck 未采集。
- 新协议必须逐条覆盖 BBox；输出 BBox 明细及按 domain/caller 的辅助查询分类，嵌套 fallback 不算第二次 BBox。
- 验证：Python 全套；旧实测日志仍可解析且保持原有基础门槛，另输出完整覆盖缺口。

## Task 2：只读运行时接入（RED → GREEN）

- 扩展 recorder 的列表事件嵌套测试，先确认新增种类未接入时失败。
- 复核冻结三模块 SHA、两个 EngineTrace 表的 slot8、入口 16 字节及 ABI；保存新增静态证据，保留第一轮证据。
- 安装 slot8 独立 detour；与 slot5/服务端 ProcessMovement 共用验证、失败禁用及重启策略。
- 从实际 CMoveData 读取 old-buttons；编译期偏移断言，语义证据写入文档。不添加未验证的客户端移动阶段 hook。
- start/status 明示 schema2 和列表入口能力。无采集时不改变原游戏行为。
- 验证：C03/C04/文件日志 policy/runtime 四组 C++ runner、Python 全套、Debug x86 DLL/launcher 构建。

## Task 3：交付

- 一次独立最终审查，重要问题用回归测试修复。
- 打包当前源码快照、三份二进制、hash、构建和测试结果。沿用已授权的无备份部署；部署前确认游戏未运行，部署后核验 hash，不启动游戏。
- 提供第二轮短时走跳／蹲伏贴墙采集步骤，收集到 `TestLog/官方原理复刻测试/C03/2/`。

Review Focus：slot8 thiscall 五参顺序与栈清理；模块/表项/入口验证；活动/失效上下文隔离；嵌套 fallback 计数；任意一条 BBox 漏采不能通过新协议覆盖门槛；缺失 old-buttons 不当零；旧日志兼容；没有引入任何碰撞或 BSP 写入。

实施记录与修改前快照位于 `.superpowers/sdd/2026-10-23-c03-list-query-coverage/`。当前工作树包含前序未提交资产，本轮不自动提交或清理，使用增量快照供审查。
