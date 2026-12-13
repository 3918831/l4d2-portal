# Task 4：属性、绘制姿态实采与轮廓映射（2026-12-08）

`pe-6B16E1AD` 的两项定向观察均已完成，无需重做本轮采集。实际 prop 属性已取得；已把保存的模型轮廓与两色门的实测绘制矩阵连接起来，并实现可复用的纯值映射。**Task 4 整体仍未完成：完整静态查询与消费者、挂载模型身份的生产验证、renderer/floor 共用发布尚未接线。**

## 原始证据与观察范围

游戏根目录读取到 `PortalStaticGeometry_20261207_171618_28300_1.jsonl`，53,130 字节，SHA256 `7aca1273ac323099d9974382ac3c1ac56dd235e9eaad4f1d27b6a73572e0cd9d`。文件时间为 UTC 2026-12-07 17:16，对应本地 12-08。已与 traversal log 一起按原字节归档到 `.superpowers/artifacts/task4-metadata-pose-2026-12-08/raw/`；复制前后及归档 SHA 相同，见[保全记录](evidence/task4-metadata-pose-2026-12-08/preservation.json)。

| 项目 | 实测结果 |
| --- | --- |
| 候选/地图 | `pe-6B16E1AD` / `maps/ssv1.bsp` / generation 5 |
| 门位 | **墙—墙**；蓝 `(-583.71875,-1520.46875,-65.96875)` / `(0,90,0)`；橙 `(-780.46875,-1344.0625,-65.96875)` / `(0,0,0)` |
| Brush | 蓝侧 7，橙侧 6 |
| Static prop | 橙侧 index 15，一个 solid、12 凸体；`contents=1`、`surfaceProps=17` |
| Displacement | 两侧 `available=0`，完整空库存；没有真实 displacement 命中样本 |
| 模型观察 | 两色 bounds、modelToWorld、bone0ToWorld 均完整；每个模型 1 根骨骼 |
| 生命周期 | created/released **12/12**，retained 0，wrongThread 0，无 restartRequired |
| 分析器 | `--build pe-6B16E1AD` 退出 0；usable、extensions.complete 为 true，issues 为空 |

完整[分析输出](evidence/task4-metadata-pose-2026-12-08/analysis.json)保留两色矩阵。`surfaceProps=17` 是该运行中的表面索引，未据此猜测材质名称。几何记录原本的 `contents=0/metadataComplete=false` 保持原状，属性由同一 capture 内匹配 side/index 的独立 `prop-studio` 记录提供；旧 `pe-6B15A96F` 不能追认此属性。

## 模型坐标的来源与核对

**源码 S：** 固定 L4D2 快照仍为 `c6e36f88f0ce10ee115451060d56d3efe0b46c82`，工作树无修改。`studiorender/studiorender.vpc:31` 包含 `r_studio.cpp`；`studiorender.cpp:460` 调用 `ComputePoseToWorld`。其 `r_studio.cpp:277–310` 活跃实现使用 `boneToWorld * poseToBone`，静态 prop 和 linear bones 另有分支；后面的 `#if 0` 实验不采用。旧 Portal SDK 的 `public/studio.h` 也声明 poseToBone，但该树没有对应 renderer 实现，不能称两份 renderer 已逐行比对。绘制参数来自已冻结的 [Setup/Execute 零售证据](task4-static-metadata.zh-CN.md)，没有重做接口映射。

**工具/资源事实：** 复用原 Crowbar 0.68 二进制（SHA `4b5fc8f...45b2a`）与保存的模型。REA 对该托管工具作静态成员检查，绑定 SHA/MVID/方法 token，见[索引](evidence/task4-metadata-pose-2026-12-08/crowbar-evidence-index.json)；完整 9 项 Evidence 位于 `.superpowers/verification/task4-model-mapping-2026-12-08/crowbar-rea-evidence.json`。这不是游戏引擎新 ABI 证据。

