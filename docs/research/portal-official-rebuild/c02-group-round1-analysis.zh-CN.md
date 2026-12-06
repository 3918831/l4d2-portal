# C02 官方分组第一轮实测分析

2026-10-25；分支 `codex/portal-official-mechanism`。输入为 `TestLog/官方原理复刻测试/C02/官方分组/1/` 的主日志和四组配套文件。

**本轮符合“真实地图、brush-only、只读分组观察”的预期，可以收口该场景下的分组接线、入口表面回填以及手动停止/门位失效释放子项。没有发现内层组选择错误；仍不足以批准实际玩家碰撞替换。** 下一步应集中在出口障碍胜出的阳性、官方外层结果消费和地面/占位语义，不再重复普通走动基线。C04 独立保留。

## 数据与身份

全部捕获为 `pe-6ADCDD46`、`maps/ssv1.bsp`、generation 5、线程 14392。四个模块 SHA 与封存构建一致；文件名使用 UTC，采集发生于本地 2026-10-25 00:50–00:52。

| epoch / 文件时间 | 门位与停止方式 | C03 完整事件 | 真实分组样本（服务端/客户端） | 构造诊断 | 自有模型创建/释放 |
| --- | --- | ---: | ---: | ---: | ---: |
| 1 / 165005 | 蓝墙→橙墙；手动 | 24,881 | 391（225/166） | 22 | 5/5 |
| 2 / 165129 | 蓝地→橙墙；手动 | 15,028 | 330（186/144） | 22 | 4/4 |
| 3 / 165207 | 蓝地→橙墙；重放蓝门自动结束 | 2,229 | 41（23/18） | 22 | 4/4 |
| 4 / 165222 | 橙墙→重放后的蓝墙；手动 | 12,316 | 298（159/139） | 22 | 5/5 |
| 合计 | 四组配套捕获 | **54,454** | **1,060（593/467）** | **88** | **18/18** |

五组中存在 native 模型的调用共 **5,325 次**。地面门两包的 `world` 为空：门前局部半空间没有留下 brush，所以创建 4 个模型是正常情况。

- C03 的 dropped/contention/incomplete 均为 0。1,060 条真实样本的 seq、cmd/tick、域、调用点、Ray、mask、原 trace 全部与配套 C03 事件对应。
- 1,060 条 `originalUnchanged=true`，原查询返回与额外的 world-only 查询逐字节相同。该结果仅覆盖所采样调用，不能外推全部实体或所有查询。
- 467 个双域共同 cmd/tick/site/mask/有效 Ray 键的分组输出一致；按集合保留重复预测，不任意配对或去掉回放。candidate 对比只排除客户端/服务端必然不同的 world entity 指针。44 对双域构造诊断也一致。
- 1,148 条真实/构造记录的空间覆盖标记均为 `bounded`，独立重算一致；这证明限定范围内 brush 模型的空间覆盖，不补齐 displacement/static prop/活动实体类型覆盖。
- 主日志第 288–294 行确认 BSP `enabled=false carvingActive=false modified=0`，旧碰撞绕过/运动修改/受控 noclip 为 false。分组文件始终为 `readonly=true replacementApproved=false`。

完整 SHA、逐段统计和例子见 [机器可读证据](evidence/c02-group-round1-analysis.json)，复算入口见 [collector](evidence/collect_c02_group_round1_analysis.py)。官方源码逐点核对见 [独立语义说明](evidence/c02-group-round1-semantics.zh-CN.md)。

## 分组查询

选择遵循已核对的官方 brush 内层规则：先 world，再非 startsolid 且更近的 tube，再更近的 wall，最后是 hole 命中资格下更近的 remote；相等保留前者。hole 是资格检测体，不作为阻挡结果。全部记录通过逐条选择和元数据回填校验。

真实样本的最终 trace 分布：

| 获选组 | 命中 | clear | 解释 |
| --- | ---: | ---: | --- |
| world | 239 | 394 | 保留门前几何或其空结果 |
| wall | 12 | 0 | 剩余墙体参与约束 |
| tube | 125 | 290 | 地面包 world 为空时，tube 的 clear 也可从初值 fraction=2 获选 |
| remote | 0 | 0 | 本轮没有出口障碍最终胜出的阳性 |

