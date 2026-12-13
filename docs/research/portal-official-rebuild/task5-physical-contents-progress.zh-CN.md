# Task5：动态物理值查询的 contents 前置服务

**后续检查点：** [原生凸体输入与混合过滤](task5-physical-native-input-progress.zh-CN.md)已补充gameData/几何复制及受控同模型混合过滤。本文件保留当时的常量回调证据和局限，动态资源寿命及真实studio/Physics2仍开放。

日期：2026-12-12。接续[地形 tiny 查询](task5-physical-terrain-progress.zh-CN.md)。本轮完成**不可变凸体输入的逐凸体 mask 过滤和 raw contents 结果**，并明确动态缓存的真实输入及寿命缺口。**尚未接通动态 tiny 原生入口或跨帧缓存**；原有拒绝保护保留，完整 Task5 没有关闭。

离线 **pe-6B1D15DB**，SHA `2a1cce0e4982104d3b63d21e6eed85e7a44042b4559d4fd61646546f66f612da`；包 `.superpowers/artifacts/task5-physical-contents/pe-6B1D15DB/`，见[核验清单](evidence/task5-brush-2026-12-12/verification-physical-contents.json)。Debug x86 0警告、0错误。安装版 **pe-6B1B8CFE** 未变；没有游戏请求、部署、启动/注入、提交、推送或新 REA 会话。

## 1. 过滤 contents 与最终 trace 属性必须分开

参考快照 `c6e36f88f0ce10ee115451060d56d3efe0b46c82` 未变。宿主 `engine/enginetrace.cpp:836–1035,1201–1295` 和既有冻结 engine 证据确认：

| 路径 | 过滤所用 contents | 命中后的外层归属 |
| --- | --- | --- |
| 无模型物理对象 | 原 mask、空 IConvexInfo；本次原生观察确认默认 SOLID=1 | 仍由原外层 Clip 完成实体归属；不能伪装成 studio |
| Legacy studio | gameData=0取 header.contents；正值取 bone(gameData−1).contents | 外层重新填 header.contents、`**studio**` 和 header surfaceProps |
| Physics2 studio | 忽略 gameData，取 header.contents | 仍走相应外层 studio 归属；本轮不认证真正 Physics2 几何 |
| brush 物理 | 对应 brush.contents | 与 BSP/生成几何的身份和表面合同分开 |

复用 [engine VPhysics 分派及回调证据](task5-remote-box-progress.zh-CN.md)、[studio 缓存边界](task5-remote-studio-progress.zh-CN.md)和冻结 VPhysics `81430→a9530`。没有重新分析已证实体列表、Box、BSP或 getter，也没有因源码声明新增 `CreateQueryModel` 等未核验调用。

现有 `PortalStaticNative::Extractor` 只复制几何，刻意将 contents 留为0；它没有返回可证明的凸体 gameData 身份。**提取顺序不能冒充 bone/gameData 对应，全部填 header.contents 也不能代替 Legacy studio 的真实过滤。** 新 API 接收的是调用者已经解析并证明对应的值，不替调用者猜原生身份。

## 2. 实现合同

`PortalPhysicalTraceValue::PrepareContents` 接收同长度的凸体顶点数组和32位 contents 数组，完整验证几何后共同发布不可变模型。失败保留旧模型；调用者随后修改输入数组不会改变已准备模型。contents=0合法，所有高位均保留。

`QueryContents` 在几何查询及初始重叠处理**之前**执行 `contents & mask`。排除的凸体不能造成 startsolid、allsolid或抢占近命中。命中 trace 返回获选凸体的完整 contents，不能返回位交集；相同时刻、多个重叠沿用保存输入顺序。`piecesTested/piecesFiltered` 记录实际工作，遇到初始重叠提前结束时不是整个模型的总数。

完整 ray、offset、isRay/swept 和非零体积保持。未提供逐凸体值的现有凸体/三角形模型仍默认 contents=1，原 `Query` 等价于全 mask；已有静态 Owner 路径保持。几何容差、原生 ray、SDK ABI和原生分派均未改变。

这层结果仍是 raw physical 值结果；原生材质名、编译面、bone 身份、外层 studio header 属性及实体归属没有被这个 API 认证。模型不借用原生指针，也没有产生新的动态生产者或第二套 Owner。

## 3. 动态缓存寿命审计

源码并不支持“实体 handle 和模型指针相等，所以缓存可长期复用”的推断：

