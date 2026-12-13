# Task 5 两端动态查询：边界与进度

日期：2026-12-11。范围仍为本地 listen server 的本地幸存者；R01–R12 不变。上一单元为[持续来源与入口环境](task5-continuous-source-progress.zh-CN.md)。本单元先建立两端枚举、原过滤器同步借用、完整 hull 和结果合并的值服务，随后实现实际 native 适配。值服务通过不等于 C05、C04 或 movement replacement 通过。

## 源码与目标证据

参考树仍为 `c6e36f88f0ce10ee115451060d56d3efe0b46c82`。宿主的 Terror/CS/Base movement 与独立 Portal VPC 的区别沿用现有合同，不把 Portal 文件默认视为 L4D2 活跃代码。

- `game/shared/terror/terrorgamemovement.cpp:2448` 的 `LockTraceFilter` 包含 stuck entity、ghost、倒地、骑乘/搬运等分支，并有嵌套寿命；保留实际 filter/mask，同步回调，不凭实体类别自行重新推断碰撞组规则。
- `engine/enginetrace.cpp:2545–2603` 的实体枚举明确排除 static props；静态物体继续由既有静态查询处理。远端 broadphase 必须重新按完整 swept hull 变换后的包围盒枚举，不能借用入口 leaf list，也不能仅看拥有 VPhysics 刚体的实体。
- `game/shared/portal/portal_util_shared.cpp:35–142` 的 `CTransformedCollideable` 只提供设计参考。其 TestCollision/TestHitboxes 有未完成的 ray 变换 TODO；server movable-owned list 也不证明完整客户端/无刚体感染者覆盖。不能直接照抄并宣称完整。
- 已交叉核对旧树 `src/game/shared/portal/portal_util_shared.cpp:35–142`，同样保留这两个 TODO 和原样转发；它不能补齐新树的这项缺口。旧树的 server 同名副本另存，不按文件名自动视为宿主活跃代码。
- `engine/enginetrace.cpp:1063–1147`：BBox 假定世界轴对齐；OBB 才处理旋转。`public/collisionutils.cpp:1466–1710` 的 OBB hull 算法有 15 个分离轴，保留原始世界轴 hull。其球形早拒绝中心采用局部中心直接加平移，未旋转非零局部中心；将合法盒体重心移入 transform、bounds 改为对称值可保持几何并避开此适配陷阱。这个结论只针对新变换盒适配，不修补游戏原函数或宣称普遍原生缺陷已解决。
- `engine/enginetrace.cpp:1383` 合并规则包含 allsolid/startsolid 和 fractionleftsolid，不能只比较最小 fraction。完整 host trace 还有缩短 entity ray 与终端 hull left 清零行为；新值服务保留完整请求，不能冒称与原生世界缩短路径逐位相同。

目标 `engine.dll` SHA `677bbdc3430879a3c2bf25bd3a181791f2286e540260c946425746456cd3ce2f`。新 REA 原始 Evidence 位于 [task5-dynamic-2026-12-11](evidence/task5-dynamic-2026-12-11/)；分析已关闭并保存 `.superpowers/sdd/2026-12-11-portal-task5-query-entry.zh-CN/dynamic-engine-snapshot.json`。不重新映射已冻结的 player identity / command consumer。

| 已核实 native 边界 | 结论 |
|---|---|
| Server table VA `103873fc`；Client `10387474` | 两域共享 slot4 `10179ff0` ClipRayToCollideable、slot10 `10177f30` Box 枚举、slot11 `10177ed0` Ray 枚举。不能按源码重载声明的文本顺序推算 MSVC vtable 槽。现有 SDK 不因此改序。 |
| ClipRayToCollideable | ECX=this，ray/mask/collideable/trace 四参数，`ret 10h`；保留完整 Ray_t，返回时恢复 axis 字段。分派 custom / VPhysics / BSP / OBB / hitbox / BBox，不能用单一盒体代替所有类型。 |
| Box / Ray 枚举 | 均 `ret 0ch`；Box=(mins,maxs,enumerator)，Ray=(ray,triggers,enumerator)。回调对象 slot0 为 bool EnumEntity，false 停止；引擎 wrapper 过滤 static props。 |
| solid partition masks | Client 返回4，Server 返回1；两个短 stub 由 REA 完整字节证据确认。保留各自域，不把 server 枚举当成 client 数据齐备证明。 |
| GetCollideable slot12 | server `10177540`，client `101774f0`。后者经过完整 handle 和实体列表解析；不能把两域的 IHandleEntity / base entity 地址无条件等同。 |
| OBB dispatch `10158530` → hull `10157930` | 目标保留 15 轴分支与未旋转局部中心的球形早拒绝；非零角度、非 ray 走该分支，tolerance 为 `0.03125`。native 运行对应仍未采集。 |