因此不能把 `selected=2` 的 415 条都称作 tube 阻挡。真实输入中原世界 hit→候选 clear 共 **118 条**，原世界 clear→候选 hit 共 **33 条**；按现有容差统计的几何主字段差异共 192 条。它们是门洞与边框模型改变查询语义的观察，不能用“与原墙越相同越好”判断。

每包双域中线穿门、门中零长度占位、退出三种构造诊断，均得到候选 clear；原世界分别是墙/地命中或起始重叠。墙门的下边缘诊断仍与真实地面重叠，由 world 阻挡；其余边缘和薄 tube 命中存在。这符合测试门位附近仍须保留地面的预期，不能把下边缘强制清空。**这些诊断证明该 Ray 在候选环境中的结果，不证明玩家已经能停在洞里或完成退回。**

remote 有 **89 条真实命中**，其中 79 条晚于本地获选结果、8 条 hole 未命中、2 条与本地结果同分；严格 `<` 下没有一次获选。构造诊断的 remote 命中也没有获选。当前只能确认远端模型被构建、变换并参与查询，不能验收“出口障碍决定最终阻挡”。

## 碰撞来源

对记录的几何候选规则做了独立值重算：包括 remote 的入口坐标变换，以及 0.125 支撑距离/同向法线判断，共 **5,756 项**（每条的五组加 16 条背墙探针），均与日志一致。这里重算的是候选定位规则，不是重新执行引擎或证明 native 实际选中了某个 brush ID。

只统计真实输入的五组结果：

| 状态 | 条数 | 来源解释 |
| --- | ---: | --- |
| 非重叠命中、单候选 | 897 | 有兼容几何面 |
| 非重叠命中、多候选 | 118 | 共面、边角及生成面可能同时兼容；保留歧义 |
| 起始重叠 | 31 | 全为 tube；依策略不伪造接触面 |
| clear | 3,883 | 无命中，无来源正常 |
| 空模型 | 371 | 地面包 world 为空，不调用 native |

共 **1,015/1,015 条非重叠命中**有来源候选，没有候选溢出。原 brush 面、world-front/wall-back、lower、tube、hole 等生成面标记均保留，生成面没有冒充 BSP 原面。

例如 epoch 2 的 seq 4528：tube 返回 startsolid/allsolid，但按官方规则排除，最终选 wall；epoch 4 的 seq 3869：tube 和 wall 各有多个兼容面。两者均有源码与日志解释，不是日志损坏或应当强制唯一化的错误。尚未覆盖 bevel 命中且无法匹配原面等边界。

## 表面信息

入口/出口 × 双域 × 四包共 **16 份背墙记录**全部有效，名称已复制，brush/face 引用可核对。两域命中位置与法线一致，实体地址分别属于各自域。

| 表面 | brush | surfaceProps | flags | contents |
| --- | --- | ---: | --- | --- |
| 蓝/橙墙 `BRICK/BRICKWALL053E` | 6 / 4 | 41 | 0x0000 | 1 |
| 蓝地 `maps/ssv1/concrete/urban_concretefloor_03b_ssbump_45_-322_42` | 0 | 35 | 0x0800 | 1 |

全部 **1,148 条 candidate**按入口、对应域回填 contents、surface 指针/属性/flags、entity。clear 结果保留入口材质及 contents=1 是官方内层合同的一部分，不能据 contents 非零把 clear 当成命中。

视觉 frame 与碰撞 frame 相差法线方向 0.5 单位，原视觉偏移与采集模型分开保存。碰撞 frame 取引擎背墙 trace 的命中点，仍有该 trace 的边界容差，不能称为精确 BSP plane 坐标。

本子项收口的是**当前平面 BSP 的入口表面来源和回填合同**。仍不等于每个 native 面材质已恢复；官方 server simulator 可能覆盖 `pCollisionEntity`，当前只有原 world entity。正式实体身份、非 BSP 表面和背墙探针范围与官方不同的边界仍需后续处理。

## 生命周期、辅助查询和开销

主日志第 1152、2278、2672、3041 行分别确认四包保存；created/destroyed 为 5/5、4/4、4/4、5/5，errors/wrongThread/contention 均为 0，restartRequired=false。第 2672–2673 行证明门位改变同时结束 group/C03；第 2801–2805 行显示其后无 active/pending，能够重新从橙门建模。18 次自有模型创建/销毁调用平衡。

本轮通过手动停止、门位改变失效和后续新 start。主日志末尾虽有 LevelShutdown，但在第四段手动停止之后；**没有观察到持有这些模型时换图/关闭门的释放路径**。计数平衡也不证明 allocator 无泄漏、运行中卸载或 C04 玩家代理生命周期。

