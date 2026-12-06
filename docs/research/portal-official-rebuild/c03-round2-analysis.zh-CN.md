# C03 第二轮日志分析

日期：2026-10-23。分支 `codex/portal-official-mechanism`；测试候选 `pe-6ADB5763`。原始文件在 `TestLog/官方原理复刻测试/C03/2/`。用户确认：两次均手动保存，没有明显卡顿、抖动或其他异常。

**本轮“本地玩家命令→服务端移动／客户端预测→实际碰撞查询”的基线关联目标达成。4,364 次 BBox 全部关联到 slot8 列表查询，没有上一轮的 BBox 引擎子事件缺口；1,019 组两端移动命令的位置／速度前后完全一致。** 可以结束同类普通走跳的重复采集，推进 C02 的真实查询只读对照。C03 的完整替代接入面仍须包含绕过 BBox 的辅助查询，C02/C04 及官方门洞机制本身尚未验收。

## 1. 文件身份与完整性

| 项目 | 第一份（132829，epoch1） | 第二份（132931，epoch2） |
| --- | ---: | ---: |
| schema / build | c03-movement-2 / pe-6ADB5763 | 同左 |
| 记录覆盖时长 | 19.250 秒 | 14.571 秒 |
| 保存原因 | console | console |
| 事件数 | 16,432 | 13,550 |
| 共同 cmd/tick | 581 | 438 |
| dropped / contention / incomplete | 0 / 0 / 0 | 0 / 0 / 0 |
| 解析器质量 / 退出码 | complete / 0 | complete / 0 |
| BBox 查询覆盖缺口 / 状态读取缺口 | 无 / 无 | 无 / 无 |

两份的三个游戏模块 SHA、玩家／movement 身份一致，事件线程均为 30004；日志 build 与已部署候选相符。第一份 SHA-256 为 `769fd4d21ca7b144885621a320b185e7e00796e6e5bfaf2292e339941bb9a2b9`，第二份为 `122e7b1c5a06ee0792ebe0f3d01f93eb433d037129d5c0896bb4d6f15afdb8b4`。

主日志第 959/1512 行确认 schema2、listQuery=installed、oldButtons=enabled；第 1155/1645 行保存成功，后续状态为 active=0/pending=0。两次确实都是手动停止，本轮不把 timeout 自动保存列为已测项目。根外查询 43,568/38,212 是有意不归属本地命令的查询计数，不是丢样。

主日志第 771—772 行的 BSP 状态为 enabled=false、carvingActive=false、modified=0，门对未解析，movementMutation=false。启动时保留的 `active=BspTraversal` 是现有模式标识；本轮探针的查询关联结果不能据此解释成进行了 BSP 挖空或官方碰撞替换。

可复现统计：[脚本](evidence/collect_c03_round2_analysis.py)、[完整结果与输入 hash](evidence/c03-round2-analysis.json)。两份分别直接运行 `tools/analyze_portal_movement_probe.py` 均退出 0；原始日志保持不变。

## 2. BBox 覆盖与实际查询结果

| 每个 domain 的统计 | 第一份 | 第二份 | 合计 |
| --- | ---: | ---: | ---: |
| BBox | 1,175 | 1,007 | 2,182 |
| BBox→ListRay | 1,175 | 1,007 | 2,182 |
| 缺失／多重外层查询 | 0 / 0 | 0 / 0 | 0 / 0 |
| 全部 ListRay（含辅助） | 2,879 | 2,546 | 5,425 |
| BBox 命中 fraction<1 | 644 | 549 | 1,193 |

上述数量在 server/client 各自完全相同。双域合计 4,364 个 BBox，每个都恰有一个实际 ListRay，外层 BBox 的 trace84 与内层最终 trace 逐字节相同。直接 caller 全部匹配预先由二进制确认的位置：server+0xf56c4、client+0xff454。实际 engine actor 分别是 0x59dffa40、0x59dffa5c，与启动时验证的两端接口对应。

例如第二份 cmd4596/tick4626：server seq629→630→631→633→634，client seq648→650→651→652→653，均为 Command→ProcessMovement→PlayerMove→BBox→ListRay。最终 trace fraction=0、normal=(0,1,0)、contents=1、startsolid/allsolid=0，显示贴墙阻挡的真实查询结果。事件对应原文件行号为 seq+1。

本轮 BBox 全走 slot8，普通 slot5 在第一轮已有 29 条直接 BBox 样本。**slot8 内部回退 slot5 本轮没有发生**；它目前有静态证据及合成协议测试，不能写成实测通过。两个 domain 的 list 地址各自固定且跨两段保持，证明观察期间复用了同一地址；不证明候选内容不变，也不证明它能适用于出口空间。

实际 BBox 的 hull 半尺寸观察到 (16,16,35.5) 与 (16,16,27.5)：第一份每域 1008/167 次，第二份 206/801 次。后续 C02 应采用这些实际 ray 参数和 start offset，不把早期合成夹具的 72 高 hull 当成本次玩家尺寸。

本轮 BBox 还观察到两种 mask：0x0200420b（每域两段 398/320 次）和 0x02014a0b（777/687 次）；通用辅助 hull、地面分区与位置测试使用后者。后续不能只复制一个固定 mask 或一个站立 hull 代表所有移动查询。