导出器 [固定源码](https://github.com/UltraTechX/Crowbar-Command-Line/tree/0c5950af196fe1edcce55b2b54d3c159490e5db0) 的 `GameModel/SourceModel49/SourceSmdFile49.vb:1566` 在非 static-prop 分支写原 VVD position；只有 static-prop 分支交换 x/y。`SourceQcFile49.vb:3924` 的 `$definebone` fixup 六值是固定零，**不能用导出的零值推导绑定矩阵为单位矩阵**。

因此通过已有 Crowbar 的公开 `SourceMdlFile49` 读取器直接读取保全资源的 header、header2 和 bones（未编写 MDL 二进制解析器，也未读游戏进程）。普通 shell 执行输出与 REA 静态证据分开记录。蓝模型 version 48、橙模型 version 49；两者 flags 0、linearBoneOffset 0、唯一根骨骼 parent -1，`poseToBone` 实际为单位矩阵。两个 SMD 各 **2,070 个顶点行**全部仅以权重 1 绑定 bone 0。原资源和两份 VPK 的字节一致性复用[资源记录](task4-model-assets.zh-CN.md)。

**游戏观察 R 与离线推导 D：** 根骨骼相对 modelToWorld 的 yaw，蓝约 `89.999911°`、橙约 `89.999758°`。将 24 点经绑定矩阵和实测 boneToWorld 变换，再投影到记录的 draw frame：

| 模型 | 最大离面误差 | 最大轮廓坐标差 | 映射宽 × 高 |
| --- | --- | --- | --- |
| 蓝 | 0.000047682 | 0.000001888 | 63.320695226 × 107.896798 |
| 橙 | 0.000133988 | 0.000001888 | 63.320695226 × 107.896798 |

单位为 Source 世界单位，非像素；误差符合记录矩阵的 float 精度。完整 24 点、世界坐标、输入 SHA 和工具输出见[映射结果](evidence/task4-metadata-pose-2026-12-08/model-mapping.json)。这是“固定资源 + 两帧实测姿态”的离线重放，不能证明所有挂载优先级、开关动画和任意姿态均已在游戏验收。本轮没有地面门样本；任意倾斜/roll 的覆盖来自纯值测试。

## 已实现与验证

`PortalModelAperture` 接受明确的 pose-space 单骨骼面测量、MDL/VVD SHA、测量 revision、采样 map/pair/side、当前 draw frame 和保存的矩阵。组合绑定矩阵后输出完整有序凸轮廓，供 `PortalGeometryCalibration::Resolve` 共用。它拒绝未知格式/身份、不完整 pose、旧版本/门位、非刚体/反射/非有限矩阵、非共面/退化轮廓；无默认尺寸或矩形降级。刚体容差 1e-4、平面和位置容差 0.001；不会借此扩大轮廓。

12 组行为从空实现的断言 RED 到 GREEN：两色实测矩阵、任意斜面/roll、非单位绑定矩阵、旧身份、错误资源、缺记录、缩放/反射、非共面及无效轮廓、完整 hull 擦角反例、滚转后的完整轮廓贴地。模块已登记到项目，但没有游戏调用者；调用者仍须证明挂载资源身份，不能只把模型名称和 SHA 字符串填入便宣称运行认证。

实采 prop 的回放生成器新增同 capture 的属性关联，5 项 RED→GREEN 验证缺失/重复/串侧/串物件/错候选拒绝、已知零与未知区分、原几何不修改。新原生回放继续比较原地局部模型、变到世界的模型、重提后重建模型：

- **860** 次完整 hull/占位查询，246 次命中、602 次未命中、12 次重叠；阈值内无差异（fraction 最大差 `3.24845314e-6`，法线分量最大差 `1.8767134e-5`）。
- 258 个命中/重叠结果正确带入 `contents=1`、surface 17、prop index+1=16，原 fraction/法线/重叠/端点保留；包括 19 次朝上表面的命中。
- world 绑定使用显式**离线合成 token**；未物化真实 entity/surface 名称指针，未调用游戏 Ground/Position helper，不能当作消费者阳性通过。
- 自建模型 **3/3**、临时 polyhedra **12/12** 释放，无 poison。没有原游戏 trace oracle，和前次 739 项一样只比较重建副本，见[回放结果](evidence/task4-metadata-pose-2026-12-08/prop-replay-results.jsonl)。

完整 Debug x86 Rebuild 通过，只有原有 5 个 convar C4355 警告；Python 159 项通过。日志在 `.superpowers/verification/task4-model-mapping-2026-12-08/`，[本轮核验记录](evidence/task4-metadata-pose-2026-12-08/verification.json)保存命令、身份和限制。本轮未部署新 DLL，游戏目录仍为已测 `pe-6B16E1AD`，未启动游戏或注入；改动未提交、未推送。

## 下一执行入口

**同日后续已推进：** 按来源查询、owner、Ground/Position 值消费者和 24 点挖洞几何已接通并完成组合原生回放，见[最新接线进度](task4-static-query-progress.zh-CN.md)。以下生产身份/实际消费者与发布要求仍保留；不要重复已取得的实值观察。

1. 使用本轮 `PortalModelAperture`、24 点资源和 pose 证据继续校准生产接线；把加载身份、当前 map/pair 和观察关联起来，由一次发布共同驱动 renderer/floor，不能再用旧 32/54/56 常量充当来源。
2. 完整静态查询仍需将按来源保存的 brush/prop/displacement 及属性纳入同一生产快照与选择链，证明覆盖范围、remote 最终获选及 Ground/Position 实际消费；空 displacement 库存不能替代有地形场景的证据。
3. 本轮不生成新的游戏采集要求。先完成上述离线接线和缺口定位，只有需要区分运行行为时再准备明确候选。旧准备故障和 C04 独立保留，所有旧广泛验证继续暂停。
