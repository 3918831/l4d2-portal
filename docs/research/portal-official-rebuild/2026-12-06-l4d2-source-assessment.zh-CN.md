# L4D 源码镜像核实及对 Portal 复刻的影响

调研日期：2026-12-06（Asia/Hong_Kong）。工作分支：`codex/portal-official-mechanism`。

**结论：这是一项足以改变研究效率和接入顺序的重要利好。当前证据支持把它作为高价值的 L4D 系列实现参考；不支持把它认证为 Valve 官方发布、当前零售版本的精确源码，或已经能够完整构建的 Portal/L4D2 工程。**

现有“保留原 BSP、建立参与者局部碰撞环境、协调 movement 与物理代理、再处理提交和视觉连续性”的方向得到加强。需要重做的是源码对照、版本映射和任务排序；没有证据要求推翻已经积累的官方机制、C02/C03 探针和 signed fall 连续性成果。

## 1. 调研范围与证据规则

本轮核查仓库来源和构建入口，追踪与本项目直接相关的引擎碰撞、移动、物理过滤、预测、插值、PVS、Portal 模拟与渲染实现，并与既有研究及冻结二进制证据对照。这是针对 Portal 目标的系统调查，**不是对全部源码的逐行审计、完整构建验证或新游戏测试**。

路径缩写：

- `R/`：仓库根下 `Reference Code/left4dead2_src/src/`，固定提交 `c6e36f88f0ce10ee115451060d56d3efe0b46c82`。
- `P/`：既有 `Reference Code/portal-sdk-2013/src/game/` 工作文件。该参考树含本地移植历史，不能把它与原版零售 Portal 等同。
- `M/`：本项目 `src/`。

证据分为四层：

| 层级 | 本轮能够据此说什么 | 不能据此说什么 |
| --- | --- | --- |
| 仓库与发布者信息 | 地址、提交、文件和发布者自述是什么 | 泄漏来源经 Valve 认证、版权授权或源码未经所有历史修改 |
| 源码实现 | 某条语义、调用链或编译分支确实存在 | 对应代码必然编进当前游戏、ABI 与当前 DLL 一致 |
| 冻结二进制证据 | 某个固定 SHA-256 模块的具体行为已有 REA 支持 | 整个源码树与零售版逐字节/逐行为等价 |
| 游戏运行证据 | 已有指定场景和版本中的实际观察 | 新查询接管、玩家代理或新渲染方案已经验收 |

本轮复用既有 REA/Ghidra Evidence，没有另写反汇编器或二进制解析工具，也没有重新运行完整 native 分析。重新计算了冻结 `engine.dll` 的 SHA-256，仍为 `677bbdc3430879a3c2bf25bd3a181791f2286e540260c946425746456cd3ce2f`。本会话没有可用的 codebase-memory-mcp 工具，源码发现使用 `rg` 和定向阅读。

分项证据报告：

- [来源、年代、目录与构建完整性](evidence/2026-12-06-source-provenance.zh-CN.md)
- [移动、物理代理、过滤与 signed fall](evidence/2026-12-06-source-physics.zh-CN.md)
- [渲染、预测、插值、PVS 与 viewmodel](evidence/2026-12-06-source-render-prediction.zh-CN.md)

## 2. 来源核实：哪些属实，哪些还不能认证

### 2.1 已核实的事实

