# Task 4：静态提取与尺寸校准续作（2026-12-07）

**最新进度（2026-12-08）：** `pe-6B16E1AD` 观察已完成；actual prop contents=1/surface=17，两个实际骨骼矩阵与保全模型单位绑定矩阵已用于 24 点映射。新增 `PortalModelAperture` 12 组 RED→GREEN、同 capture 属性关联 5 项 RED→GREEN；860 次原生回放含 258 次属性命中/重叠和 19 次朝上命中，资源 3/3 模型、12/12 临时 polyhedra。详见[本轮分析和下一执行入口](task4-metadata-pose-analysis.zh-CN.md)。旧“下一观察”已完成，无新游戏采集要求；当前仍缺完整静态查询/实际消费者和校准的运行时统一发布。

Task 4 **仍在实施**。本轮已把此前只能查阅的静态几何边界变成有测试的提取器，准备了独立的只读游戏采集候选。完整查询、实际门洞轮廓认证、表面元数据、Ground/Position/remote 阳性和生产 renderer/floor 接线仍待完成。没有修改玩家移动结果、BSP 或旧准备故障状态；C04 不受这些结果影响。

**最新续作：** 用户已完成 `pe-6B15A96F`，[实采与回放分析](task4-capture-analysis.zh-CN.md)通过：实际墙—墙门对，brush 7/6、1 个 prop 的 12 凸体、两色模型 bounds，12/12 释放；displacement 是完整空集合。随后补了[studio 属性/命中身份](task4-static-metadata.zh-CN.md)及保留拓扑的刚体变换，真实凸体 739 次离线 hull/Position 查询比较通过。下一候选用于读取实际 prop 属性和模型/根骨骼矩阵，不重复旧广泛验证。此处较早的“下一步采集 bounds”文字保留为历史，不是新待办。

当前已安装的下一候选为 [`pe-6B16E1AD`](task4-metadata-pose-capture.zh-CN.md)，见[独立审查](task4-metadata-candidate-review.zh-CN.md)及部署回执。154 项 Python 测试、完整 Debug x86 Rebuild 与最终增量构建通过；游戏实值待观察，固定不认证 query/aperture。

## 已实现

| 模块 | 行为与验证 |
| --- | --- |
| `PortalGeometryCalibration` | 显式凸轮廓、身份、版本及证据类型；按完整轮廓对 floor plane 的最低支撑点贴地，沿承载面内方向移动，保留斜面/roll。bounds/扩张 proxy 不能认证轮廓；结果越界拒绝。10 组行为验证，含实测 24 点模型夹具。尚未接入放置。 |
| `PortalStaticGeometry` | 三角形/AABB 13 轴 SAT，包含三顶点均在盒外的穿盒反例；新增不依赖 contents 的保留拓扑刚体变换。10 组验证，失败保留旧输出。 |
| `PortalStaticGeometryCapture` | 依 REA 已核实的运行时布局复制 displacement 网格、prop 枚举与变换；复用 `IMemoryReader`，没有增加磁盘 BSP 解析器。13 组内存夹具验证。 |
| `PortalStaticNative` | 通过已证接口借用 convex，申请独立 polyhedron，复制顶点/拓扑/法线后用宿主析构释放。满额枚举、栈工作区预算、读取失败均明确拒绝；未知归属保留指针并 poison。独立 x86 VPhysics：6 个复制/6 个释放、189 组完整 hull 回放对比通过；另以 2/2 验证部分失败仍消耗累计分配预算，耗尽后不再分配。 |
| `PortalStaticGeometryProbe` | 显式命令启动、主线程一次提取两端区域；每个 native 提取前刷盘阶段记录；实际 DrawModelExecute 回调记录两种门模型 bounds 及 draw frame；换图/门版本变化结束。默认关闭，不替换查询。 |
| 采集分析器 | schema 2 校验候选/module 身份、各侧 inventory/明细数量、prop solid 声明与唯一形状数据、生命周期/累计预算及模型观察完整性。新 features 扩展要求 prop-studio/model-pose 记录逐项齐全；旧采集不可补认。14 项测试；永不自动认证孔径或完整查询。 |
| `PortalStaticMetadata` | 已核实的 header 字段 → 完整属性/不可用；mask 排除和双域当前 world/index+1 身份修饰。13 组行为；不直接发布 native trace。 |
| `PortalModelPoseCapture` | 已核实 Execute 借用期间读取一骨骼模型的 model/bone 两个矩阵，检查范围、数值与前后变化。5 组行为；只保存观测，不认证 SMD/world 对应。 |

新增纯模块均有 RED→GREEN 记录。捕获器首轮测试暴露旧头文件全局对象的链接耦合，先把现有 `IMemoryReader` 原样移至独立头，再确认行为断言失败和通过；首个链接错误不算 RED 行为证据。分析器最初五项用例属于完成后验证，审查新增四项有缺陷复现→修正记录。孔径容量已由 16 调至 32，实测 24 点夹具完整保留；孔径 9 组、校准 10 组及 owner 11 组通过。全量 Python 149 项通过，Debug x86 构建通过。

## 零售边界与决定