真实辅助采样覆盖如下：

| 查询站点 | 服务端 | 客户端 | 当前结论 |
| --- | ---: | ---: | --- |
| BBox list | 192 | 192 | 双域已关联 |
| 独立 hull list | 210 | 210 | 绕过 BBox 的辅助入口已关联 |
| ground 四象限合计 | 46 | 46 | 92 条原/候选均 clear；无支撑面阳性 |
| 零长度 position | 61 | 6 | 67 条原/候选均 clear；无真实起始重叠阳性 |
| utility hull | 13 | 13 | 已采样 |
| server loop | 71 | — | 已采样 |
| BBox/hull direct | 0 | 0 | 本轮未触发；此前 C02 的证据保留，但不冒充本轮分组覆盖 |

采样受区域、stride 和每站点配额限制；计数守恒，无 invalid/unsupported 输入，不代表所有玩家查询均执行了对照。构造 hold 和 tube 起始重叠不能代替真实 position 消费者阳性。

单条真实采样中的 world-only 查询、分组查询、来源计算和结果选择合计中位数约 **0.033–0.043 ms**，各段 P95 约 **0.060–0.064 ms**，最大 **0.222 ms**。计时不包含启动建模、全部 Hook 成本或帧耗时；本轮用户未提供启动卡顿的主观反馈，不能据此声称完整性能验收。

## 分析器修正

第三包最初被分析器报 `ValueError: stop reason`：C03 白名单未包含新的 `portal-pair-changed`，不是游戏采集失败。本轮先用失败测试复现，再补该原因及同一分组路径的 `map-generation-changed` / `group-query-fault`。未知原因仍拒绝；异常/提前结束仍保留 partial 标记，没有修改原始日志或淡化 fault。

修正后 epoch 1/2/4 为 complete；epoch 3 为 partial，唯一原因是配套 C03 的 `capture-stopped:portal-pair-changed`。所有已保存事件和真实分组样本仍通过完整性/身份校验。它符合本次失效实验的预期，不需要重测这一段。原始失败结果保留在 `.superpowers/analysis/c02-group-round1-2026-10-25/`。

Python 回归 **93 项通过**，包含新增的停止原因与配套分组用例。本轮只修改分析工具、测试与研究文档，没有构建/部署 DLL，没有修改游戏 C++。产品源码与封存包 SHA 核对一致；BSP 分支仍为 `f32267b7a16ce56b4505305fb97f44d4b25584e9`。

## 下一步建议

1. **优先推进官方外层结果消费的只读合同。** 把本轮真实 Ray 和分组结果冻结为回归输入，逐项明确玩家何时拥有 portal environment、force 何时设置/清除、何时采用原查询或环境结果；同时串起 ground 四象限 fraction/end 保留和 position 的 startsolid/entity/contents 消费。目标是能解释门中停住、退回与出口受阻时应该返回什么，仍不写回实际运动。
2. **补有区分力的阳性，先离线，再短轮实测。** 出口非对称 BSP 障碍要在 hole 命中时让 remote 真正胜出；hole 外不应引入远端阻挡，并有双域、代表性倾斜门对照。补地面支撑和真实 position 重叠消费者阳性；未来采集须明确阳性判据，不能继续只收集 clear。把带模型换图/关门清理合并进该短轮，不单独重复普通走动。
3. **C04 与实体阻挡继续作为独立接入门槛。** 本轮五组只包含 brush。玩家代理/过滤/反馈生命周期、静态模型和 Tank 等实体的阻挡需要分别验证；即使实体本身暂不穿门，阻挡也不能遗漏。涉及新的 L4D2 ABI/布局/调用链时按全局策略使用 REA。满足有关门槛后再决定有界的最小查询替换实验，不开启原 BSP 修改，也不直接进入大规模运动重构。

**当前不需要玩家再次进入游戏。** 先完成第 1 项和第 2 项的离线准备，再给出候选版本、分号结尾指令及明确阳性预期。C02 整体、M2 与 C04 均不在本轮宣布通过。

复算命令（在工程根目录）：

```powershell
C:\Python314\python.exe docs/research/portal-official-rebuild/evidence/collect_c02_group_round1_analysis.py
C:\Python314\python.exe -m unittest discover -s tests -p 'test_*.py'
```
