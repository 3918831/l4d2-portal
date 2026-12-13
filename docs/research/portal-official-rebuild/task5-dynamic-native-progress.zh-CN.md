# Task 5 原生查询边界与双域完整身份

日期：2026-12-11。接续[动态值服务](task5-dynamic-query-progress.zh-CN.md)，执行子计划 Task7。完成的是原生调用包装与身份解析，尚未组合成实际动态 Backend，也未替换游戏 trace。Task5、C05、C04、实际消费者和穿越验收继续开放。

## 交付内容

- `PortalDynamicNative` 包装已冻结的 engine slot10 Box 枚举与 slot4 ClipRayToCollideable。绑定核对共享槽和两域各自的 slot12/27；使用 x86 thiscall，保留原80字节 ray/mask，复制84字节 trace 和材质名，不返回借用 surface 指针。
- 枚举 visitor 同步借用；false 停止，C++异常在回调内收敛。允许 visitor 内裁切，但原生调用期间禁止重新绑定。实例固定创建线程；原生异常、输入被改写或输出守卫损坏产生永久 native fault，不能靠重绑恢复。未来 Backend 必须把该 fault 传播到既有 Source/Owner 的 restart 路径。
- `PortalNativeEntityIdentity::ResolveClient/ResolveServer` 在各自实体表中比较完整 serial，再用已有 GetRefEHandle 字段验证返回对象，最后重读表项和列表身份。区分 Found/Missing/Unavailable；读到半途变化不能当成不存在。返回地址仅在当前线程/地图/调用期借用，原 filter 或 clip 回调之后必须重新解析。

没有新增原生模型 owner、游戏 Hook 或 native trace 回填。现有 `Read` 的客户端/服务端 getter 规则不变。代码可编译不代表冻结 ABI 已经在新运行候选中执行。

## 源码与目标映射

新树仍为 `c6e36f88f0ce10ee115451060d56d3efe0b46c82`。`game/shared/entitylist_base.h:140` 的 LookupEntity 比较 serial；client 的 `GetClientUnknownFromHandle` 使用该语义，server `entitylist.cpp:39` 定义独立 gEntList/g_pEntityList。`entity_tools_server.cpp:79–113` 活跃 GetIServerEntity 仅作跨域网络 serial 桥，禁用分支与活跃路径分开，不作为服务端完整身份验证。现有 Portal 双树的 transformed collideable TODO 与类型适配限制继续保留。

| 域/边界 | 冻结目标事实与实现选择 |
|---|---|
| Client SHA | `d2553cca3a63bdd844864f5fee2c20a233ab19dee816463a90857b95309982a2` |
| Client lookup | VClientEntityList003 工厂 RVA `0b8cf0` 返回接口 `+74a574`；主对象 `+73a560`，接口子对象偏移 `10014`，表 RVA `564b60`。slot2 RVA `0bb4c0`，ECX=接口，handle按值，ret4；info=interface−10010+(handle&FFF)×16，完整 `handle>>12` 与 info+4 比较，失配/null返回空。实现验证 slot2，双读表项，并复用 client getter RVA42110/字段+178。 |
| Server SHA | `278a48dbc2668d6a9e826b3ba47ce798e343b46d4f8b26eda30e8ccc72f1d3dd` |
| Server lookup | RVA `2c0a0` 内联完整 handle 查询：g_pEntityList 位于 `+75e9b8`，其值 `module+7e0760`；info=list+4+(handle&FFF)×16，完整 `handle>>12` 与 info+4 比较。初始化 RVA5859b1 写最终表 `module+5f3a78`；构造期间基表5f3ba8不接受为Ready。实现只读全4096槽，包含server-only index，复用 getter RVA2c070/字段+3a0。 |
| Server tools 桥 | 工厂 RVA4cf050→对象7c6a08→表6fb31c。slot0是析构，不是GetIServerEntity；slot1 RVA4cf5f0才是桥，它只比较mask3ff000。slot7/8 First/Next通过gEntList，不授予完整serial语义。未改变现有SDK声明。 |
| Engine | 沿用已冻结 SHA `677bbdc3430879a3c2bf25bd3a181791f2286e540260c946425746456cd3ce2f` 与[边界表](task5-dynamic-query-progress.zh-CN.md)。包装已实现，游戏调用方尚未接入。 |

