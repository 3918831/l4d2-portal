# Task 4 实采分析：静态提取、模型 bounds 与实物凸体回放

用户完成 `pe-6B15A96F` 定向采集后，已从游戏目录直接读取并保全日志。本次通过的是完整静态**提取**和两色模型 bounds 观察；没有发布新查询、认证孔径或修改玩家移动。

## 身份与保存

- 文件：`PortalStaticGeometry_20261207_155136_22716_1.jsonl`，52,037 字节，SHA256 `51aa10538fda5d7bb157c6deed94d196021feec651acbb01824097de3a7fc384`。
- schema `portal-static-geometry-2`；build `pe-6B15A96F`；地图 `maps/ssv1.bsp`；generation 5；thread 28984；冻结 engine/VPhysics SHA 均匹配。
- 原始 JSONL 和同次 `portal_l4d2_traversal.log` 已复制到 `.superpowers/artifacts/task4-capture-2026-12-07/raw/`，复制前后及归档 SHA 一致。地址字段仅为历史观察，后续绝不重新解引用。
- [保全清单](evidence/task4-capture-2026-12-07/preservation.json)；[分析器结果](evidence/task4-capture-2026-12-07/analysis.json)。分析器以 `--build pe-6B15A96F` 运行，exit 0，`usable=true`、`issues=[]`。

## 游戏观察

实际门对为**墙—墙**：蓝门 angles `(0,90,0)`，橙门 `(0,0,0)`。这与操作说明中的墙—地不同；仍能回答提取与绘制身份问题，本次不能作为地面门证据，不要求仅为恢复旧流程而重采。

| 项目 | 实采结果 | 能证明的范围 |
| --- | --- | --- |
| brush | 蓝侧 7、橙侧 6，跨两侧唯一索引 7 个 | 两个记录区域的完整候选和原始平面已保存 |
| static prop | 全图枚举 61；蓝侧选中 0，橙侧 index 15，solid 6 | 1 个 VCollide solid，12 个凸体，每个 10 顶点，逐项形状数据齐全 |
| displacement | available 0、selected 0，两侧 complete | 当前地图的完整空集合；没有非空 displacement 阳性 |
| 宿主资源 | created 12、released 12、retained 0 | 这次 polyhedron 提取资源平衡；不是 C04 证明 |
| 退出 | console-stop、wrongThread 0、restartRequired false | 无记录的提取故障或 poisoned 状态 |
| 模型观察 | 两色 type 3，draw frame 与记录的门位一致 | 现有渲染对象身份/帧对应；未读取实际顶点到世界的变换 |

两色 render bounds 约为 `(-13.492,-32.25,-54.25)` 至 `(8.25,32.25,54.25)`。蓝门 model bounds 与其接近；橙门 model bounds 的 x 约为 `[-54,54]`。`GetModelBounds` 与 `GetModelRenderBounds` 是不同来源（`engine/ModelInfo.cpp:184–225`），不能用任一包围盒替代[已保全的 24 点门面](task4-model-assets.zh-CN.md)。骨骼、缩放和模型空间对应仍待核实。

采集里的 prop `contents=0` 与 `metadataComplete=false` 仍表示未知；绝不能解释为无碰撞。footer 的 `geometryComplete=true` 不覆盖 `queryComplete=false` 和 `calibrationReady=false`。

## 实物几何离线回放

使用 `tests/prepare_portal_static_prop_fixture.py` 对已通过分析的 JSONL 生成夹具，保留原顶点/线/引用/面数组的 DWORD，按实采矩阵与位置比较三条路径：原值构建的局部模型在实际姿态查询、直接变换顶点/法向后构建的世界模型、再次提取并重建的局部模型。未消费任何保存的宿主地址。只有 VPhysics/tier0/vstdlib 加载到独立 x86 进程，未加载 engine/client/server，也未启动游戏。

共 **739** 次完整 hull/静止占位查询：208 次普通命中、519 次未命中、12 次初始重叠，比较阈值内无差异。最大 fraction 差 `3.15904617e-06`、最大法向分量差 `1.8767134e-05`；预先设定阈值分别为 `1e-4` 和 `1e-3`，未因结果放宽。3 个模型创建/释放，12 个 polyhedron 创建/释放。

首次回放在旧 `PortalGroupGeometry::Transform` 拒绝 unknown contents 时停止，尚未进入 native Build；这不是历史 native 准备故障复现。按两份 Portal 源码的 `TransformAndClipSinglePolyhedron` 补了 `PortalStaticGeometry::TransformConvex`，直接保留拓扑、旋转法向/变换顶点，独立于 contents，不回填假定 SOLID。新增行为测试先失败再通过；几何测试现在共 10 组。

**证据限制：** 这是同一保存几何的三条重建路径比较，采集没有原游戏 prop trace oracle，因此不称为与原游戏行为等价。contents/surface、Ground/Position 原消费者、remote 最终获选、完整局部组查询和生产发布仍未通过。历史准备失败、C04 与旧暂停队列均保持原状态。

## 后续

已补[静态 prop 属性和命中身份适配](task4-static-metadata.zh-CN.md)，13 组行为测试通过。下一轮运行时验证应针对实际 studio 属性、骨骼/模型/世界变换及消费者的明确缺口；不重做本次提取，也不恢复旧广泛采集队列。Task 4 仍在进行。