1. 本地 `origin` 与用户提供的 [dreadcraftteam/left4dead2_src](https://github.com/dreadcraftteam/left4dead2_src) 一致。本次核查时上游 `main` 与本地 HEAD 均为上述 `c6e36f88…`；本地该参考仓库干净。
2. 仓库 README 自称为 2026 年 12 月泄漏的 L4D engine branch。Git 历史只有 2026-12-05/06 的三个社区导入/整理提交，**导入日期不能用于推定代码开发日期**。
3. 父仓库跟踪 12,363 个路径；`src/engine/` 有 629 个跟踪文件，`src/game/{client,server,shared}/portal/` 共 118 个。它包含实际函数实现，远超过一套接口头文件或普通游戏插件 SDK。
4. 存在真正的 `TERROR`/`LEFT4DEAD2` 游戏目标和实现，同时保留 Portal、其他 Source 游戏及实验分支代码。应按 VPC 目标、宏和调用者判断用途，不能用“存在某目录”代替构建可达性。
5. L4D2 部分有 EMS/Holdout 和 scripted-mode Workshop 等实现，可与 Valve 的 [2013 年官方更新公告](https://store.steampowered.com/oldnews/10995) 对照。它至少覆盖这一功能世代的开发工作；这不是精确源码日期，也不能证明随后全部零售更新都包含在内。

### 2.2 工程真实性的判断

最有分量的证据是独立语义对照，而不是 README、版权头或星数：

| 新源码事实 | 既有冻结引擎证据 | 对判断的帮助 |
| --- | --- | --- |
| `R/engine/cmodel.cpp:1121` 的一般 brush hull 裁切；`:1202–1216` 的进入/离开偏移；`:1270–1281` 的严格接受和元数据写回 | `engine.dll` VA `0x1014d8e0`，REA `ev_eba199c0dd3a857890187d5f5694e0bdfcbd93e6b8e9fefcae29ce84cbbcfe2a` | 算法结构和关键判据与本项目目标模块相合 |
| `R/public/coordsize.h:35` 的 `DIST_EPSILON=0.03125` | 同一 native 函数及此前常量证据 | 不再仅借其他游戏分支解释临界碰撞 |
| `R/engine/enginetrace.cpp:1661–1690`：列表范围不足则转完整 TraceRay；world 后以 fraction==0 或 world-only 提前返回 | VA `0x1017a240`，REA `ev_162c931c839ca66bffa623889f286966b7dde01e9fbd8ba2f7976d9769a25f5a` | 与此前 slot8 的分流证据吻合 |
| `R/engine/enginetrace.cpp:2363–2372`：完整 world 查询以 startsolid 提前返回 | VA `0x10179760`，REA `ev_bd6cdf1a15b9cac6ee83c35013d93fdabdb5a844c1bbdc4de0546e514ec7ebce` | 源码保留了已在目标二进制发现的两条路径差异 |
| `R/public/cmodel.h:61–69`：Ray 含 world-axis transform 指针 | 现有 Ray80 适配及 C02/C03 证据 | 比直接沿用不含该指针的旧参考声明更接近当前适配需求 |

以上 native 对照复用了[冻结引擎报告](c02-frozen-engine-rea.zh-CN.md)及其 [REA Evidence 索引](evidence/c02-offline-2026-10-24/rea-evidence-index.json)，本轮重新阅读了相关原始 dossier。Ghidra 的参数恢复、未解间接调用和 seed 来源限制继续适用；没有据此宣称获得原始 PDB 或完整函数签名。

因此，合理判断是：**它是具有很强 L4D 系列实现特征、并在本项目关键路径上与零售二进制相互印证的源码镜像。** 尚无 Valve 对此仓库来源及版本的认证，不能把“工程上可信的实现参考”写成“官方确认的完整当前源码”。

### 2.3 完整性与可构建性

- `src/lib` 是独立 gitlink，固定 `3bd99127aac44bdfc7ad235840b7a8f47c285880`。本地未初始化、目录为空；库仓库提交树中有 Git LFS 指针，实际 LFS 对象未下载核验。父仓库 clone 成功不等于已得到全部链接依赖。
- `R/vpc_scripts/projects.vgc` 引用物理后端工程，但父仓库没有 `src/vphysics/`、`src/ivp/` 的实现树。可读的 `public/vphysics*.h` 与 `game/*/physics.cpp` 是接口、宿主和调用方，不等于 VPhysics 后端实现。
- `PORTAL`/`PORTAL2` 目标在顶层 `projects.vgc` 的客户端、服务端入口中被注释，相关文件虽然有真实实现，但不能自动认定是该快照维护完好的默认构建目标。
- 一个可复查的不兼容例子：`R/public/vphysics_interface.h:540` 和 L4D 宿主采用六参数 `ShouldCollide`，`R/game/server/portal/portal_physics_collisionevent.cpp:17,162` 仍声明/转发旧四参数版本。直接搬 Portal 子类会遇到接口适配问题。
- `R/engine/sys_dll2.cpp` 的默认版本字符串只是缺配置时的回退；实际版本需要 `steam.inf` 等输入，不能用回退值认证这份树的零售版本。

本轮没有执行仓库构建脚本、补齐库或尝试生成替换游戏模块。结论是**完整构建与运行未证明，已经存在明确依赖缺口和旧分支不一致**，而不是“所有目标都一定无法编译”。

## 3. 最大收益之一：碰撞不再只有接口，能够追到结果来源

### 3.1 原几何获取与完整环境

新源码使 C01 的下一步有了具体路径：

- `R/engine/enginetrace.cpp:569–632` 展示 brush 候选枚举、去重、contents 过滤和 box/general brush 分流。
- `:755–804` 展示 `GetBrushInfo` 如何恢复 box 的六面、读取一般 brush 平面和 contents；返回类型确为 `bool`。它与我们已经修正的 `AL` 返回解读一致。本项目 SDK 仍有较宽泛声明时，应继续使用已验证 adapter，不能批量换头文件。
- `R/engine/staticpropmgr.cpp:1986–2021` 展示 static prop 全量/AABB 集合来源；`R/engine/enginetrace.cpp:904–1042` 展示模型、原生碰撞体和实验 Physics2 分支。
- `R/engine/enginetrace.cpp:643–752` 给出 displacement 三角形收集和 polysoup→collide 的实际实现，明确不作精确 AABB 裁剪，并有三角形数量及索引边界。

**相对现有 Portal SDK 工作树，还有真正的实现增量：**新 `portalsimulation.cpp:1695–1703` 创建 displacement 碰撞体，`:1246–1253` 创建其静态物理对象，`:1489–1492` 与 `:1867–1870` 分别释放对象和模型；`portal_util_shared.cpp:614–620,939–984` 将其纳入部分本地/远端查询。旧 `P/shared/portal/` 中只查到相关开关和注释，没有这套结构与接线。

这让“brush-only 扩展到位移面和 static props”有了可追踪样板。不过，新 helper 只收录至少一个顶点在盒内的三角形，且存在模型大小限制；不能把它等同完整几何裁剪器或宣称任何地形均已覆盖。实际模型身份、材质、当前 DLL ABI、换图失效和生成失败仍须验证。

### 3.2 查询语义和元数据

对 C02 最有价值的不是多一个 `TraceBox` 声明，而是这些层次能够连接起来：

```text
GameMovement 的 BBox / Ground / Position / 辅助 hull
  → 普通 TraceRay 或 TraceRayAgainstLeafAndEntityList
    → world BSP / displacement
    → static props / 实体过滤
    → ClipRayToCollideable 的实际 solid 分派
    → trace 合并、fraction 重标定、surface 与 entity 恢复
  → movement 对结果的判定
```

`R/engine/enginetrace.cpp:1383` 的合并规则包含 startsolid/allsolid 和 fractionleftsolid；`:1703–1788` 展示 world 命中后怎样缩短实体射线、合并结果再还原比例，hull 又怎样处理 fractionleftsolid。`R/engine/cmodel.cpp:2148–2228` 则把列表候选顺序、静止测试、brush 和 displacement 的不同路径连起来。

这些源码可以减少此前对 contents、plane.dist、surface、实体 handle、边界 epsilon 和候选顺序的猜测。**仍不意味着应该把局部 native trace 强行修成与原 BSP 每字节相同，也不允许直接清掉 allsolid。**正式 Portal 查询需要遵守组合查询及外层消费者合同。

### 3.3 准备失败仍然没有被“源码出现”解决

最新 [C02 准备诊断候选](c02-preparation-diagnostics.zh-CN.md) 的真实 native 构建故障仍缺精确失败输入和阶段。新 `portalsimulation.cpp:2667–2714` 展示 polyhedron→convex→collide 的调用和所有权约定，但缺失的 VPhysics 后端不能解释所有内部失败。

因此应保留构建前输入封存、firstFailure/cleanup 分离和 poisoned 拒绝。参考代码中的 assert 或跳过失败凸体不能成为我们的成功判据；缺一块碰撞几何时静默继续会改变门洞约束。不得仅凭新源码解除重启要求或宣布根因修复。

## 4. C03/C04：能明确两套系统如何协同，但不能跳过物理验收

详见[移动与物理报告](evidence/2026-12-06-source-physics.zh-CN.md)。关键增量如下。

### 4.1 保留 L4D 移动，只改门环境中的查询语义

新树同时给出 L4D 的 shared GameMovement、CS/Terror 继承层以及 Portal 的对应覆盖。可据此追踪列表范围建立、BBox、Position、四象限 Ground、step、stuck 和辅助 hull，而不必假设所有查询都经过同一个 Hook。

更具体地，`R/game/shared/terror/terrorgamemovement.cpp:1133` 的正常步行进入 `UpdatePosition`，`:2610–2646` 比较平移和上阶方案，`:2674–2704` 再分派辅助 hull。这些路径可绕过普通 BBox，为其中一类辅助查询提供了可核对的源码调用者；旧日志的逐事件归属仍应以已有 caller 和作用域证据为准。有效的普通 BBox/辅助 hull 实现位于 `R/game/shared/gamemovement.h:314–346`；cpp 中同名短版在 `#if 0` 内，不能混作当前实现。

`R/game/shared/gamemovement.cpp:894–905` 也直接印证 Position 返回读取 contents、再次获取的 mask 和实体 handle，不以 startsolid 为返回条件。Ground helper `:4295–4372` 的第三象限固定用 0.7，另外三象限用传入阈值，并有 fraction/endpos 恢复规则。后者可以指导有区分力的离线用例，冻结版本是否保留该特殊常量仍待核对。

Portal shared movement 与既有参考是同系代码；它没有推翻此前“BBox 不是全部接入面”的结论。尤其 `portal_gamemovement.cpp:701–713` 的后置 `TraceEntity` 仍在，不能让五组静态模型射线替代完整实体查询。

普通 L4D2 的加速度、蹲伏、梯子、感染者特殊状态等仍应由原有 movement 负责。整类替换为 PortalGameMovement 会扩大行为变化范围。

### 4.2 两个未知参数终于有了明确源码候选

旧 [C04 记录](c04-readonly-probe.zh-CN.md#L22) 已证明 solver 实际收六参数，以及最后两参数来自每侧物体的虚函数返回；当时保留语义未知。

新证据为：

- `R/public/vphysics_interface.h:523–540` 定义 `PhysicsCollisionRulesCache_t` 和六参数 `IPhysicsCollisionSolver::ShouldCollide`。
- cache 包含 model index、physics solid mask、collision group 等字段。
- `R/game/server/physics.cpp:805–811` 实际获取两侧 `GetCollisionRulesCache()`，再调用六参数 solver。

这把“两个不具名原值”推进为**有声明、取值方和消费方支撑的每对象碰撞规则缓存引用候选**。不是首次发现六参数，也不是已经核准零售版 cache 结构布局；后续只需围绕已知 getter、字段消费和刷新路径定向做 REA 对照。

两域不能混读：源码默认 server solver 主要从实时实体/物理对象读规则，client `R/game/client/physics.cpp:388–452` 则直接使用 cache 字段；缓存更新和已有接触刷新也不是同一动作。

### 4.3 玩家代理链及默认无代理的解释更清楚

Terror 的代理初始化开关、PostThinkVPhysics、controller target、站立/蹲伏对象、shadow 反馈与销毁路径均可追踪。这能解释既有 `sv_turbophysics=1 / sv_turbophysics_shadow=0`、有效空 controller 和无 shadow 回调的观察，避免继续把“没有回调”误认为 Hook 必然错误。

源码还提供了具体时序：`R/game/server/player.cpp:3508–3533` 在每次 `PlayerRunCommand` 返回后，仅当 `m_pPhysicsController` 非空时提交物理目标；`:4827–4914` 的目标速度不总等于玩家绝对速度。初始化开关没有由此可推定的即时重建回调。模型缓存、controller、站/蹲对象和 active 别名有不同的所有权与销毁职责。后续候选必须以这些调用边界组织观察。

但现有空代理基线没有证明代理启用后的行为。后续设计必须明确是否以及何时需要玩家代理，并分别证明原墙过滤、局部替代几何、接触刷新、目标更新和反馈不会互相抵消。**C02 自有模型 create/destroy 平衡仍然不能关闭 C04。**

## 5. C06：对既有 signed fall 根因的源码交叉印证

这部分是当前收益最直接的证据之一：

- `R/game/server/player.cpp:3953–3961`：服务端 PreThink 的 signed `-velocity.z` 刷新块被 TERROR 注释掉。
- `R/game/client/c_baseplayer.cpp:1970–1992`：客户端同阶段仍有该写入。
- `R/game/shared/gamemovement.cpp:5321–5333`：空中 WALK 情形在已有正值时保留最大 fall 值，否则写入负 z 速度。
- `R/game/server/terror/terrorplayer.cpp:7926–7931`：Terror PreThink 实际进入 BaseClass；不能将问题简化成服务端不调用 PreThink。
- `R/game/client/prediction.cpp:1571–1594`：预测实体字段误差可能导致所有 predictables 的 latch 被重置；不要求 origin 本身先报告误差。

这与我们已经取得的“signed fall 阶段不对称→预测纠错→位置历史被重置→持续粘滞”实测因果链相互印证，提升了机制解释的可信度。它**不是本轮新修复**，也不应覆盖第 27—29 轮的真实 A/B 与回归证据。

接入新碰撞路径时，应按新源码逐阶段明确状态写入责任，保留正常原生预测纠错，复用 [signed fall 技术资产](../../portal-signed-fall-continuity-technical-asset.zh-CN.md)。不要通过禁用 ResetLatched 掩盖上游不一致，也不能照搬 Portal 专属的历史变换就假定 L4D 插值对象布局一致。

## 6. C05/C07：出口实体、可见性、身体和武器有了更完整的参照

### 6.1 出口感染者与 prop 阻挡

`R/engine/enginetrace.cpp:1201–1295` 展示从 collideable 到 custom、VPhysics、BSP、OBB、hitbox、BBox 的实际分派和元数据回填。结合实体的碰撞组和过滤规则，可更准确设计出口实体适配；NPC 不能仅按是否拥有 VPhysics 刚体枚举。

但新 Portal `portal_util_shared.cpp:1078–1106` 仍在服务端条件块中，从 linked simulator 的 owned moveables 获取远端对象。**它不自动覆盖所有应阻挡玩家的 L4D2 出口感染者，也不提供完整的客户端对等实现。**远端查询资格与实体自身传送资格继续分开；首版可以不传送感染者，仍必须正确受其阻挡。

另外，`:396–398,811,1137–1148` 仍保留 ray-only 限制和 AABB extents 旋转问题。这是新参考也未自动消除的任意朝向风险。使用完整 hull、变换被测几何/实体的候选方向仍需实际验证。

### 6.2 可见性必须同时考虑客户端和服务端

渲染报告追到了真实 Portal 递归门景、视点、裁剪和 ghost 实现。新收益是可以继续追进引擎端，明确哪些操作改变 world lists、可见 leaf、clip plane、渲染目标和绘制状态，而不是只看到游戏侧调用。

`R/game/server/portal/portal_player.cpp:2152–2256` 另有服务端 PVS 扩展，检查门的可见性/区域连通，并加入出口采样点或变换后的眼位。它与客户端 ViewSetupVisEx、forced leaf 是两条链：**客户端有门景并不证明出口动态实体已经被服务端发送。**即使当前产品先面向本地单人，数据可得性和绘制可见性也应分开验收。

### 6.3 身体副本和手持武器需要真实消费路径

Portal 的 ghost、骨骼、附件、裁剪、实体传送通知、眼位历史和 viewmodel 给出了实现参照；仍要确认 L4D2 renderer 真正消费了哪些接口。分项研究发现，`GetRenderClipPlane` 的声明/getter 不能单独证明原生模型裁剪已经接通，相关批绘路径和实际 draw 调用必须一并验证。

另一个防止误移植的例子：`R/game/shared/predicted_viewmodel.cpp:54–90` 的一段 sway 逻辑受 `!TERROR` 限制，而 L4D2 的 CTerrorViewModel 走自己的继承路径。Portal 的 `m_vecLastFacing` 重定向不能不经核对就用作 L4D2 修复。

## 7. 对 C01—C08 的净影响

以下“收益”是本轮研究判断，不是验收状态提升。

| 能力 | 新获得的帮助 | 仍须关闭的关口 |
| --- | --- | --- |
| C01 原几何 | brush、static prop、displacement 的实现与调用链；较旧参考更多 displacement 接线 | 实际地图覆盖、材质、当前 ABI、失败和缓存失效 |
| C02 碰撞模型/查询 | BSP 裁切、列表顺序、实体分派、完整 trace 消费可对照 | native 准备失败；支撑/重叠/远端最终获选阳性；正式替换 |
| C03 movement | 双域 shared 及 CS/Terror 入口关系和辅助路径更明确 | 替代查询完整覆盖、重放一致性和普通移动不回归 |
| C04 代理/过滤 | 六参数 cache 语义候选、开关、游戏侧 controller 调用、shadow 回写与玩家对象建销 | 物理后端仍缺源码；代理启用后参与者过滤、接触刷新、物理步反馈和销毁 |
| C05 远端实体 | ICollideable 分派、游戏过滤与变换查询样板 | 感染者/prop 的集合、客户端一致性、响应归属与句柄失效 |
| C06 提交/连续性 | signed fall 根因源码解释、预测重置和 Portal 专属历史处理 | 新路径写入时序、任意朝向及 eye/viewmodel 实机回归 |
| C07 身体/武器 | ghost、附件、裁剪、PVS 和 renderer 内部参考 | L4D2 实际裁剪消费、手持武器双侧表示和资源寿命 |
| C08 生命周期 | 物理帧、延迟操作、清理顺序的源码 | 新环境释放、关门/换图/死亡/重生、Hook 安全解绑 |

最新实际状态仍以 [阶段结论](phase-conclusion.zh-CN.md) 与 [能力矩阵](l4d2-capability-matrix.zh-CN.md) 为准。本轮没有改写这两份状态表。

## 8. 应怎样重新讨论实现路线

### 8.1 推荐：零售版适配主线改为源码指导

建议继续以当前 DLL 和冻结 L4D2 为交付对象，保持 `codex/portal-official-mechanism`，把新树作为首选语义参考：

```text
Portal 机制 + L4D2 实现源码
        ↓ 确定职责、状态和调用时机
现有已验证 adapter + 定向 REA 版本对照
        ↓ 仅把已证明能力接入产品
离线反例/双域只读对照
        ↓
单参与者真实替代、物理反馈和连续性验收
```

这条路能够马上利用源码收益，也能保留现有 launcher、renderer、探针、实验输入和回归资产。它降低的是信息不确定性和搜索成本；尚无依据给出整体工期缩短百分比。

应继续保留旧 BSP 分支作为历史可运行对照；原 BSP mutation 不重新成为官方路径的依赖。

### 8.2 可另行讨论：源码构建实验支线

如果目标未来改为拥有自建 client/server，甚至整套引擎，则源码构建值得做一项独立的可行性实验。先查清 gitlink/LFS、目标图、缺失工程与实际链接依赖，再证明一个最小目标可构建、加载并匹配资源/协议。

这条路线增加了编译可控性，同时引入工具链、缺失的 VPhysics 后端源码、待核实的链接库、旧 Portal 分支修补、游戏资源和二进制兼容工作。**本轮证据不足以建议立即把“当前零售版 mod”换成“自建整个游戏/引擎”。**能生成一个 DLL 也不等于可以安全替换零售模块。

### 8.3 建议下一轮验证顺序

这是一份供路线讨论使用的研究建议，不是已批准的实现设计或排期。

1. **建立源码—目标 DLL 对照清单。** 固定新仓库提交和四模块身份，记录符号、条件编译、调用者、现有 ABI 证据与差异。优先复用已验证入口，避免重新扫描已知内容。
2. **优先收敛两项阻塞。** 一项是 C02 native 准备失败的精确输入/所有权；另一项是 C04 cache、玩家代理开关和反馈。源码可以指导诊断，但不能补造缺失的历史故障快照。
3. **把静态几何和外层消费者一起补完整。** 含 displacement/static props、Ground 支撑、Position 重叠、真实出口获选、ownership/readiness 和后置 TraceEntity。已有清空路径证据无需从零重跑。
4. **锁定参与者局部环境的正式职责。** 查询环境、物理环境、唯一归属、跨面提交和双端状态更新要共同定义；先做一个可在门中停住、后退、被出口障碍挡住且不被下一物理步拉回的闭环。
5. **在该闭环上接连续性和完整显示。** 复用 signed fall/eye/回正资产，再补服务端 PVS、身体及手持武器双侧裁剪、viewmodel 和生命周期验收。

下一次方案讨论最值得先决定的是产品边界：继续面向现有零售版的内部 mod，还是要开一条自建源码版本的实验路线。按当前仓库目标和证据，我推荐前者作为主线。

## 9. 本轮交付与未执行事项

- 新增本报告及三个分项证据报告；保留源码路径、行号、提交身份、既有 REA 引用和具体未知项。
- 未改产品 C++、旧规格、能力验收状态或用户已有未提交资产；未切换分支、部署、注入或启动游戏。
- 未初始化源码库子模块、获取 LFS 对象、执行上游构建脚本，故不声称该源码构建通过。
- 本轮不请求用户重复游戏测试。需要运行验证时，应在具体候选、输入和预期观察明确后，再给出按“开始／动作／停止”分开的步骤。

研究问题的完成情况：来源与本地身份已核查；关键源码存在性和 Portal 价值已系统分析；精确零售版本对应、完整构建和新运行行为仍未证明，并已分别列出所需证据。新源码足以支持下一轮重新设计接入边界与安排任务，不能替代这些验证。