早期 `enum-ray.json` 实际记录地址 `10177f30`（Box），`enum-box.json` 实际记录 `10177ed0`（Ray）；保留原始文件不覆盖，按参数内的地址及后续正确命名的 `enum-box-abi.json` / `enum-ray-abi.json` 解读。两个短 mask stub 的伪代码查询未成功，随后以 REA read_bytes 的 complete=true 证据核对；不以失败的反编译结果作事实。

## 实施合同

新 `PortalDynamicQuery` 将同步组合既有静态服务与两端动态枚举。Backend 必须提供当前门/命令资格、实体完整 handle 身份、实际 filter 和按类型的 native clip；所有回调只在当前调用借用。过滤拒绝可以跳过，未知类型/缺失碰撞数据/枚举截断/删除或 serial 换代必须返回不可用，不能当成无遮挡。

完整原始 ray/mask 传到每次 clip；远端把实体几何变换到入口空间，不旋转后收缩玩家 hull。结果使用独立 `CompleteValue` 标签与复制的 surface 名称，不能伪装成 `CompleteStatic` 或实际游戏 trace。最终发布前再次校验获选实体，禁止留下借用 surface 指针。WorldOnly 不枚举动态；其他 trace type 仍用原实体过滤器。

本阶段未接入 native backend、真实 filter、Ground/Position 完整动态消费、碰撞响应、C04、玩家选择或提交。下一单元继续补这些依赖；不启动游戏，不要求重复旧采集。

## 代码与离线验证

`PortalDynamicQuery.h/.cpp` 已登记工程。Query 先复制输入值，再同步获取静态结果；对 dynamic-only partition 做两端枚举，原ray不变，宽阶段bounds包含完整swept hull，重复token按同端去重。预算截断/未知结果返回不可用，filter/clip期间实体serial改变、删除或门版本撤销返回Stale；后续回调删除前一个获选实体时也拒绝发布。未保存callback或native对象，最终结果没有borrow token/surface地址。

- **19组行为通过**：双域/完整ray字节/mask、所有trace type、remoteRelevant、过滤拒绝与缺失、异常、删除/serial复用、获选实体晚失效、枚举不完整和限额、坏身份/版本、稳定tie与startsolid/allsolid/left、ray与hull区别、材质值、36种旋转下完整sweep八角覆盖、27种旋转下非对称盒体重心等价、非法变换、重复token、输入值复制。最后一组先暴露缺失impact normal仍成功的问题，修正后保留合法非单位SAT法向与无impact的重叠结果。
- **9组既有 ParticipantQuery 回归通过**。无消费者/原查询改写；Ground/Position 仍为原先的静态值消费者。
- **Debug x86 0错误/0警告**；standalone的既有C4324对齐提示保留。初次缺模块RED、impact-normal断言RED、全部GREEN和构建输出均保存在 `.superpowers/sdd/2026-12-11-portal-task5-query-entry.zh-CN/dynamic/`。
- 新离线构建 **pe-6B1C0328**，SHA `48b3e0e88cacb357c3689aed5904e7c82d58f5b7a8023e3c9a8ae4ae0d5b6d43`。游戏安装仍为 **pe-6B1B8CFE** SHA `37befde5a9adb7f118aa871e4e0623fef88a828b7cbbd3ccf863497ad430c055`。本单元没有部署/启动/注入/提交/推送。此SHA文字在后续native单元纠正一处漏字，原机器验证记录与文件身份未变。

后续必须让真实native提供者证明过滤、实体类型、零刚体角色、远端数据完整性、缩短ray与响应；19组假提供者下的值行为不是游戏动态阻挡证据。源/入口持续重建运行态、Task4实际消费者、完整Task5、C04、历史准备失败、深体积地形与正常穿越/R08继续开放。

[机器验证记录](evidence/task5-dynamic-2026-12-11/verification.json)：498个源码文件封存于 `.superpowers/artifacts/task5-dynamic/pe-6B1C0328/`，437条既有证据/产物记录哈希复核通过，19份新REA原始记录及关闭时的41条分析证据snapshot保留。

后续已完成[原生包装/双域完整身份单元](task5-dynamic-native-progress.zh-CN.md)；本文的构建/阶段状态是Task6历史记录，新的实际Backend仍按Task8继续，不重做这里的值测试或engine映射。
