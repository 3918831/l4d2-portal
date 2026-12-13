# Task 4：brush 表面生产与原生命中差异（2026-12-08）

本轮承接[静态查询进度](task4-static-query-progress.zh-CN.md)和[逐面生产合同](task4-brush-surface-contract.zh-CN.md)。当前无需用户进游戏；**Task 4 仍在进行**。完成的是有界读取、面绑定和 owner 查询接线，不是实际地图库存/运行时孔径发布。

## 源码与目标版本证据

继续使用固定新树 `c6e36f88f0ce10ee115451060d56d3efe0b46c82`、既有 Portal 两树查询合同和冻结 engine SHA `677bbdc3430879a3c2bf25bd3a181791f2286e540260c946425746456cd3ce2f`。本轮没有重新逆向已证提取器、模型 pose 或 Ground/Position ABI。

| 事实 | 活跃源路径 | 冻结 engine RVA / REA 证据 |
|---|---|---|
| BSP surface count/names/pointer/validated 位于 `+23c/+240/+244/+248`；每项 8 bytes；纹理数上限 2048，额外末项 noclimb | `engine/cmodel_bsp.cpp` 的 `CMod_LoadTextures` | `150ea0`；`ev_1b8888277dc9138b4fc7c2d4aae094de4b5d369ba8063e4538d41eb2b1a8dc19` |
| side surfaceIndex/bevel 在 `+4/+6`；point 跳过 bevel；hull 使用它；命中取 leadside 属性 | `engine/cmodel.cpp:1169,1280` | `14d5f0/14d8e0`；`ev_c66c98eb88fee83f9cbbaaad2ea100aa3316471c403e633cace7449c5a3dc949`、`ev_b0e29704304189b51c9ec6f791ac26f3264d3f2eb20cc22fbb651824c8782f55` |
| box surface 数组在 `+20`，顺序 -X/-Y/-Z/+X/+Y/+Z；本项目 geometry 顺序 +X/-X/+Y/-Y/+Z/-Z | `engine/cmodel.cpp:919`、`cmodel_bsp.cpp:851`；本地 `PortalQueryComparisonPolicy::Planes` | `14c680`；`ev_2ae6dfbe55b6c56f0d93846b68deef378e803028f8efa380f676753a3ad9e370` |
| surfaceIndex=ffff 对应已知空表面；surfaceProps 是 signed short，负值不作为已知属性 | `engine/cmodel.cpp:45`、`public/trace.h` | `14c010` 与 `42ab5c` 数据；`ev_e85b818ff6fab909bffdeda90e1d10574271c50c2a9f9364f2983bb47a295933`、`ev_b79d811966c1a96e19fb80ec12f30d87c50881c1cd539c36702ed0eb29fdaeaf` |
| displacement 的 `+6e` 是 blend surface property 1，由 triangle flag 0x10 选择，不是背面材质 | `engine/cmodel_disp.cpp:36`；活跃 `public/dispcoll_common.cpp` | `154580/154670`；`ev_e062325f412e524999efc183910e082828872c64234b7453cf7a6d233a9621ce`、`ev_b349379239ae4ea0da278f19eb33068e3eed18e3a62605ff9b4057559f247795` |

`engine/engine_inc.vpc` 编入 `cmodel*.cpp` 和 `public/dispcoll_common.cpp`；旧 `public/dispcoll.h` 的同名树不是此活跃后端。原 schema-2 字段 `surfaceBack` 保留兼容，代码注释澄清其意义，未改写原始记录。

[REA 导出](evidence/task4-static-production-2026-12-08/engine-boundaries.json)含 22 条证据；完整 session snapshot 在 `.superpowers/verification/task4-static-production-2026-12-08/`，会话已关闭。以上为只读 shipped-artifact 证据，未连接游戏进程。

## 已实现

`PortalBrushMetadata` 读取当前 BSP anchor 和已采集几何对应的 brush/side/box/plane/surface。它检查 PE32 地址范围、数量、noclimb 额外项、平面和来源身份，复制有界名字，并复读全部使用过的字节；当前 map 回调在读取前后检查，异常/变化/坏属性不产生部分成功。这个回调不能替代 owner 线程及地图生命周期锁定。

`Bind` 将原始面按完整 source 标签和平面绑定到裁切后的 pieces；生成面需要显式的已知属性。contents、map、面池、bevel 和每个 piece 的索引映射进入 scene，并和模型一起深拷贝、持久化。没有向旧 BSP 写入路径增加依赖，也没有将未读取的属性默认成 solid。