## 3. 两端状态与预测一致性

- 两份分别 581/438 个共同 cmd/tick，每个 domain、每个命令只有一次根和一次 ProcessMovement；没有实际预测重放样本，hasbeenpredicted 低字节均为 0。
- 全部 1,019 对 ProcessMovement 的入口位置／速度、出口位置／速度完全一致，最大三维距离差为 0。
- 按同 cmd/tick、等数量、进入顺序配对，2,182 对 BBox 的输入与几何输出全部一致；5,425 对 ListRay 的 ray 几何、mask 和几何输出也全部一致。比较不包含 filter、实体／字符串指针及 padding，也不把调用顺序相同推广为所有未来查询角色都等价。
- ground 偏移 server=0x244、client=0x13c，均绑定且所有所需读取成功；有效／无效时序完全一致。两段分别各有 3/4 次由有效变无效，以及 3/4 次反向转换，两端相同。

ground 原始 handle 在落地时分别为 server=0x04a3c000、client=0x0023c000，不能直接按整个 word 判断两端状态不同。按当前 SDK 的 [entry/serial 分离](../../../src/SDK/L4D2/Includes/basehandle.h:77) 与 [12 位 entry 定义](../../../src/SDK/L4D2/Includes/const.h:707)，两者 entry 都为 0，高位序列部分不同。这里确认的是有效／无效状态和运动结果一致；没有依靠数值相等来证明跨域实体身份。

仍有 10/15 个根命令的 buttons 不同，25 个差异全部 xor=0x2（跳跃位）。**这些命令两端都在空中，按实际 current/old-buttons 计算均无新的跳跃按下边沿，最终运动结果全部相同。** 这批差异有上下文解释，不应仅为让原始按钮一致而改写 movement。

第一轮 cmd1886 的单命令起跳分歧本轮没有复现。新增状态可以支持以后归因，但不能回填第一轮未记录的 old-buttons/ground，也不能据本轮正常就宣告该历史现象根因已修复。

## 4. 辅助路径与接入范围

双域共 10,850 个 ListRay，其中 **6,486 个没有 BBox 祖先**：

- 通用自定义 hull helper：server+0xf5777、client+0xff507；每域两段 1536/1299 次，合计双域 5,670 次。
- 四组地面分区查询：server+0xf5191/+0xf5268/+0xf533a/+0xf540f，与 client+0x101011/+0x1010e8/+0x1011ba/+0x10128f 对应；每组每域两段 42/60 次，合计双域 816 次。
- 另有绕过 BBox 的零长度普通 TraceRay：server+0xf5835 为 20/17 次，client+0xff655 为 0/2 次；其路径与位置有效性检查对应。两端次数不同，不能简单以所有引擎调用数量相等作为预测正确条件。

辅助入口的实际路由及命名证据详见 [独立查询研究](evidence/c03-round2-auxiliary-query-research.zh-CN.md)。通用 helper 有多个上游，不能把同一个 caller 的所有样本都标成 Categorize/ground。**只替换 TracePlayerBBox 会漏掉实际参与移动的查询；正式门环境必须覆盖 BBox、辅助 hull、地面分区和位置检查，并保持局部参与者归属。** 这正是本轮调查对重构接入面提供的新约束。

## 5. 当前验收边界与下一步

本轮可以收口的是：只读探针可用；双域命令／移动／实际查询有稳定关联；已观察的每次 BBox 都完整归属；本次普通走跳、蹲伏和贴墙样本的移动结果一致。用户没有感觉卡顿／抖动是本次主观性能反馈，尚无开关探针对照或性能预算测量。

仍未覆盖：真实预测重放、StepMove、startsolid/allsolid 为 1 的初始重叠样本、列表内部 fallback、所有辅助 caller 的精确角色、出口空间／实体过滤以及 C04 代理生命周期。本轮命令作用域内 NativeRay 仍为 0，不能据此否定 C02 模型查询能力，也不能把 C04 记为通过。

建议下一阶段：

1. **将 C03 基线关联子项标为通过，推进 C02 的真实查询只读对照。** 先复用本轮记录的 hull、mask、位置检查和地面查询类型，定义原生输出与局部／组合查询的比较项；暂不替换实际返回值。
2. **在同一次有效调用内保留 filter/list/model 的生命周期边界。** 日志中的地址只能用于追踪，不能在下一帧或离线拿这些原指针回放。入口候选集合不能直接用于出口空间；需要独立查询空间与候选重建契约。
3. **补齐碰撞语义反例，再决定修改接入。** 使用真实 brush/静态模型、门边缘、零长度与内部起点样本对照 fraction、法线、contents、startsolid/allsolid、ground 选择；保留 C02 已知 allsolid 差异，不改 flags 掩盖它。C04 的启用、生命周期、过滤与 shadow 回写继续独立验证。

现在不需要再重复一轮同样的 C03 走跳测试。下一次需要进游戏时，应测试能回答新问题的 C02 对照候选，再给出具体步骤。本次只新增分析证据和状态文档，没有修改产品代码、重新构建或部署；包内 260 个代码／测试／工具文件 hash 复核一致，BSP ref 仍为 f32267b7a16ce56b4505305fb97f44d4b25584e9。