- server/client 的活动 VPC 都编入 `baseentity_shared.cpp` 和 `physics_shared.cpp`。`VPhysicsSetObject`（1287行）、`VPhysicsDestroyObject`（1322行）以及 server/client 各自的 `VPhysicsSwapObject` 会在同一实体内替换/销毁物理对象，实体完整 handle 本身不是物理资源代次。
- `physics_shared.cpp:634` 根据实际对象销毁 Physics2 actor 或旧物理对象，不能把一种后端的寿命外推到另一种。
- 活动 `datacache.vpc:30` 的 `mdlcache.cpp:1025` 在 Flush 中销毁 VCollide；1494行的 GetVCollideEx 可能同步加载，也可能共享其他模型的碰撞资源。既有 AddRef/BeginLock 不能当作阻止显式 Flush/reload 的通用锁。

下一缓存必须在受支持的同步借用内取得完整 source/domain/handle/model/header/backend 身份，复制有证明对应的几何和 contents，持久化原始输入后在同一 Owner 准备/发布；资源替换、卸载、后端变化须撤销。仅比较地址不能解决原地修改或地址复用。完整提取不能塞进每次 movement trace。仍需确定可核验的资源代次/失效事件或不可变载荷证据；本轮没有用一个“版本字段”夹具伪装该问题已解决。

两棵参考树的静态 polyhedron cache 只提供 map/static-prop 准备机制，不能直接充当动态寿命协议。相关路径、条件编译和未决边界收录于工作目录的 `source-audit.md`，后续应直接复用。

## 4. 验证及明确限制

| 检查 | 结果 |
| --- | --- |
| 值查询 | 11组，含零 mask、零 contents、最高位、完整字回填、排除初始重叠、同刻顺序、失败事务和输入独立拷贝；普通及 `/O2 /fp:strict` 通过 |
| 过滤/几何组合 | 1,248种查询组合通过，其中936种有候选并进入独立4D判定，312种无候选；这是值输入的混合 contents 对照 |
| 反向控制 | 删除过滤的 mutant 在零 mask 行为断言失败；把输出改为 contents & mask 的 mutant 在完整字回填断言失败，均非编译错误 |
| 相关回归 | PhysicalTrace17、TriangleTrace5、PhysicalOwner14、TerrainOwner3、ProductionEnvironment17、DynamicProvider67通过 |
| 构建 | Debug x86 0警告/0错误；值核保持 strict FP |

冻结 VPhysics 的新独立 helper 建立两个真实模型：单凸体及双凸体。沿已核验 slot36传入原 mask、空回调或每模型常量回调，覆盖点/tiny/正常 hull、命中/穿出/静止重叠/clear及8个32位掩码。**1,728条原生控制，594命中、396初始重叠；模型2/2释放，原 ray及trace周围保护字节保持，无 solver 提示。**

将这1,728条已保存记录重放到值实现，命中、startsolid、allsolid、完整 contents、surfaceProps和surfaceFlags全部一致。只比较这组已记录字段，**没有 native plane/endpoints/材质名的对应证明**。fraction 的132条差异单列：66条点输入最大差 `2.98023224e-8`，66条 tiny 最大差 `3.36766243e-6`；576条正常 hull 输入的 fraction 无差异。不把这些记录称为全部字段逐位相等。

原生所有实际回调 gameData 都为0，每个模型内使用同一常量 contents。因此这些是**真实原生 mask/回调/结果规则控制，不是实际混合 bone contents 的整段查询**。独立值测试的混合 contents 与原生常量控制是不同证据；不得拼接成已经验证真实动态数据生产。没有实际 Physics2 几何、缓存寿命、消费者或 C04 的新认证。

初始缺过滤 RED、两份反向控制源码/exe、原始 native 输入/输出、值重放、分析、回归和构建均封存；上一轮3,217条记录及611份归档源文件在修改前核验通过。旧封存脚本、包和失败证据未覆盖。

## 5. 下一步

1. 补齐真实动态输入的凸体/gameData对应及稳定复制证据；保留无模型、Legacy studio、Physics2、brush 的不同合同。不能以常量回调测试关闭真实混合 contents 项。
2. 建立同一 Source/Owner 的资源失效、准备缓存和原始输入持久化，再把当前逐凸体值路径接到动态 tiny 入口及原生外层归属。所需未核验 native 边界先补目标证据，不猜ABI或永久借用。
3. 继续其余 custom/hitbox/阻挡类型、client出口/PVS、缩短 ray、实际消费者、C04、参与者选择及唯一提交。完整 Task5、Task4实际消费者、历史准备失败、正式穿越/R08仍开放。

当前没有新的游戏验证要求。需要实际运行回答的问题及候选具备条件后，再提供明确操作。