owner 使用同一份封存模型定位获选面，完整原始 hull 不变，远端变换作用于模型和平面。相同属性的几何候选可以合并；不同属性的歧义、重叠、未知 bevel 或无来源面返回 unavailable。绑定后的 brush 即使只剩一种材质也必须取得归属，外部 resolver 回调不能绕过此检查。旧统一属性 fixtures/prop 路径继续保留。

**尚无游戏侧调用这个新 reader/Bind 来组装完整生产 scene**；游戏目录中已安装 DLL 保持原候选。当前绑定测试中的 brush 表面数据是人工 fixture，不是已完成采集中的真实地图材质。

## 新发现的原生差异与限制

在 synthetic brush `[-10,10]^3`、出口 frame center `(23,31,17)` / angles `(37,63,51)`、`Link({},exit)` 变换中，沿原始 +Z 面中心贯穿的两条输入分别使用 point 和世界轴 extents `(1,2,3)` 的 hull。它们的中心线都贯穿实体，冻结 VPhysics 却返回 miss。逐条 ray words、模型输入、输出和早期失败日志均保留。

最初两个进程在 point 断言处终止；加入 point 一致性检查后，第三个进程在同位置 hull 断言处终止。它们不是 native Build/Query exception；**中止的进程未观察到最后两个模型正常退役，不能算作平衡释放证据**。没有在已 poisoned owner 内重试。后续完整进程使用同一 owner 顺序准备/退役四代，最终模型共 10/10 释放。

最终批次日志同时出现 `CTraceSolver::SweepSingleConvex()` 的未收敛提示。日志缓冲没有将提示精确关联到某条查询；不能断言它是两条 miss 的已证根因，也不能称原生算法已修复。

新增一致性检查以源凸体中心线段相交作为**确定需要碰撞的下界**。它与 native miss 矛盾时返回 unavailable；不会合成 native fraction/normal，也不会缩小 hull 来代替实际查询。它不能检出所有中心线不穿实体的擦边差异，也没有覆盖未绑定 prop/guide 的同类问题。该原生结果对应缺口需要继续离线调查，不以降格测试或重复进游戏消除。

## 验证结果

| 验证 | 结果与边界 |
|---|---|
| 有界读取、来源绑定、变换归属与一致性检查 | 16 组通过；有观察到的 RED→GREEN |
| owner 深拷贝/持久化、map/形状一致性、回调不可绕过、uniform overlap/miss 拒绝 | 16 组通过；新检查各有 RED→GREEN |
| 静态协调层回归 | 17 组通过 |
| 既有组合回放 | 577 次协调查询 / 1,961 原生模型查询；Ground 值 18 阳性、Position 值 12 重叠、remote prop 9 命中；6/6 释放，与之前汇总完全一致 |
| 新增表面回放 | 216 用例 / 432 原生查询：**214 正确归属**（107 hull、107 point），**2 unavailable**（各一种上述差异）；4/4 释放。不是 216 次命中通过 |
| 最终回放复核 | 收紧为精确面/姿态/计数断言后，完整输入及 JSONL 输出与前一次完整批次字节一致 |
| Debug x86 | 隔离 Rebuild 成功，5 个既有 convar C4355；最终变更增量 Build 成功，0 警告/0 错误 |

上述 native 部分仅加载冻结 VPhysics 及依赖，没有加载 engine/client/server，没有执行游戏原始 Ground/Position，也没有原游戏 trace oracle。材质、brush、world token 和门户覆盖是显式合成值。旧 prop 的 12 个凸体及属性仍严格来自已保全实采。

[小结果与差异输入](evidence/task4-static-production-2026-12-08/results.json)、[核验清单](evidence/task4-static-production-2026-12-08/verification.json)记录证据身份。所有早期失败输入、REA、完整 JSONL、构建和测试日志位于 `.superpowers/verification/task4-static-production-2026-12-08/`。

## 下一入口

1. 复用本轮 reader/Bind/owner，不再重复确认 surface 表偏移；生产组装仍需将真实收集的 brush 属性、范围、map/pair 与模型联合封存。旧原始 capture 缺失的表面不能追补成已知。
2. 继续离线缩小上述 VPhysics 对应差异，并实现活跃 displacement 三角形 ray/hull/占位及正确 blend/flags 语义；不能用带厚度的虚构凸体替代。
3. 接通挂载资产身份、统一 renderer/floor 校准版本及实际消费者边界后，才准备下一次有明确判别问题的只读游戏候选。

本轮未部署、启动、注入、提交或推送。已安装候选仍为 `pe-6B16E1AD`；旧采集队列暂停，历史准备失败、C04 和完整 Task 4 不关闭。
