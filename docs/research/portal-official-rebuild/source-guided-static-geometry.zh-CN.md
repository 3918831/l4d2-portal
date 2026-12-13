# Task 4c：静态几何的源码与零售接口边界（2026-12-07）

本页保留首次边界调查；后续 reader/adapter、额外 REA 证据和验证候选见[Task 4 续作报告](task4-static-calibration-progress.zh-CN.md)。下文“尚未实现”的状态对应本页调查时点，不能覆盖续作进度。

此次仅针对完整静态查询的新增依赖。源码为 `left4dead2_src` 的固定提交 `c6e36f88f0ce10ee115451060d56d3efe0b46c82`；零售目标为冻结 `engine.dll`，SHA-256 `677bbdc3430879a3c2bf25bd3a181791f2286e540260c946425746456cd3ce2f`。REA/Ghidra 12.1.4 的 30 份完整 Evidence 保存在[记录集](evidence/source-guided-2026-12-07/static-geometry-rea.json)。这是离线静态证据，没有在游戏里调用新方法。

## 1. 先由源码确定需要什么

`L = Reference Code/left4dead2_src/src`。

| 来源 | 需要保留的行为 |
| --- | --- |
| `L/game/shared/portal/portalsimulation.cpp:1898`，CreatePolyhedrons | 世界 brush 和 static prop 分开收集、裁剪；入口/出口局部模型不能只把原世界忽略掉。 |
| 同文件 `:1994–2040` | static prop 先按 AABB 枚举，再获取缓存凸多面体、裁剪，保留 `pSourceProp`；studio model 的 contents/surface 来自 model/studio 信息。几何和元数据是两条依赖。 |
| `L/game/shared/portal/staticcollisionpolyhedroncache.cpp:294–394` | `GetCollisionModel → GetVCollide → solidCount/solids → GetConvexesUsedInCollideable → PolyhedronFromConvex`；顶点及法线分别施加模型变换，复制成自有值后 Release 临时 polyhedron。原 model/VCollide/convex 归宿主。 |
| `L/engine/staticpropmgr.cpp:1998` | GetAllStaticPropsInAABB 使用各 prop 的 WorldSpaceSurroundingBounds 作相交筛选；这是 broadphase，不是精确碰撞，不能用这个 AABB 代替真实模型。 |
| `L/engine/enginetrace.cpp:643–750` | displacement 从相交 leaf/disp 中取 triangle mesh，生成 polysoup 再编译。返回模型不是借来的 BSP 指针；Portal 释放它，见 simulator `:1867–1870`。 |

## 2. displacement：接口存在，完整覆盖不能直接推定

复用已有服务端 EngineTrace vtable RVA `0x3873fc`，REA 读取完整 21 项；slot 15 指向 **RVA `0x178980`**。结合源调用链、反编译和汇编：两个栈参数为 min/max 指针，结尾 `RET 8`；编译结果在 EAX 返回。Ghidra 因 alloca 栈追踪不完整把伪代码返回类型猜成 void，不能据此改 SDK；汇编明确保存编译返回值、清理 soup 后恢复 EAX。

该方法确实按顺序调用物理接口的 soup create/add/compile/destroy；这只是当前 engine 调用边界的静态观察，不自动证明所有 VPhysics 方法可供新 adapter 调用。

**已确认的覆盖限制：** `0x10178c26/3b/50` 对三顶点逐一调用 `0x10155990`；后者是点在 min/max 六界内的判断。只有至少一个顶点在盒内才加入三角形。大三角形可以横穿盒子而三个顶点全在盒外，因此“接口非空/正常返回”不足以设置 `Displacements` 完整覆盖位。这与源实现相符，是几何推论，尚非游戏漏碰撞实测。

还观察到：超过 65,535 累计三角形的分支在 `0x10178d2e–3f` EndTrace 后返回空，没有经过正常的 soup destroy 调用；其他索引错误分支有 destroy。故空返回不能单独解释为“这里没有 displacement”，也不能假定所有错误路径都已释放内部资源。此路径暂不加入生产查询或新自动重试。

下一合同必须保证保守收集：收集所有与覆盖域相交的三角形，或另有已证明能覆盖所有相交三角形顶点的收集域，再对实际域作完整测试。简单扩大固定距离不构成证明。需要区分“确认无几何”“提取失败”“覆盖未证明”，并保留 surface/contents、预算及释放责任。

## 3. static prop：双域接口与容器观察

源码接口名与零售字符串一致，但对象不同。以下均为 image base `0x10000000` 下的 **RVA**：

| 项目 | Server002 | Client005 |
| --- | --- | --- |
| 接口名 | `StaticPropMgrServer002` | `StaticPropMgrClient005` |
| 注册指令 | `0x344bd0` 起 | `0x344bb0` 起 |
| factory | `0x1f3e00` | `0x1f3df0` |
| factory 返回对象 | `0x4333c0` | `0x4333bc` |
| 已初始化 vtable | `0x396f28` | `0x396f4c` |
| GetAllStaticPropsInAABB | slot 6 → `0x1f83d0` | slot 10 → `0x1f7c00` |

注册指令分别把 name、factory 交给 `0x286000` 链表注册器。两个 factory 都是 MOV EAX,对象 / RET。服务端槽位是 **ECX 减 4，再跳往 `0x1f7c00`** 的调整 thunk；不能把同一对象指针配上另一域的槽位。Ghidra 没有将部分短注册函数/thunk 标成函数，本轮通过 REA 的单指令工具确认，没有自建解析器或修改分析数据库。

`0x1f7c00` 消费三个栈参数，`RET 0xC`；逐 prop 调用 bounds 方法、做六个边界比较，向输出容器追加 ICollideable 子对象指针。观察到输出容器 memory/capacity/grow/count/alias 在 `+0/+4/+8/+0xC/+0x10`；增长函数 `0x1f54b0` 使用宿主 `g_pMemAlloc` 的分配/重分配入口。不能传 `std::vector`，不能使用本 DLL 的 CRT 直接释放宿主分配。负 growCount 导致增长函数早退，而调用者仍继续追加，也不能用容量不足的固定外部 buffer 安全截断。

这些结果足以缩小后续核验范围，**尚未形成可调用的完整 prop 提取 adapter**：容器分配/释放、界限与异常保护，ICollideable/modelinfo/VCollide 的相关访问，convex/polyhedron 的提取与临时资源释放，以及非 VCollide 表示的 static prop 均须按实际消费补齐。不得把未支持类型或空 VCollide 静默标记为无碰撞。

## 4. 对实施顺序的影响

继续保留已证 brush 读取、原生 Build/Query/Release 和新的环境资源核心。Task 4c 的下一步以本表为边界补齐 prop 几何/元数据链及 displacement 保守收集合同，再写受控 adapter 与样本测试；随后才能让生产者声明两端完整静态覆盖。Task 4b/4d 同时需要模型来源支持的共同 frame/profile 校准。

本轮没有修改这些 SDK 虚声明或添加未经验证的 native 调用；也不因找到了入口而启动新游戏采集。R01–R12、旧准备失败、consumer 阳性及 C04 的验收条件不变。