冻结 `engine.dll` SHA `677bbdc3430879a3c2bf25bd3a181791f2286e540260c946425746456cd3ce2f`，`vphysics.dll` SHA `fb67731de574e015cfcbd5c2544098f4a2305695bbcd3c529356bc22890323bf`。以下为 RVA；source 路径均相对 `Reference Code/left4dead2_src/src`。

| 项目 | 证据与使用方式 |
| --- | --- |
| displacement 完整复制 | `CM_GetDispCollTree` `0x150a30` 检查 count；count/tree 全局 `0x688768/0x68876c`，stride `0xf4`；装载 `0x152b70`、清理 `0x153530`、分配 `0x165120`。`GetVirtualMeshList` `0x163430` 给出 power/verts/count/indices 布局。运行时复制全部候选树三角形，再做 SAT，绕开旧 `0x178980` 的顶点入盒筛选。 |
| displacement 元数据 | contents `+0x20`、raw flags `+0x2c`、两个 surface `+0x6c/0x6e`、vertex 指针 `+0x70`、count `+0x78`、triangle 指针 `+0x80`。三角形 stride 24，前三 ushort 取 `&0x1ff`，`+6` flags 原样保留。raw ray/hull/physics flags 不被合并解释；读取结果不能直接成为 movement trace。 |
| prop 无宿主容器分配枚举 | Client005 对象 `0x4333bc`，vtable `0x396f4c`。`0x1f7c00` 证明数组 `+0x1c`、count `+0x28`、stride `0xd8`、ICollideable 子对象 `+8`；构造器 `0x1f4710` 和 vtable `0x396b44` 交叉核对。逐项完整复制，拒绝预算截断，不向宿主传 `std::vector`。 |
| prop 变换/范围 | ICollideable slot 7/10/11/15 分别证实 model `+0x20`、matrix `+0x64`、solid byte `+0x31`、world bounds `+0x98/+0xa4`。无碰撞 0 跳过；2 的实际 axis-aligned 表示、6 的 VCollide 分开；其他类型明确未支持。保留 source handle object/index，尚不发布为当前域 trace handle。 |
| modelinfo | Client004 vtable `0x3902e4`；slot 5 `GetVCollide(model*)` → `0x1b0190`；7/8 bounds → `0x1afbd0/0x1afc20`；10 type → `0x1afdd0`。重载的 MSVC 槽位顺序不能按头文件顺序猜。bounds 仅是包围盒证据。 |
| convex/polyhedron | VPhysicsCollision007 slot 30 → `0x83280`，三个栈参数，`RET 0xc`，返回 min(actual,capacity)，故等于容量时拒绝。slot 55 → `0x81de0`，两个栈参数 `RET 8`；false 使用 `0x12c0b0` 独立宿主分配，poly vtable `0x1709fc`、28 字节头。复制后调用已核实的 scalar deleting destructor `0x12c080`，flag 1。原 collide/convex 不释放。 |

源码依据：`engine/staticpropmgr.cpp`、`engine/ModelInfo.cpp`、`engine/cmodel_bsp.cpp`、`public/dispcoll_common.cpp`、`public/vphysics/virtualmesh.h`、`game/shared/portal/staticcollisionpolyhedroncache.cpp`、`game/shared/portal/portalsimulation.cpp`。这些用于恢复意图和依赖，新增地址/布局来自 REA。引擎方法未生成函数时使用受支持的单指令查询；一次 objdump 全量输出超过 MCP 传输预算，已按 REA 恢复指引导出完整 bundle，未自建替代工具。

可复核记录：[engine 第一组](evidence/task4-static-calibration-2026-12-07/engine-boundaries.json)、[engine 第二组](evidence/task4-static-calibration-2026-12-07/engine-boundaries-2.json)、[VPhysics](evidence/task4-static-calibration-2026-12-07/vphysics-boundaries.json)。完整 session snapshot/bundle 与 RED/GREEN、构建日志在 `.superpowers/verification/task4-static-calibration-2026-12-07/`，REA 会话已关闭。

## 下一步由什么证据决定

使用[候选操作说明](task4-static-calibration-capture.zh-CN.md)先检查真实地图提取是否完整、有无预算/未支持模型和线程问题，再使用保存的原值补充离线回放；不是再跑旧全流程。用户随后提供的 K: 模型目录含编译资源；现已[导出 24 点门面并匹配两个游戏 VPK](task4-model-assets.zh-CN.md)。游戏 bounds/draw frame 仍用于核对运行时映射，最终可见/可穿孔径须连同骨骼、缩放与 renderer 统一；不会自动用包围盒替代。

prop 的 studio contents/surface、两端来源到当前域 metadata 的恢复、displacement ray/hull 标志语义及原生查询编译、任意孔径的局部组生成/renderer 共用仍未接线。提取到的 prop `Piece.contents=0`、`metadataComplete=false` 表示未知，不能当作无碰撞或默认 SOLID。只有这些责任连同支撑/占位/remote 阳性闭合后，才能发布 `PortalLocalEnvironment`、关闭 Task 4；本候选始终记录 `queryComplete=false`、`calibrationReady=false`。