原始 REA 在 `evidence/task5-dynamic-native-2026-12-11/`。Client关闭快照含35条，Server关闭快照含38条，均保存在 `.superpowers/sdd/2026-12-11-portal-task5-query-entry.zh-CN/dynamic-native/`。无需重开默认分析来重做本表。

保留调查中的限制与失败：server-tools-bridge/first/next早期文件按未计析构的槽命名，实际分别为析构/IsInNoClip/未识别First；以随后 `server-tools-slot1-bridge`、`slot7-first`、`slot8-next-assembly` 为准。短stub未被Ghidra识别为procedure时，改用受支持的逐指令检查；不把失败的assembly请求当证据。Server符号表查询超过MCP返回预算后使用官方export_evidence_bundle恢复，完整69,997,513字节记录保留在工作目录，筛选结果单独保存。Server未找到CCollisionProperty vtable符号不等于没有实现；不据此猜布局。

额外已观察但尚未接入的边界：client实体slot3 RVA194d0返回this+21c，client CCollisionProperty表56630c的已查getter见原始client-collision记录；server玩家表slot3 RVA2bff0返回this+180。两域嵌入布局不同。后续优先复用engine已证GetCollideable与实际调用分派，不为实现同步借用而遍历整个实体类。未查的方法不能仅按源码行序调用。

## 离线检查与产物

- 原生包装 **14组** ABI/线程/回调/重入/输入与输出守卫/异常测试通过，保留缺模块RED、首轮13组GREEN和最终14组GREEN。测试使用受控x86函数，不伪称游戏内动态查询成功。
- 身份解析 **21组** 通过：旧5组、client8组、server8组。新增两域API均先记录缺API的RED；覆盖全serial、零handle、最后一槽、server-only index、删除、错误域getter/列表、不可读内存、serial/全局列表/vtable在读期间变化与缺失→出现。
- Debug x86 **0错误/0警告**；包装独立测试原有C4324对齐提示保留。旧值服务19组和接线9组证据保留，没有因此宣称新Backend通过。
- 最终离线构建 **pe-6B1C0FD1**，SHA `3e4f029b037f997fb3b6da727bbb0b88e0bd8cc332c9084f30867d5ed4539eaf`。封存目录 `.superpowers/artifacts/task5-dynamic-native/pe-6B1C0FD1/`；中间构建pe-6B1C097F、pe-6B1C0C84保留。
- 游戏安装仍为 **pe-6B1B8CFE**，SHA `37befde5a9adb7f118aa871e4e0623fef88a828b7cbbd3ccf863497ad430c055`。没有部署、启动、注入、commit/push或新游戏请求。

## 后续实施边界

下一单元是实际调用期 Backend：从原filter还有效的 EngineTrace 作用域借用完整ray/type/mask，连接现有静态Owner和两域实体表；枚举、过滤、clip前后核对完整身份及Source/Ticket。FilterProps必须重新取得同图静态prop身份，不能保留旧采集地址。Position外层返回后，其内部临时filter已解锁，不能复用。

本地clip保留宿主分派；远端按实际solid/flags/model分类。普通感染者MOVETYPE_CUSTOM但使用SOLID_BBOX，不能因无刚体排除。远端普通BBox采用已证CenterBox保持八角，使用原完整hull；custom/hitbox、root-aligned、brush/VPhysics各需真实适配或明确不可用。客户端远端实体数据完整性必须另证，不以服务端结果冒充客户端列表。服务端物理响应、C04、正式参与与唯一跨面提交随后独立闭合。

需要运行证据时再给出有明确判别问题的候选；当前无需重采旧Tube/A/B或启动游戏。

[机器核验记录](evidence/task5-dynamic-native-2026-12-11/verification.json)：502个源码文件封存，475条既有产物/证据记录哈希保持；新增67份原始/恢复记录包含62项观察、3项保留错误和2项筛选记录。首轮封存脚本因测试日志文字匹配错误停止，修正匹配后通过；未重写原测试输出或重跑已通过的检查来掩盖失败。
