# Task 4：brush 表面生产合同（2026-12-08）

承接[静态查询合同](task4-static-query-contract.zh-CN.md)。本轮补当前缺失的真实 brush 元数据及逐面归属，不恢复旧采集队列，不发布 movement 查询。

## 已核对的输入边界

新树仍为 `c6e36f88f0ce10ee115451060d56d3efe0b46c82`。`engine/engine_inc.vpc` 选择 `cmodel.cpp` / `cmodel_bsp.cpp`；`cmodel.cpp:45,919,1169,1280` 分别给出空表面、箱形面索引、point 忽略 bevel、普通 brush 命中面属性。冻结 engine SHA `677bbdc3430879a3c2bf25bd3a181791f2286e540260c946425746456cd3ce2f` 已由 REA 核对相应消费者与加载器，具体地址和证据 ID 将随实现记录保存。

- BSP 相对 `+23c` 是纹理数，`+240` 是名字存储，`+244/+248` 是 surface 指针/验证数量。加载器分配 `纹理数 + 1`，末项是 noclimb；不能将它判成越界。原生最大纹理数 2048。
- 每项 8 bytes：name 指针、signed short surfaceProps、ushort flags。`surfaceIndex=ffff` 是已知 `**empty**/0/0`，不能当成未读取。
- 普通 side 的 `+4/+6` 是 surfaceIndex / bevel；箱形面的索引从 `+20` 开始，顺序为 -X/-Y/-Z/+X/+Y/+Z。现有值几何顺序是 +X/-X/+Y/-Y/+Z/-Z，必须转换。
- 只消费有当前 map 检查的内存读取器，逐项对照已有几何快照并复读观察值，输出拥有字符串的值；拒绝陈旧快照、无界字符串、坏索引、读取变化及未知属性。

## 生产和查询边界

原始面按完整 source 标签及平面核对后绑定；切割生成面需要调用方显式提供已知属性，不自动继承某个原始面。绑定携带 map 身份，与 model pieces 一起深拷贝和持久化。原模型按来源分别保留，不能混合不同 contents。

命中归属沿用已有保守几何定位约束，增加完整模型变换、逐面映射及相同属性的候选合并。保持原始世界轴 hull；不把 trace 平面猜成任意源面。重叠、无匹配面、不同属性的歧义或 point 只能匹配 bevel 时均不可用。该归属是适配设计，不宣称与原游戏 trace oracle 相同。

冻结 VPhysics 组合回放发现一组旋转箱体中心贯穿输入的 ray/hull 各一次 miss 差异。新增源凸体中心线段相交下界检查：原生 miss 与该检查矛盾时返回 unavailable，不合成命中，不放行，也不宣称 native 问题已修复。它不代替完整 hull trace，不能检出所有中心线未穿过凸体的擦边差异。精确输入和收敛警告随进度报告保留。

## 验证

先以人工内存 fixture 使行为测试失败，再实现读取；覆盖全部箱形面、普通面/bevel、noclimb/ffff、名字和索引边界、变化和 map 失效、几何不一致、切割标签、旋转/不对称 hull、歧义及 owner 失效。再用冻结 VPhysics adapter 做合成几何回放；材质 fixture 与实际游戏采集严格分开。不得升级旧采集缺失的 brush 属性。

非空 displacement、实际 mounted 模型身份、共享 renderer/floor 发布及游戏消费者仍是后续依赖；Task 4、C04、历史准备故障保持未关闭。

## 2026-12-09：缺失表面类型的宿主值

`surfaceProps` 的 `0xffff`（signed -1）与面索引 `0xffff` 不是同一语义。前者由 GetSurfaceIndex 无匹配返回，engine 原样保存；reader/Bind/brush 与 generated guide query 必须保留该位值，不改成 0、不拒绝整个 brush。其他负位值仍未纳入支持，prop/displacement 合同不随之放宽。可选 ReadDiagnostics 仅描述最后尝试的面，失败仍无部分可发布结果；字段读取不等于通过复读/版本检查。详见[源码、REA、实采与回归](task4-production-surface-analysis.zh-CN.md)。

## 2026-12-09：占位与源面平面适配

此前“重叠一律不可用”是历史限制。新合同仅对静止、delta零、startsolid/allsolid/fraction0、全部属性已知的Brush采用宿主空plane/surface、left1；其他重叠仍按原门槛。ResolveTrace在唯一几何平面且已知面归属时发布变换后的源normal/distance/type/signbits，拒绝同材质不同平面，不修改fraction/endpoints。轴向字段与12占位由实采original trace支持，非轴向分类为源码支持的值合同。[详细来源、RED/GREEN和证据](task4-production-runtime-analysis.zh-CN.md)。

## 2026-12-09：修正后的运行时确认

pe-6B196CDC两轮各48/48基础查询，44可比trace一致与4门洞预期差异，证实前轮静止brush空表面/left1及唯一源平面适配在当前场景实际通过。保留EAB36/48与所有RED输入。地形静止hull另有left0合同，不能沿用brush值；见[地形/校准分析](task4-terrain-calibration-analysis.zh-CN.md)。本次仍不关闭历史准备故障、C04或推广到未观察场景。
