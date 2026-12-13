# Portal Task 5　查询接入基础与离线研究历史

> **2026-12-13 已停止按此表排程。** 后续执行[总计划 Task 5](2026-12-06-portal-source-guided-rebuild.zh-CN.md#task5)。以下勾选、待办、构建和“下一步”均为当时记录，不要求继续逐项完成。原始观测、独立测试和结论保留供具体问题查阅。旧动态采集入口已移除，旧日志仍可离线解析。

**Goal:** 建立可离线验证的玩家/命令身份与同步查询借用边界，让 Task 4 的静态查询能够供后续真实 movement 接入使用，而不误替换旁人、旧门版本或预测重放中的其他调用。

**Architecture:** 新增独立的 `PortalParticipant` 值状态模块，管理门版本、完整实体 handle、执行身份和栈式命令作用域；`PortalParticipantQuery` 将有效作用域同步连接到既有 owner 和 Ground/Position 值消费者。复用模型 owner 的线程、poison、失效与释放规则，不建立第二套 native 所有权，不从有限 probe 的 active/count 推导产品状态。本单元不接入游戏 Hook、不发布 native trace、不提交玩家状态；下一接入单元必须另行通过动态阻挡与 C04 等产品门槛。

**Tech Stack:** C++17、Visual Studio 2022/v142、Windows SDK 10.0.26100.0、Debug x86；现有 standalone C++ tests 与 Python 回归入口。

**Spec:** [不变的 R01–R12 范围](../specs/2026-10-10-portal-official-mechanism-scope.zh-CN.md)、[总计划 Task 5](2026-12-06-portal-source-guided-rebuild.zh-CN.md)、[实现合同 §5–6](../../research/portal-official-rebuild/source-guided-contracts.zh-CN.md)。最近证据与 Task 4 边界：[蓝门 A/B 分析](../../research/portal-official-rebuild/task4-shared-render-ab-analysis.zh-CN.md)。本计划细化 Task 5 的首个离线单元，不替代总计划其余任务。

## Global Constraints

- 首版面向单人 local listen server 的本地幸存者玩家，不实现远程服务器或多人同步。
- 保留 L4D2 原有移动速度、地面与空中加速度、摩擦、重力、跳跃及普通运动特征。
- 新穿越路径不修改原 BSP brush contents，不以 whole-brush 清空、持续 noclip 或直接清空命中结果作为产品方案。
- 门支持贴合静态平面的任意空间朝向和角度，包括地面、墙面、天花板、斜面及门面内旋转。
- 主线必须支持出口侧静态几何与动态实体对玩家的正确阻挡；非玩家自身穿越延期不构成跳过阻挡的理由。
- 身体、手持武器、第一人称武器及穿越视角的正确呈现与连续性属于首版必需。
- 门的放置、替换、关闭、断链、重新配对和占用期间的生命周期属于首版必需。
- HDR、手电筒跨门照明和投掷物穿越均为非阻塞观察项。
- 测试者使用 god 1；特殊玩家状态和不规则放置首版只要求不崩溃，不保证穿越体验。
- 实现工作在新分支开展；保全当前已提交、未提交和必要的未跟踪资产，允许大幅重构 Portal 相关代码与接口。
- 工具链沿用 C++17、Visual Studio 2022、v142、Windows SDK 10.0.26100.0，主验证配置为 Debug x86。
- 当前分支 `codex/portal-source-guided-rebuild`；不重置或清理既有脏工作区。提交/推送沿用会话授权，不能把计划中的检查点自动当作新的提交要求。
- 参考 snapshot `c6e36f88f0ce10ee115451060d56d3efe0b46c82`。本单元只消费已验证接口的值合同；新 native ABI/layout 依赖先用已有证据及 REA 验证，不猜签名。
- 保留 C04、历史准备失败、全局 BSP 深体积语义边界。Task 4 实际游戏消费者项尚未关闭；当前无补充游戏采集要求。

## Review Focus

1. 同一实体索引换了 serial，或 map/pair A→B→A：旧票据不得恢复有效；Task 1 换代测试固定这一点。
2. 相同 command number 被预测重放、双域重复或嵌套：不得用全局 lastCommand 跳过，也不得将内层身份借给外层；Task 1 重放/嵌套测试覆盖。
3. filter/mask/handle 回调中门被撤销或 owner 退休：不发布已失效的结果，不重复释放；Task 2 回调失效测试覆盖。
4. 同线程无关 trace、列表来源不明、角色没有刚体：不得仅因“正在 movement”改写；Task 2 未匹配与 TraceEntity 拒绝测试覆盖，动态实体留待 C05 完整接入。
5. Ground 支撑提前退出、Position 第二 mask/零值有效 handle、保留完整 hull：Task 2 接线行为测试逐项断言，不只比较调用次数。

---

## 决定与证据

优先做命令身份/借用基础，再接真实消费者。直接把 probe 改成常驻控制器会混淆采集限额与产品寿命；直接在 EngineTrace 按线程全局切换则缺少玩家、调用者与重放身份。选定的模块保留现有 owner，并让请求逐次证明资格，便于后续两端实体和 native materialization 接入。

- L4D2 host 使用 `TERROR/CSTRIKE_DLL` 的 Terror→CS→Base 链，Portal movement 属于另一个 VPC 目标。复用[物理/移动源码映射](../../research/portal-official-rebuild/evidence/2026-12-06-source-physics.zh-CN.md)，不整体移植 PortalGameMovement。
- 两树 `game/shared/portal/portal_gamemovement.cpp::ProcessMovement` 按玩家 portal environment 设置查询作用域，命令结束清除；`TracePlayerBBox` 保留实际 hull/filter，静态结果后还可能走 `TraceEntity`。借鉴职责，不把全局 flag 直接照搬到双域宿主。
- 复用 [C02 外层消费者证据](../../research/portal-official-rebuild/c02-outer-consumers.zh-CN.md)、[能力矩阵](../../research/portal-official-rebuild/l4d2-capability-matrix.zh-CN.md)及现有 `PortalMovementProbePolicy::ContextGuard/Recorder` 的观察结果。`Recorder` 受采样容量和开关限制，不能作为产品资格来源。
- 现有 `PortalCollisionBridge` 有 `ClearTraceHit`/bypass 责任，不作为新模块父类或 fallback。新服务不执行 old bridge，也不修改其基线。

## 文件与责任

| 文件 | 责任 |
|---|---|
| 新增 `src/Portal/PortalParticipant.h/.cpp` | 完整身份、门绑定 revision、命令作用域与不可伪造的模块票据；只持有值。 |
| 新增 `src/Portal/PortalParticipantQuery.h/.cpp` | 同步资格检查、owner 静态查询、Ground/Position 值消费的接线；返回显式状态。 |
| 新增 `tests/PortalParticipantTests.cpp`、`tests/run_portal_participant_tests.cmd` | 生命周期、嵌套、重放与错线程行为。 |
| 新增 `tests/PortalParticipantQueryTests.cpp`、`tests/run_portal_participant_query_tests.cmd` | 假 native adapter 下的接线、参数保全、回调中失效及消费者结果。 |
| 修改 `src/l4d2_base.vcxproj`、`src/l4d2_base.vcxproj.filters` | 只登记上述生产文件。 |
| 更新 `docs/research/portal-official-rebuild/source-guided-contracts.zh-CN.md`、本计划 | 登记实际接口、验证和下一条尚未闭合的 native 依赖。 |

`PortalLocalEnvironment` / `PortalStaticQueryOwner` 已是模型所有者；`PortalQueryConsumers` 已实现值语义。本单元优先组合这些接口，不为新模块重构整套几何/owner。Hook、旧 BSP/相机写入器和 `PortalProductionProbe` 不在本单元修改范围。

### Task 1：有版本和执行身份的命令作用域

**Files:** 新增 Participant 两个文件及对应 test/cmd，登记两个 project 文件。

**Interfaces:** 在 `PortalParticipant` 命名空间中定义下列值及接口；引用 `PortalStaticMetadata::Domain` 和 `PortalLocalEnvironment::Version`，不依赖游戏实体类。

- `Key { uint64_t map; uint32_t entityHandle; Domain domain; }`：handle 保存完整 packed handle/serial，默认 `UINT32_MAX` 无效；不按猜测位宽拆解。
- `Execution { uint64_t invocation; int32_t commandNumber; uint32_t predictionPass; }`：invocation 是每次调用的非零唯一身份。command number 不作单调条件；同号 replay 用新 invocation，双域仍分别记录。
- `Binding { Version version; unsigned entrySide; }`：map/pair 非零，entrySide 仅 0/1；它引用 Task 4 不可变几何版本，不保存模型指针。选中哪一端及是否参与由后续已核验生产者提供，本单元不凭孔径 Fits 激活玩家运动。
- `Ticket`：默认无效、字段由模块私有生成；仅保存值，无 native 指针，不承担模型 pinning。
- `Gate::Bind(const Binding&) -> bool`、`Gate::Revoke() -> void`、`Gate::Current(const Ticket&, const Key&, const Execution&, const Binding&) const -> bool`。
- `CommandScope(Gate&, const Key&, const Execution&)`、`~CommandScope()`、`Get() const -> Ticket`；不可复制或移动。仅 constructing thread 可修改 Gate；wrong-thread 产生无效票据且不改 owner 状态。

Gate 只接受当前绑定 map 的有效 key 和 invocation；每次 Bind/Revoke 改变内部 revision，即使 A→B→A 值相等，旧票据也不能再用。嵌套 scope 期间遮蔽外层；无效子作用域也不能借用父身份；正常退出恢复外层，发生 Bind/Revoke 后则不得恢复旧外层。Ticket 到期只撤销资格，不销毁任何模型。

- [x] **Step 1: 写失败行为用例。** `valid_scope_and_return` 断言 scope 内 Current=true、退出后=false；`full_handle_and_domains` 对不同 serial 和 Server/Client 断言 false；`binding_aba_and_revoke` 断言重新绑定后旧票据永久 false；`nested_invalid_scope` 断言内层错误身份时外层也不可用、未换代时退出恢复；`replay_is_new_execution` 断言同号新 invocation 可独立查询且旧票据不能混用；`wrong_thread` 断言不改变 owner 状态。
- [x] **Step 2: 运行并保存 RED。** `cmd /c tests\run_portal_participant_tests.cmd`；预期缺少上述实现或对应断言失败，不能因工具链缺失冒称有效 RED。
- [x] **Step 3: 实现 Gate/CommandScope。** 使用单线程所有权及单调内部 ticket/revision 标识；溢出拒绝发新票据，不能回绕重用。没有全局“正在移动”布尔量、实体地址缓存、玩家写入或原生调用。
- [x] **Step 4: 运行并保存 GREEN。** 同一命令通过所有上述行为组，另保留“重复 command number、负数/回绕后的 command number 不等于重复 invocation”的断言。
- [x] **Step 5: 登记完成边界。** project 文件仅加入新模块；记录“值身份有效不代表 C04/C05/消费者 ABI 可用”，不部署。

### Task 2：同步静态查询及 Ground/Position 值接线

**Files:** 新增 ParticipantQuery 两个文件及对应 test/cmd，登记 project 文件；按实际接口更新实现合同。

**Interfaces:** 在 `PortalParticipantQuery` 中别名 `P=PortalParticipant`、`S=PortalStaticQuery`、`C=PortalQueryConsumers`、`O=PortalStaticQueryOwner`。

- `Kind { Unknown, PlayerBBox, AuxiliaryHull, Ground, Position, Step, Stuck, ListRay, TraceEntity }`。
- `Call { P::Key player; P::Execution execution; Kind kind; unsigned entrySide; S::Request request; }`：request 保留原 ray/full hull/mask、domain、world binding 和版本；调用者类别来自后续已证作用域，不能由几何方向猜测。slot5/8 只是传输边界，不独立授予类别。
- `Static(P::Gate&, const P::Ticket&, const Call&, O::Owner&, const O::Callbacks&) -> S::Result`。
- `Ground(P::Gate&, const P::Ticket&, const Call&, O::Owner&, const O::Callbacks&, const C::GroundInput&) -> C::Result`。
- `Position(P::Gate&, const P::Ticket&, const Call&, O::Owner&, const O::Callbacks&, const C::Sweep&, const std::function<bool(S::Q::Word&)>& mask, const std::function<bool(S::Q::Word, S::Q::Word&)>& handle) -> C::Result`。

同步调用内建立现有 `C::Context`，不返回或保存捕获 owner/filter 的闭包；每次 query 前后及回调返回后重新检查 Gate/owner/version。`Ground/Position` 仅接受对应 Kind，并复用现有值算法。静态查询不把 `Unknown` 或 `TraceEntity` 当作可支持路径；后者要由后续完整动态实体服务承担。ListRay 必须带完整原 ray，按新 scene 的覆盖重新查询，不能复用入口 leaf list。

资格同时要求 ticket、显式 player/execution、entrySide、request map/pair、domain/world binding 一致；将 request.version 的两个值及 entrySide 构成 `P::Binding` 交给 Current 检查。当前 scene 的 0 端是本次入口，调用者必须按绑定入口选择对应 owner，**不能交换两端指针来伪造新 scene**。现有 Owner 不暴露入口身份，所以 owner 与入口的真实关联仍是外层生产服务的必验责任；本单元不得声称已经验证它，离线夹具分别构造两侧。过滤回调为当前调用同步借用，保留原 mask/filter 资格，不持久化 callback 捕获的原生地址。

失败返回显式 Unavailable/Stale；调用者原 trace 不属于本模块入参，因此不会被清空。成功最多是 `CompleteStatic` / `CompleteValue`，不是完整静态+动态 trace，也不是 movement replacement 授权。

- [x] **Step 1: 写接线 RED。** 用现有 owner 测试的可控 fake adapter 建最小两端有界 scene；`qualified_sweep` 验证进入 owner 的 80 字节 ray/full hull、mask 和过滤回调保持原值、remote 更早命中正确胜出；`ordinary_unmatched` 对旁人、不同 serial/domain/version/entrySide、Unknown/TraceEntity 断言零 native 调用与 Unavailable。
- [x] **Step 2: 写消费者/失效 RED。** `ground_early_support` 验证支撑足够后不继续象限查询且原要求字段恢复；`position_two_masks_zero_handle` 验证两次原 mask 和有效 handle=0；`callback_revoke` 在 prop filter、第二 mask、handle 解析中撤销 Gate，结果拒绝发布；`owner_retire_during_query` 断言 owner 自身退休机制结束后释放且不重复销毁；`expired_ticket` 断言 scope 退出后的同步调用无 native 操作。
- [x] **Step 3: 运行 RED。** `cmd /c tests\run_portal_participant_query_tests.cmd`；预期缺少接口或上述具体断言失败，保存输出。
- [x] **Step 4: 实现同步接线。** 使用 `Owner::Query(const S::Request&,const O::Callbacks&)` 与 `C::Ground/Position`；不复制其算法，不新增第二份模型 owner。不返回未经资格复检的结果，也不在 unavailable 时伪造 clear 或暗中调用旧 BSP bridge。
- [x] **Step 5: 运行 GREEN 和相关回归。** 依次执行下面命令；新行为全部通过，既有 owner/query/consumer 语义及 scope 观察器不回归。失败按具体原因修复，不靠扩大容差放行。

```powershell
cmd /c tests\run_portal_participant_tests.cmd
cmd /c tests\run_portal_participant_query_tests.cmd
cmd /c tests\run_portal_local_environment_tests.cmd
cmd /c tests\run_portal_static_query_tests.cmd
cmd /c tests\run_portal_query_consumers_tests.cmd
cmd /c tests\run_portal_movement_probe_tests.cmd
& 'D:\Program Files\Microsoft Visual Studio\2022\Community\MSBuild\Current\Bin\MSBuild.exe' 'src/l4d2_base.sln' /p:Configuration=Debug /p:Platform=x86
git diff --check
```

- [x] **Step 6: 记录交付与下一依赖。** 新增 `docs/research/portal-official-rebuild/task5-query-entry-progress.zh-CN.md`，列实际接口、RED/GREEN、原调用保留方式和下一接入的未证依赖；更新本计划及总计划，不自动部署或请求游戏测试。相邻 Python 捕获工具未改动时，不为本单元反复重放旧捕获。

## 当时的后续设想与测试范围

1. **真实生产者及 consumer materialization。** 从门管理/已校准 publication 与本域玩家完整 handle 生成绑定和作用域，按已有双域命令接缝接线；建立持续快照的准备/失效/退休，不能延长 probe 内临时 reader、模型或 filter 指针寿命。逐条审计 BBox、辅助 hull、Ground、Position、Step/Stuck、列表和 TraceEntity；world/material/handle 在本域重取。普通路径原调用只执行一次。尚不具备完整产品依赖时只做诊断，不返回替换 trace。
2. **两端动态阻挡与 C04。** 按 custom/VPhysics/BSP/OBB/hitbox/BBox 类型及原 mask/filter 处理，包含没有刚体的感染者、删除/索引复用和预测端远端数据不可得；有自然 controller 时验证过滤/接触/target/feedback，无 controller 时完成等效行为及下一物理步。不能因静态接口通过开启 movement。
3. **唯一跨面提交及有界运行候选。** 复用 fall/eye/命令读回资产，处理 replay 重建与同次提交唯一性，关闭同字段旧写入者。离线和 native 边界就绪后再提供候选 SHA、明确开始/操作/停止步骤；验证进入、停留、退回、完整穿越、出口障碍、下一物理步、非参与者对照及正常门前显示。控制台每条命令以 `;` 结尾；不再用菜单关闭同批截图判断正常画面。

这些是总计划 Task 5 的后续单元，不是本计划已经实现/验证的能力。R01/R02/R03/R04/R05/R09/R11/R12 在本单元获得身份和失效基础；其真实行为与 C04 继续开放。R06–R08 留在总计划 Task 5/6 的提交/显示闭环，完整生命周期在 Task 7，最终验收在 Task 8；O01–O03 不改变。

## 2026-12-11 执行记录

Task 1、2 的离线结果见[初始进度](../../research/portal-official-rebuild/task5-query-entry-progress.zh-CN.md)。


### Task 3　有界真实命令与消费者对照，已完成实采

**Files:** 新增 `PortalNativeEntityIdentity.h/.cpp`、`PortalParticipantProbe.h/.cpp`；在现有 `PortalMovementProbe::Scope` 接入独立观察器，沿用已证原调用封装；生产探针只提供成功收集后的不可变值输入。精确改动登记在进度文档。

**Interfaces:** 身份 reader 只消费冻结模块、slot2 叶函数及可读内存；观察器按真实双域命令、movement actor 与调用者类别建立新 Ticket。成功输入借用同时检查地图、门状态、发布身份和 poison；静态 owner 在相同线程准备、查询、退休。

- [x] 用 REA 完成实际实体 handle 边界；对读取失败、完整 serial、访问器不匹配和双读变化增加针对性测试，不猜客户端偏移。
- [x] 从已成功生产采集发布不可变值输入，门操作/采集重启/地图换代撤销；失败传播 restartRequired。此输入仅供有限候选，不宣称完成持续产品生产者。
- [x] 将实际命令与 BBox/列表、Ground、Position 原参数送入同步观察器；逐类别限额、超时自动保存、scope/版本失效拒绝。新增比较只读，原调用次数及返回值保持。
- [x] 聚焦新增资格、配额与失败边界测试并构建；保全旧包和日志后形成候选，核对安装 SHA，不代替用户启动游戏。
- [x] 仅在候选和待回答问题明确后，请用户近门自然移动/停留/蹲伏，提供开始、动作、停止；不用 noclip 代替真实移动请求，不重启旧广泛采集队列。

- [x] 用户完成候选实采后归档并审核双域/调用点覆盖、原结果不变和资源清理；148条有效且原缓冲区不变，两个域与三类入口均有记录。Position缺少正向重叠、三条Tube差异独立保留，不由CompleteValue替代产品验收。

运行说明与身份：[Task5 participant candidate](../../research/portal-official-rebuild/task5-participant-candidate.zh-CN.md)。本轮诊断固定使用 canonical world-and-props filter，原 filter/list 只在当前作用域记录，不保留回调供以后调用；正式 filter/dynamic 接入仍属于后续产品单元。

2026-12-11续记：[实采/卡顿分析](../../research/portal-official-rebuild/task5-participant-capture-analysis.zh-CN.md)保存完成结果和减负方案。减负版仅改变有限探针调度/计时，不修改查询语义或渲染预算；运行态性能仍未验收，本轮不要求重采。后续先离线调查橙门seq41/49/42，再接后续产品单元。

### Task 4：实采差异归因及独立输入发布寿命

沿用当前 inline/no-agent、原分支和全部 Global Constraints。本单元落实总计划的持续输入边界；自动静态收集、参与者选择、动态阻挡、native trace 回填及 C04 不由发布槽代替。

**设计决定：** 三条 Tube 差异先隔离回放，不以更大容差/删掉导向体改变产品。现有 `PortalProductionProbe::publishedInput` 指针相等及 `Current()` 仍混用了收集状态；提取 `PortalProductionInput` 值发布槽，用不可伪造的 collection Ticket 和 Lease 管理寿命，消费者每次借用核对真实地图/两门姿态/发布线程。采集开始、stop、门操作、换图与 native poison 继续撤销；不根据观察器 active/count 判定产品资格。不增加第二套原生模型所有权。

**Files / Interfaces:** 新增 `src/Portal/PortalProductionInput.h/.cpp`、`tests/PortalProductionInputTests.cpp`、对应 cmd；登记 project。`Context {Version version; string_view mapName; array<Frame,2> render; uint32_t thread;}` 借用同步观察，Begin 自行复制地图名，避免每次 Current 为地图名分配内存。`Store::Begin(Context)->Ticket` 先撤销旧 publication；`Publish(Ticket,const Input&)->bool` 深拷贝值并确认版本、双侧完整种类/校准/实际 render 匹配，过期 Ticket 无法提交；`Acquire()->Lease`、`Current(Lease,Context)->bool` 检查发布实例、revision 和实时上下文。`Revoke/Poison` 不销毁 lease 留存的值，永久撤销其使用资格；poison 不可由重开收集解除。该模块不认证每个几何内容或 ABI，几何仍由生产 Build/Owner 验证。

- [x] 实采回放：重建同一 post-bake 快照，124条静态值逐项对照采集结果；三条 Tube 做去除、间距、背离、静止及单独平移对照，保存原始失败和资源释放，区分实际原 trace 与人工对照。
- [x] 发布槽 RED：深拷贝/Lease 保留、地图/门姿态/线程不匹配、Begin A→B→A、过期收集提交、跨 Store/对象地址复用、未知校准/缺类、Poison 后 Begin/Publish、并发失效。复用正常双侧输入，不把空几何当完整世界证明。
- [x] 最小实现并 GREEN；旧输入可继续持有用于证据，但不能再次通过 Current。
- [x] 接入现有生产发布和 participant 借用：成功生产收集后提交 Ticket，真实门户/地图检查从 Lease 取上下文，不再依赖旧采集 calibration/active 状态。所有已存在撤销点保留；准备/持久化顺序、原运动及采样限额不变。
- [x] 运行发布槽、participant 身份/接线及受影响捕获分析测试，Debug x86 构建；记录实际交付边界。没有新的判别问题不部署或要求游戏重采。

Review Focus：发布前后换代、失败收集不能复活旧值、跨 Store/同地址重建、持有旧 shared_ptr 不等于资格、输入深拷贝后的外部修改、poison 跨地图保持。上下文的 pose 相等只是附加检查，不能代替每次真实门操作的 Revoke。

**完成边界：** [本单元记录](../../research/portal-official-rebuild/task5-tube-input-progress.zh-CN.md)。发布12组、身份8、接线9、分析器7及Debug x86通过；float校准回算先RED再按同一宿主float值修正。pe-6B1BF347离线封存未部署，本轮无需用户进游戏。总计划Task5继续未完成，下一接入点是持续收集/入口绑定和两端动态阻挡；纯值发布不能越过C04/native消费者门槛。

### Task 5：持续静态来源与真实入口绑定

本节仍是总计划 Task5 的子单元，inline 执行，不委派代理。源码依据：新树 `portalsimulation.cpp:229–290` 在移动/尺寸变化时清理后重建；旧树 `MoveTo:200` 同样按变化更新。两者是 Portal 机制参考，不能当成 L4D2 已有原生 simulator。实际读取继续使用 Task4 已证的 BSP、模型、挂载文件和 pose 边界。

设计：将现有生产读取及校准移到独立 `PortalProductionSource`，有限 `PortalProductionProbe` 只保留诊断命令入口。持续模式默认关闭，开启后按门/地图换代收集；两侧分帧完成、原生指针只在当前收集调用内使用，完整成功前不发布。没有变化时复用输入，失败不逐帧重试；停止、门变化、换图立即撤销。旧有限诊断仍可执行原对照，持续来源不运行那批额外查询。新 `PortalProductionJob` 把两侧收集、前后 context 检查、失败/poison 与发布连接起来，复用 Store 而不再拥有一套 native models。

入口环境用一个长期 `PortalStaticQueryOwner`。`PortalProductionEnvironment::Select` 只能从已验证 Lease 调用 `ProductionSnapshot::Build(input,entry)`，记录源版本、实际入口及模型发布版本；同一输入/入口复用，切换时先退休。模型发布序号独立单调递增，不能为重建同一门对而重置 owner。同步查询检查源 Lease、入口、发布身份和现有 Ticket；动态/C04 未齐备仍只返回静态值。持久化同时保存源版本与模型版本，防止把两种身份混为一谈。

- [x] Job 行为 RED/GREEN：两侧未全完成无发布、每步最多一侧、失效/失败后无旧输入、收集回调中的撤销/异常、poison 不可重启、Ready 不再收集。
- [x] 提取独立来源并接真实 frame/model/open/close/map 撤销；有限诊断复用来源，持续模式按变化调度并明确区分日志。
- [x] 入口环境 RED/GREEN：同入口复用、双向切换及 A→B→A、错误入口零 native 调用、源失效/持久化失败/回调退休/错误线程/native poison、不重建 owner 绕过单调版本。
- [x] 接入有界 participant 观察器，保留实际原参数、原结果、采样限额及先封存后 Build；更新分析器兼容独立源/模型版本。
- [x] 相关行为测试、旧日志兼容和 Debug x86 构建，保存新证据与旧包身份。本单元不自动开启 movement；运行态持续重建是否稳定仍需具体候选，不由离线通过代替。

Review Focus：收集之间不跨帧保留借用 native 对象、旧发布撤销而旧值可留作证据、同输入切换入口不能复用错误 scene、重入时先失效再释放、poison 跨门/地图保持；没有重开旧采集队列。

本子单元的代码/离线检查已完成，见[进度](../../research/portal-official-rebuild/task5-continuous-source-progress.zh-CN.md)。Job10、Environment14、分析器9、旧148条兼容及Debug x86通过；运行态连续重建/耗时与新entry-binding仍未验证，未部署或请求游戏。原Task5整体和动态/C04/提交门槛不由本子单元代替。

### Task 6：两端动态查询值服务（C05 接入前半段）

依据[动态边界证据](../../research/portal-official-rebuild/task5-dynamic-query-progress.zh-CN.md)。新增 `PortalDynamicQuery.h/.cpp`、`PortalDynamicQueryTests.cpp` 和 runner；登记两个 project 文件。本单元不伪造未实现的 native backend 或把值成功当成实际玩家阻挡。

接口：`Context{version,collision[2],entityLimit}`；同步 `Backend` 提供 Current(version/entity)、Static(request)、Enumerate(side,domain,bounds,visitor)、Filter(entity,mask)、Clip(entity,originalRay,mask,modelToQuery,hit)。Entity 保存完整 map/domain/handle 和调用期 token；返回值只留下选中身份与复制的 surface 名称，不能让借用 native 对象逃逸。`Query` 统一版本/失效检查与静态/动态合并；`SweepBounds` 变换完整 swept hull 包围盒；`CenterBox` 保持所有八角、把非零中心合入 transform，供后续原生 OBB 适配使用。

- [x] RED：原始 ray 字节和 mask 保全、两端/WorldOnly/EntitiesOnly/FilterProps 路由、正确远端反向变换与完整 hull bounds、无刚体候选仍进入 clip。
- [x] RED：拒绝/未知 filter、缺失 native 类型支持、枚举失败/超限、实体删除/serial变更、回调撤销、异常、获选实体在后续 filter 中失效、双域混用均不发布。
- [x] RED：等 fraction 稳定顺序、startsolid/allsolid/left 合并、最终 hull left=0、surface 指针不泄漏；旋转且非对称 bounds 重心转换的八角保真与非刚体矩阵拒绝。
- [x] GREEN：实现上述值服务，不保存回调或原生指针，不以 rigidbody 是否存在筛掉实体；对未知边界返回明确原因。
- [x] 运行相关测试和 Debug x86，保存原始 RED/GREEN、REA、构建与源码身份；更新合同/进度。保持 installed candidate 不变，无新游戏要求。

后半段继续 native provider、原 filter/静态 prop 过滤共享、双域实体身份解析、按类型 clip 和真实消费者接入。完整原 ray 合并是本服务的显式合同；原生 world-fraction 缩短/量化与碰撞响应仍须在 native 集成中审计，不以值测试替代。C04/参与者选择/基本提交和首个机制候选继续属于整体 Task5。

### Task 7：已证原生调用边界与完整身份解析

先把已经冻结的engine slot10 Box枚举和slot4 ClipRayToCollideable包装成 `PortalDynamicNative.h/.cpp`，其后再组合成Backend。绑定时检查两域slot12/27的真实目标及共用slot4/10，不猜ICollideable完整vtable。调用边界使用x86 thiscall，独立复制ray/bounds、84字节输出守卫、同步枚举回调和材质名值复制；异常/越界/原参数被破坏进入sticky native fault，不在同实例重绑绕过。回调自身异常只拒绝本次遍历并正常返回引擎。该adapter不解析实体寿命，使用前仍需完整身份提供者。

- [x] 写 ABI/守卫 RED：this、参数、mask、80字节ray、枚举停止与异常、surface复制、原参数及输出守卫破坏、native异常后拒绝继续、坏域/槽绑定拒绝。
- [x] GREEN：实现冻结边界，运行受控mock ABI和Debug x86；不增加Hook或原查询替换，不把mock测试称为游戏native调用成功。
- [x] 用现有REA会话核实client完整handle lookup，再核实server对应入口；保留两域身份差异。只读解析后复用原Getter并重读列表/表项；回调后重新解析由下一Backend负责，不授予异步borrow资格。
- [x] 形成按类型native提供者与真实过滤/消费者的精确下一单元；未支持类型保持不可用，C04/实际游戏验证另列。

[本单元证据](../../research/portal-official-rebuild/task5-dynamic-native-progress.zh-CN.md)：14组包装、21组身份、Debug x86通过；pe-6B1C0FD1离线封存。既有Read/Hook行为未变，无部署或游戏请求。

### Task 8：同步原filter Backend与按类型裁切

历史起点见[动态提供者](../../research/portal-official-rebuild/task5-dynamic-provider-progress.zh-CN.md)。[后续核对](../../research/portal-official-rebuild/task5-movement-filter-progress.zh-CN.md)发现原过滤器回调已经结束，尚无实时逐件决定。2026-12-13 退役该诊断入口。

继续inline，无代理。复用Task6值服务、Task7包装/完整身份、同一个ProductionEnvironment/Owner及Ticket。采用engine实际IHandleEntity→GetCollideable与Clip分派，优先复用已冻结调用边界，不为同步borrow重新映射整个实体继承树。实际回填与C04仍另列，不能将此子任务勾选成总Task5完成。

- [ ] 在原调用有效期间获得可用的真实过滤决定。先前勾选已撤回。返回后的过滤器标识只能说明来源，不能证明取得原决定。独立测试过滤器和空过滤器的历史结果保留。
- [x] 动态枚举结果用同域完整handle重解析，filter/clip前后及最终获选实体再次检查；提供真实FilterProps静态prop重取得路径，保留同一原filter资格，不把canonical对照当实际过滤。
- [ ] 补足当前使用的GetCollideable/filter/所需ICollideable边界；冻结模块后验证目标。原生异常/守卫破坏向既有Source/Owner传播restart，回调失效或数据不足只拒绝本次结果，不造第二个owner。
- [x] 本地clip保留宿主类型分派；远端普通BBox/OBB保留完整hull/八角，OBB组合原碰撞角度，通过代理自己的custom callback提供归一化SAT几何。原生OBB的33个差异、手工OBB和容差单变量证据保留，不直接照搬其不可靠容差路径。OBB_YAW/custom/hitbox/root/brush-model及其他solid有明确拒绝与测试，不用默认盒体吞掉缺口。
- [x] 接入无模型VPhysics子路径：同步借用原PhysicsObject/Collide并重读、合成原碰撞姿态、确认原生资源消费后再接受clear/命中；保留同一Owner及完整原ray/mask。17组物理/47组提供者及396变换/396预变换原生对照通过，不代表真实游戏对象寿命已验证。
- [x] 普通studio solid6缓存借用与远端查询离线接入：AddRef/帧锁作用区分、signed16饱和、逐阶段不确定持有、加载后/释放后形状复核，保留原contents/Physics2分派。缓存20/studio22/提供者50及396+396原生对照通过；实际游戏缓存与Physics2后端仍待验。
- [x] model-backed BBox/OBB接入共享缓存范围，核对studio句柄、加载/清理后形状及原生材质；17组模型盒体、53组提供者、486+486模型对照和studio396+396回归通过。实际游戏缓存寿命待验。
- [x] 普通brush-model solid6 hull接入同一同步提供者：独立核对地图索引/资源、保留完整ray/mask/组合姿态、要求原物理执行凭据；缺资源拒绝而不回退BSP。资源15/适配19/提供者58及468+468独立预变换原生对照通过。原生异常退出整个Clip后poison同一Owner；实际地图寿命、混合contents完整trace与Physics2几何仍待验。
- [x] 普通brush solid1/6零体积点射线接入原BSP，独立核对地图表/headnode/surface，无VCollide也可执行；root标记在该点路径不改变几何。保留完整ray/mask并补偿原native offset坐标约定；资源24/点适配16/提供者63、1,344+1,344独立对照及原hull468+468回归通过。模型空间plane字段与共同空间几何分开核对，不认证实际地图寿命。
- [x] 完整BSP hull的几何前置：按inline headnode保存全部树/叶/brush、原contents/面材质/bevel和真实面拓扑；33组及Debug通过。此项不表示完整查询、真实地图寿命或root语义完成。
- [x] 完整凸体扫掠几何核：真实面/盒轴/边叉轴归一化，保留全部非零体积，精确区间与box/brush容差分开；17组/744独立几何对照、204原生对照/13合并控制及Debug通过。返回区间，不勾选完整BSP trace。
- [x] 在模型快照上实现有界树/叶/brush值查询与合并：原顺序/去重、mask与swept-only opaque、unswept叶solid、端点/面来源；31组/367原生控制通过。生成轴采用明确的first-saved-face材质适配，不声称native面对应。真正点射线改用真实面，保留48例原RED；tiny非零体积仍完整。
- [x] 同Source/Owner/map的值准备缓存和失效、非root完整SOLID_BSP/tiny接线及outer Clip受控归属：11/4/10/64组与36独立原生+486同算法传递检查通过。查询不Capture，帧间准备；准备帧额度/250ms冷却/完成后50ms停止已实现，但没有硬时间保证或游戏性能证明。
- [ ] root路由、实际地图/实体寿命和生成面材质响应仍需集成核对；运行候选之前持久化动态模型原始值并补齐准备记录分析。不得用受控归属槽替代真正实体证据。
- [ ] 继续BSP剩余层级/不支持的几何、root hull、root BBox、实际custom/hitbox及其他阻挡类型。部分类型离线通过不代表全部实体或客户端出口库存完整；复用资源/缓存/逐凸体contents证据，不用默认盒体吞掉缺口。
- [ ] 受控ABI与行为RED/GREEN覆盖完整mask/filter、删除/serial换代/地址复用、过滤回调内失效、未知类型、部分枚举、材质/实体归属、错域、guard和poison；冻结游戏库离线对照只证明裁切边界，不替代实时实体覆盖。
- [ ] 审核完整原ray与宿主缩短ray合并的语义/量化边界；明确客户端远端数据/PVS未齐备时的拒绝路径，不能借server数据冒充client完整库存。
- [ ] 接入有限实际调用观察后再制作具体候选，保持已验证减负调度，提供开始/动作/停止且每条console命令以分号结束。候选先证明原参数/结果保持、真实过滤与类型覆盖；缺失运行态消费者不能用人工输入补证。未形成判别问题时继续离线工作。

2026-12-12续作说明：以上勾选表示离线实现和受控验证，不是新游戏验证。[远端BBox/OBB证据](../../research/portal-official-rebuild/task5-remote-box-progress.zh-CN.md)记录新增810 OBB变换/810零容差对照，原BBox379/163回归、提供者44/值查询26/适配26/环境16及Debug通过；原生包装24组沿用前次。实际studio元数据、其他类型/ICollideable边界、缩短ray、client数据与具体候选仍开放。EntitiesOnly旧RED及失败OBB实现全部保留；pe-6B1C3445离线封存，游戏安装版不变。

后续[无模型物理检查点](../../research/portal-official-rebuild/task5-remote-physics-progress.zh-CN.md)为pe-6B1C3AE2；物理17/提供者47、原生396+396和字段对照、13/13资源释放及Debug通过。真实PhysicsObject getter/实体寿命尚未实采；模型缓存、其他类型、实际消费者和C04仍开放。本轮不新增游戏要求。

2026-12-12 studio续作：[进度与证据](../../research/portal-official-rebuild/task5-remote-studio-progress.zh-CN.md)。离线pe-6B1C467E；缓存20/studio22/provider50、物理17/Box26/包装24/分析器12及Debug0/0通过。原生396+396、13/13清理通过；Physics2六例仅验证真实引擎选择与受控几何转发。无部署、无游戏要求，完整Task5/C04保持开放。

2026-12-12模型盒体续作：[进度](../../research/portal-official-rebuild/task5-model-box-progress.zh-CN.md)。pe-6B1C4A89离线封存；共享缓存范围及原生材质验证通过，未部署。下一步BSP及剩余实际碰撞类型，完整Task5/C04继续开放。

2026-12-12 BSP调查续作：[目标分派与下一单元](../../research/portal-official-rebuild/task5-remote-brush-progress.zh-CN.md)。新增12条REA/闭合69条快照确认原BSP旋转回退与本项目full-hull合同不同，资源归地图而非MDLCache。先实现普通brush solid6 hull、严格索引/资源复核及物理执行凭据；缺资源不得落入不合合同的BSP回退。点射线/root/custom/hitbox继续分开处理。本轮仅研究与文档，产品535源文件与pe-6B1C4A89一致，不勾选BSP完成，不新增游戏要求。

2026-12-12 BSP实现续作：[普通solid6 hull与证据边界](../../research/portal-official-rebuild/task5-remote-brush-implementation.zh-CN.md)。pe-6B1C5620离线封存；地图资源15组、适配19组、提供者58组及Debug0/0通过，最终468变换/468预变换对照无分类或字段失败，13/13释放。接口在getter中变化、部分写入后异常继续归属、夹具地址空间冲突的RED均保留并修正。点射线/BSP/root/特殊类型仍开放，未部署或提出新游戏要求，完整Task5/C04不勾选完成。

2026-12-12 BSP点续作：[进度](../../research/portal-official-rebuild/task5-bsp-point-progress.zh-CN.md)。pe-6B1C5EDB离线封存。首次非零offset原生差异432保留，代理坐标补偿后1,344组通过；672次root对照、60次混合contents点trace，hull12种mask及468组回归通过。微小非零盒体明确保留为未完成的full-hull依赖；完整Task5/C04不勾选，无新游戏要求。

2026-12-12几何前置续作：[子模型快照](../../research/portal-official-rebuild/task5-bsp-model-snapshot-progress.zh-CN.md)已离线封存pe-6B1C6613。接下来先做任意姿态full-hull值核与独立对照，核对epsilon、多brush/叶solid占位语义；再接入同Owner与root/tiny box。不得将旧点体或收缩过的VCollide当完整BSP hull oracle。无新游戏要求。


2026-12-12完整凸体续作：[新进度](../../research/portal-official-rebuild/task5-convex-sweep-progress.zh-CN.md)封存离线pe-6B1C6DBE；17组/744独立几何、204轴对齐native与13合并控制通过，Debug0/0。保留tiny swept point差异、general/box exit差异、未对齐helper RED和去边轴mutant。下一步按已核对顺序/叶规则合并BSP结果并解决生成轴材质；完整root、其他类型、client/消费者/C04/提交保持开放，不请求游戏采集。


2026-12-12 BSP值查询续作：[进度](../../research/portal-official-rebuild/task5-bsp-query-progress.zh-CN.md)。pe-6B1C7415离线封存；31组/367原生对照及kernel19/744通过，Debug0/0。48例旋转点RED已按真实面模式修正，tiny非零仍完整。生成轴材质first-saved-face规则明确标为适配；真实响应/Owner缓存/生命周期/原生归属和完整root/其他类型等下一单元继续。安装版不变，无新游戏要求。


2026-12-12缓存/归属续作：[同Owner准备缓存与原生外层接线](../../research/portal-official-rebuild/task5-bsp-owner-progress.zh-CN.md)已完成非root solid1 hull/tiny的离线接线；原生实体由外层调用归属，生成面标记随最终命中保留。地图载荷不变是寿命前提，未认证并发卸载或实际游戏寿命。root/其他类型/实际消费者/C04及完整Task5仍开放。

### Task8 root-frame 续作（2026-12-12）

[root 坐标框架证据](../../research/portal-official-rebuild/task5-root-frame-progress.zh-CN.md)记录已完成的 root BBox/OBB、BSP hull/tiny 离线接线及原生差异。rootBox11/modelBox21/provider65/dynamic28 与相关回归、Debug x86 通过；pe-6B1CD291 未安装。继续 root solid6 物理后端及实际 custom/hitbox/其他类型、client 完整性/缩短 ray；同 Owner 的动态模型/矩阵原始输入和准备分析在游戏候选前完成。总 Task5、C04、参与者/唯一提交及实际消费者仍未完成，无新游戏要求；inline/no agents。


### Task8 root-physical 续作（2026-12-12，历史）

**2026-12-12 最新入口：** [root 物理与极小体积限制](../../research/portal-official-rebuild/task5-root-physical-progress.zh-CN.md)完成普通 root solid6 接入；792/792/936 组原生对照及回归、Debug x86 通过，pe-6B1CDC72 未部署。微小盒体强制 hull 实验出现42组字段差异，原失败及585源文件完整封存；最终明确不可用，不降为点、不扩大阈值。下一步复用既有凸体提取补齐稳定全体积物理值查询、动态内容/材质与同Owner准备缓存，再继续其他类型、clientPVS/缩短ray及实际消费者。完整Task5/C04/唯一提交仍未完成，不重启旧采集。

- [x] 根据源版 engine 分流和剩余后端 REA 闭合 root 是否被消费的问题；普通 root 无模型/studio/brush 原生对照通过。
- [x] 区分真实零体积与微小 isRay 盒体；保留失败强制 hull 方案和独立对照，将未通过路径显式设为不可用，原 Source/Owner 与 ray/mask 保持。
- [ ] 复用 `PortalStaticNative::Extractor` 已证 slots30/55，核对可复制凸体、每凸体 contents/surface 与动态形状寿命；以完整体积独立 oracle 验证 tiny 物理值查询。
- [ ] 准备/缓存/失效归同一 Owner，禁止逐 trace 完整提取；继续实际 custom/hitbox/其他类型、client 出口完整性、缩短 ray，游戏候选前完成动态模型/矩阵原值持久化和准备分析。

以上不是完成 Task5，也不替代 C04、参与者选择/唯一提交与实际消费者验收。


### Task8 physical-value 续作（2026-12-12，历史）

**2026-12-12 最新入口：** [物理值几何及 tiny 入口](../../research/portal-official-rebuild/task5-physical-value-progress.zh-CN.md)完成原生导出顶点的纯值准备、2,340 个独立几何对照和静态/生成模型的同 Owner 不可用保护；Debug x86 通过，pe-6B1CEA01 未部署。已有 BSP tiny 算法保留，但整条 tiny Provider 现在先遇到未完成的静态孔径查询，不能单凭动态部分通过宣称完成。下一步补齐物理 contents/material/margins、合并与最终 trace，静态/生成模型 tiny 值接入，然后动态准备缓存、失效及输入持久化。完整 Task5/C04/消费者/唯一提交仍开放，不重启旧采集。

- [x] 复用已证凸体提取，分清导出顶点与近似面方程；保留量化和 noquant 失败，增加直接顶点准备及独立精确支持面 oracle。
- [x] 完成 exact-sign/DAZ/严格浮点控制、优化测试和有区分力的 mutant；2,340 个值对照通过，但不视为 native trace 或动态 lifetime 证明。
- [x] 审计共享物理后端的静态/生成消费者，明确拒绝尚未支持的 tiny 体积；保留原输入、同 Owner 和普通查询，Provider 不虚报完整。
- [ ] 完成逐凸体内容/材质、物理边距、多个凸体合并/重叠及最终 trace 语义；验证真实 Physics2 几何路径。
- [ ] 同 Owner 的静态孔径/生成模型 tiny 值查询、动态准备缓存与失效、模型/矩阵/准备输入持久化；不在每次 trace 内完整提取。
- [ ] 接续其他实体类型、client 出口完整性、缩短 ray/实际消费者、C04/参与者选择/唯一提交。完整 Task5 未完成，游戏验证等待具体候选。


### Task8 physical-trace 续作（2026-12-12，历史检查点）

**2026-12-12 最新入口：** [物理值结果与接触边界](../../research/portal-official-rebuild/task5-physical-trace-progress.zh-CN.md)完成无 mask 凸体并集的纯值 trace、贴面/盒角及 DAZ/FTZ 修正。2,816 个精确 slab 与720个旋转/斜向几何分类对照通过；136/11个原生分类差异单独保留，不算原生等价。17组值测试、367组BSP原生回归及Debug x86通过，pe-6B1CF819未部署。仍无Owner/运行时调用点，tiny静态保护保留。下一步同Owner静态/生成模型准备缓存、属性和输入持久化，再动态缓存及其他类型/消费者；完整Task5/C04/唯一提交未完成，无新游戏要求。

- [x] 补齐无mask/统一内容凸体并集的值trace、原始物理重叠/端点合同；区分值特征与native面/材质身份。
- [x] 精确轴/共面内部边/DAZ与输出量化修正；保留RED、双向mutant、独立几何对照和原生差异，原BSP回归不退化。
- [ ] 同Owner自有孔径/生成模型准备缓存、逐来源属性/材质及原始输入持久化；准备不进逐trace路径，三角地形单独完成。
- [ ] 动态模型contents/材质/形状寿命/缓存/Physics2，再actual custom/hitbox/其他阻挡类型与client完整性。
- [ ] 用已存短/长ray反例检查实际消费者，然后C04、参与者选择和唯一跨面提交；完整Task5仍未完成。


### Task8 physical-owner 续作（2026-12-12，历史）

[同一 Owner 的物理值缓存](../../research/portal-official-rebuild/task5-physical-owner-progress.zh-CN.md)：同一 Owner 的静态/生成凸体值缓存、准备持久化和结果归属已接入。首次 tiny 只排队，帧内每次准备一个模型，取消/退休/poison 与原 Owner 共用；生成面属性是明确适配，材质回填不再覆盖值碰撞法线。14组普通/优化 Owner 测试、15组日志分析及 Debug x86 0警告/0错误通过。473次 tiny 查询中357个独立4D判定通过，946对普通原生路由保持一致；5个原生差异与旋转编译顶点差异单列。离线 pe-6B1D04D1 未部署，安装版不变。下一步地形 tiny、动态物理缓存/属性/寿命，再其他类型和消费者；完整Task5/C04/唯一提交仍开放，当前无需进游戏。

- [x] 同 Owner 保存顶点准备、帧任务、失败/退休/poison 及归属传播。
- [x] 准备输入/候选/发布日志与解析，原生离线对照和编译差异单列。
- [ ] 非空地形 tiny 全静态前置服务。
- [ ] 动态物理完整属性、生命周期、缓存失效和原始输入持久化。
- [ ] 实际 Physics2、其他阻挡类型、客户端完整性、缩短 ray、实际消费者与 C04/选择/唯一提交。


### Task8 physical-terrain 续作（2026-12-12，历史）

[同一 Owner 的非空地形值查询](../../research/portal-official-rebuild/task5-physical-terrain-progress.zh-CN.md)：非空地形三角形的完整体积 tiny 查询已接入同一 Source/Owner；保存输入、帧间准备、退休和结果身份共用，原 ray/flags/mask 保持。7组几何核/1,608个独立对照、5组值结果、3组地形 Owner、17组日志分析及优化构建/Debug x86通过。5,040条重放独立判定0失败；454条原生分类/重叠差异和接触字段差异单列。真实Owner312个独立命中对照通过，624对普通原生路由一致，18条原生差异保留。离线 pe-6B1D0EAA 未部署，安装版不变。下一步动态物理模型的同Owner缓存、contents/material、失效与输入持久化；完整Task5/C04/消费者/唯一提交仍开放，当前无需进游戏。

- [x] 保存的三角形完整体积值核、BVH及数值边界修正，保留独立判定/失败与原生差异。
- [x] 同一 Owner 的准备持久化、地形属性/flags、日志身份及既有静态重叠合同接线。
- [ ] 借用动态物理模型的稳定复制、contents/material、同 Owner 缓存/失效与输入持久化。
- [ ] 其余类型、客户端出口完整性、实际消费者/C04、参与者选择与唯一穿越提交；不由前两项替代。


### Task8 physical-contents 续作（2026-12-12，历史检查点）

[动态物理 contents 前置服务](../../research/portal-official-rebuild/task5-physical-contents-progress.zh-CN.md)：逐凸体 contents 的不可变准备、mask过滤和完整位值回填已实现；过滤先于几何/初始重叠，原ray/offset/flags保持。11组普通/优化测试及1,248种过滤组合通过，其中936种进入独立4D几何判定、312种无候选。1,728条冻结原生常量回调控制的分类、contents及表面索引/标志一致，132条fraction差异单列；实际混合gameData/Physics2仍未证明。Debug x86 0警告/0错误，pe-6B1D15DB未部署。动态模型的凸体身份、资源代次/失效和同Owner缓存仍须接通；完整Task5/C04/消费者/唯一提交开放，当前无需进游戏。

- [x] 不可变逐凸体过滤值与完整raw contents，独立过滤/几何组合及冻结原生常量回调对照。
- [x] 动态对象Set/Swap/Destroy、MDLFlush/共享资源及过滤/外层属性差异审计。
- [ ] 真实几何/gameData对应、资源代次/失效与同Owner持久化准备缓存；当前没有动态tiny生产调用点。
- [ ] 其余类型/客户端完整性/实际消费者/C04/参与者选择/唯一穿越提交，完整Task5保持开放。


### Task8 physical-native-input 续作（2026-12-12，历史检查点）

[原生凸体输入与混合过滤](../../research/portal-official-rebuild/task5-physical-native-input-progress.zh-CN.md)：原生凸体几何与原始gameData可成对复制；新增边界/格式校验、复制前后身份检查与失败事务。432种同模型混合contents原生对照的命中/重叠/完整字通过独立slab核对，优化输出相同；120条fraction及89条端点/距离差异保留，不称全部字段等价。旧提取189对、contents11/Owner14/Provider67与Debug0/0通过。离线pe-6B1D1CFD未部署，游戏仍为pe-6B1B8CFE。复制不是跨帧寿命证明；下一步真实studio内容边界、资源失效及同Owner缓存/输入持久化，动态tiny保护、完整Task5/C04/消费者/唯一提交仍开放，当前无需进游戏。


### Task8 studio-contents 续作（2026-12-12，历史）

[studio内容快照与同缓存借用](../../research/portal-official-rebuild/task5-studio-contents-progress.zh-CN.md)：新增有模型长度约束的studio内容快照与Legacy gameData解析，并接入同一缓存借用的前后复查。补冻结datacache长度证据；两层读取顺序RED均保留，最终保护页越界尝试为0。19组值/16组借用及优化、Cache20/Studio23/ModelBox21/Provider67和Debug0/0通过。原生studio回调驱动576条raw物理查询，339命中/138重叠的分类与完整contents通过独立slab；107条数值差异保留。header/cache仍是夹具，外层Clip未调用；192条raw命中会被外层header排除，72条HITBOX位输入不认证hitbox。离线pe-6B1D2356未部署。下一步真实资源输入、代次/撤销及同Owner缓存/持久化；动态tiny保护、完整Task5/C04/消费者/唯一提交仍开放，无游戏要求。

### Task8 studio-lifecycle 续作（2026-12-12，历史）

[资源失效与通知覆盖](../../research/portal-official-rebuild/task5-studio-lifecycle-progress.zh-CN.md)：冻结零售缓存路径并完成20个独立原生场景；10个有通知接收者的资源变化场景仍无相应MDL通知，另1个无接收者对照单列。普通/O2原始输出一致，header分配/退役6/6；仅通知计数的完整性假设被反例否定。确认Flush的Physics2/header分支、Reload、共享绑定及缓存回收需独立撤销；保留原接收者的bounds/flags行为。39条关闭快照复用23条。产品源码/DLL未改，离线仍pe-6B1D2356、安装仍pe-6B1B8CFE；本轮无新Debug构建或游戏要求。下一步真实变化入口覆盖、异步/嵌套失效与同Source/Owner准备持久化，不能用夹具回放认证实际游戏寿命；完整Task5仍开放。

- [x] 区分普通卸载通知、header缓存丢弃、显式Flush/Reload与共享绑定；冻结目标边界，保留正向及反向假设回放。
- [ ] 完成真实变化入口覆盖及注册/解绑责任；嵌套、异线程、清理后变化都能撤销，未覆盖时不发布可用凭证。
- [ ] 在同一Source/Owner内组合真实碰撞资源与studio内容复制，先保存输入、帧间准备、清理后再查，再接动态tiny/外层归属。
- [ ] 无模型Set/Swap/Destroy、实际游戏几何/寿命及剩余Task5门槛保持独立验证。

### Task8 studio-revocation 续作（2026-12-12，历史）

[studio 资源撤销与清理后检查](../../research/portal-official-rebuild/task5-studio-revocation-progress.zh-CN.md)。同一 Owner 现在会在资源变化开始时撤销旧凭证，清理结束后再查有效性。状态 15 组、缓存与 Owner 24 组在普通和优化构建中均通过。四次失败用例和三个反向对照已保留。既有 20、16、17、67 组回归通过。Debug x86 零警告、零错误。离线 pe-6B1D3384，游戏仍为 pe-6B1B8CFE。真实变化入口尚未注册，默认拒绝发布。动态几何、C04 和完整 Task 5 仍开放，当前无需进游戏。

- [x] 同一 Owner 的嵌套及异线程撤销、清理后复查和故障转交。
- [ ] 真实变化来源的注册、解绑与在途调用的寿命，保留原接收者，核实同步读取时的资源保护。
- [ ] 在同一借用内复制实际碰撞几何、原始 ID 和内容。保存输入，命令外准备，清理和发布后继续跟踪失效。动态 tiny、其他阻挡类型和其余整体验收仍开放。

### Task8 studio-geometry 续作（2026-12-12，历史）

[动态模型几何与极小盒体查询](../../research/portal-official-rebuild/task5-studio-geometry-progress.zh-CN.md)。同一环境下完成了受控的服务端出口查询。从模型准备、完整体积和掩码过滤到宿主归属，144 组几何有 48 次命中，其中 6 次被模型头排除，最终归属 42 次。普通与优化测试各 29 组，旧回归 224 组和分析器 20 项通过。离线 pe-6B1D40D6，游戏仍为 pe-6B1B8CFE。真实资源写入覆盖和同步保护尚未确认，默认不启用，当前无需进游戏。

下一步先确认真实资源变化入口的注册、解绑、模块寿命与同步读写保护。单独核实 Legacy 后端并在准备时重新核对实体、模型和凭证。再将 PrepareStudio 纳入同一帧预算，记录输入、发布、撤销与姿态，核对耗时后再评估游戏候选。无模型对象、Physics2、custom、hitbox、其他类型、客户端出口和 PVS、缩短射线、消费者、C04、参与者选择与唯一穿越提交均未关闭。

### Task8 studio-writers 续作（2026-12-12，历史）

[动态模型的读取保护、后端选择与失效处理](../../research/portal-official-rebuild/task5-studio-writers-progress.zh-CN.md)。受控服务端查询现会在准备时重新查找实体，并在最后一次枚举后复核已使用的模型和姿态。缓存解绑会撤销旧代次并清理待办。96 组分派对照与 144 组几何对照通过。离线 pe-6B1D4C56，游戏仍为 pe-6B1B8CFE。真实资源写入覆盖和同步保护仍待验证，暂不需要进游戏。

继续从同步加载、异步发布、共享子模型和卸载四类操作入手，确认每个写入点的保护范围、嵌套调用和停用顺序。保留原通知接收者。读区间的开始与结束需要宿主提供同步依据。跨线程和重入、实际 Physics2、无模型对象寿命、custom、hitbox、其余阻挡类型、客户端出口与 PVS、缩短射线、消费者、C04、参与者选择和唯一穿越提交仍开放。

### Task8 studio-access 续作（2026-12-12，历史）

[动态模型读写保护与旧实机查询回放](../../research/portal-official-rebuild/task5-studio-access-progress.zh-CN.md)。已修复缺少读保护仍能准备模型、撤销后继续加载和清理时误减替换对象引用的问题。10 组受控写入与旧对照一致。旧实机记录的 148 条请求都使用普通盒体，124 条直接查询中有 4 条涉及出口。下一步优先核实世界碰撞与实体查询的顺序和射线缩短。真实写入覆盖及同步保护仍待确认。离线 pe-6B1D55FE，安装版仍为 pe-6B1B8CFE，暂不需要进游戏。

- [x] 受控写入的绑定、解绑、在途调用与撤销后清理。复用旧实机输入分辨普通盒体的出口查询。
- [x] 用独立世界输入比较普通查询、列表内查询和越界回退。覆盖起始重叠、零比例、正比例、端点量化、过滤和返回值。旧日志没有世界单独检测的中间值，禁止用合并静态值代替。
- [ ] 核实客户端出口实体与 PVS 完整性、原过滤器和消费者。继续核实真实写入源和不可推迟写入的同步、异步发布与卸载。保留无模型寿命、实际 Physics2、custom、hitbox、其他阻挡类型、C04、参与者选择和唯一穿越提交的独立验收。

### Task8 entity-ray 续作（2026-12-12，历史）

[普通盒体、列表回退与实体射线](../../research/portal-official-rebuild/task5-entity-ray-progress.zh-CN.md)。离线核实普通查询、列表内和越界回退。124 条旧输入配合受控世界条件组成 3,720 组对照，确认直接缩放位移可能改变命中。门附近仍保留完整原射线。接下来核对客户端出口实体的可见性和完整性，以及起始重叠时的移动响应。沿用离线 pe-6B1D55FE，游戏仍为 pe-6B1B8CFE，暂不需要进游戏。

- [x] 分开核对普通和 Physics2 函数、列表边界、三步 float32 量化及返回比例。旧实机样本只提供原请求，世界结果另设。
- [ ] 核实客户端出口实体数据的生成、发送、可见性、休眠和失效。缺少完整性依据时保留明确拒绝，不使用服务端集合填补。
- [ ] 核对真实消费者和道具顺序，特别是同分起始重叠时严格小于与宿主合并的行为差异。完整 Task 5 和既有运行时条件保持开放。

### Task8 client-inventory 续作（2026-12-12，历史）

[客户端出口实体与可见性](../../research/portal-official-rebuild/task5-client-inventory-progress.zh-CN.md)。本地单人场景已能用受控输入核对发送记录、创建记录和出口两端的碰撞成员。修复网络序号重复与查询中途新增阻挡时的误放行。真实发送通道、休眠处理后的活动集合和双域同步读取还需核实，游戏端继续拒绝缺少依据的查询。离线 pe-6B1D61BA，游戏仍为 pe-6B1B8CFE，暂不需要进游戏。

- [x] 对照两种本地交付路径、PVS、休眠时序和句柄位宽。用受控输入验证双域成员、创建身份和返回前复查。保留两类误放行和独立删改对照。
- [ ] 找到目标程序实际使用的交付路径，核对实际接收方、创建记录和休眠后的活动集。核实同步读保护和失效来源，测量身份读取成本。不能用服务端几何、客户端句柄可解析或视图渲染代替完整性依据。
- [ ] 核对同分、起始重叠和道具顺序的移动响应。完整 Task 5、真实资源保护、其余阻挡类型及运行时验收仍开放。

### Task8 client-delivery 续作（2026-12-12，历史）

[本地交付路径和客户端更新](../../research/portal-official-rebuild/task5-client-delivery-progress.zh-CN.md)。目标文件的人数下限、上限和默认值均为 18。活动主机的快速复制要求容量小于 2，原始配置下应走常规收包。新接收器按实际接收方和单次更新核对发送、创建、休眠与删除，已完成离线测试。游戏接线和双域同步仍待验证。离线 pe-6B1D68D4，游戏仍为 pe-6B1B8CFE，暂不需要进游戏。

- [x] 核实原始目标的容量、常规收包条件、更新阶段、休眠与交付撤销顺序。在双域成员检查中使用受控接收结果。保留错帧、换图、空槽矛盾和提前发布的失败对照。
- [ ] 验证真实本地交付的接收方和唯一快照关联，覆盖实际创建与删除、失效和客户端缓存寿命。核实双域写入约束，计入原生读取成本。单次分区锁不覆盖整个双域查询。
- [ ] 继续核对同分、起始重叠和静态道具顺序，保持其余 Task 5 验收条件独立。

### Task8 client-population 续作（2026-12-13，历史）

[接收帧与客户端网络清单](../../research/portal-official-rebuild/task5-client-population-progress.zh-CN.md)。已纠正 IClientNetworkable 首槽，离线核对全部 2,048 个网络槽并验证撤销。真实帧关联、创建与删除覆盖、双域保护及实际读取成本仍待验证。离线 pe-6B1D7746，游戏仍为 pe-6B1B8CFE，暂不需要进游戏。

- [x] 核对完成帧、全部网络槽、缓存休眠位、完整句柄、类编号与交付记录。保留两次换表失败及性能对照，验证读取中撤销和出口查询拒绝，阻止旧采集回调尚未返回时嵌套发布新帧。
- [ ] 证明收发方唯一快照配对、实际创建与删除覆盖、缓存和类表的有效区间及同步双域写入保护。测量含原生读取的成本。证据不足时保持关闭。
- [ ] 继续检查同分、起始重叠与静态道具顺序。保留其余 Task 5 门槛。

### Task8 local-snapshot 续作（2026-12-13，历史）

[本地服务端快照与收发配对](../../research/portal-official-rebuild/task5-local-snapshot-progress.zh-CN.md)。已核对完整服务端句柄和快照，并在离线场景贯通接收清单与出口阻挡查询。真实提交与独立接收、连接代次、创建删除和双域稳定性仍待验证。离线 pe-6B1D7EE0，游戏仍为 pe-6B1B8CFE，无需进游戏。

- [x] 验证服务端当前帧、有效实体表、完整句柄和类编号。离线核对接收方、连接代次、有效位、历史基准和同图重连，贯通普通与列表出口查询。
- [ ] 确认真实连接与接收槽、发送是否完成及独立接收的观察位置，覆盖创建、删除、全量清除和异常中止。保证同步双域查询期间资源和姿态稳定，核算真实读取成本。
- [ ] 保持同分、起始重叠、道具次序与其他玩家运动门槛独立。

### Task8 client-lifetime 续作（2026-12-13，历史）

[客户端实体登记、延迟删除与休眠](../../research/portal-official-rebuild/task5-client-lifetime-progress.zh-CN.md)。本地交付现在核对实体实际加入和移出列表的证据，保留休眠对象的创建记录，拒绝待删除对象。150 组生命周期测试通过，连续回放覆盖 34 次同序号重建。真实事件来源、连接代次和查询期间的写入保护仍待验证。离线 pe-6B1D8696，游戏仍为 pe-6B1B8CFE，无需进游戏。

- [x] 确认登记和移除时序。离线核对旧句柄、对象一致性、延迟删除与整帧扫描，沿同一交付链验证普通及列表出口查询。
- [ ] 查清真实本地接收槽与连接代次，覆盖同图重连、实际提交、独立接收、丢弃与中止。确认列表回调完整、排队删除及时撤销、卸载前失效和查询期间双域写入保护，核算原生读取成本。
- [ ] 保持同分、起始重叠、静态道具次序及其他玩家移动门槛独立。

### Task8 local-route 续作（2026-12-13，历史）

[本地接收方、重连与首帧](../../research/portal-official-rebuild/task5-local-route-progress.zh-CN.md)。已离线验证主客户端、接收槽、连接代次和首帧状态。旧连接回调不能影响新清单，忽略的增量不会发布。两种构建各通过 129 组连接测试和 146 组出口查询。真实发送提交、独立接收、事件覆盖和写入保护仍待验证。离线 pe-6B1D8D1D，游戏仍为 pe-6B1B8CFE，无需进游戏。

- [x] 核实主客户端接收槽与加载阶段，离线验证跨重连的代次隔离、发送前后身份、首帧、增量忽略和返回后的接收确认。保持旧帧先失效、同一连接可全量恢复。
- [ ] 追踪实际提交结果、独立接收值与中止条件。核实真实单机路径、连接更替和实体增删的完整观测范围，证明查询期间双域写入保护并测量开销。
- [ ] 同分、起始重叠、静态道具次序和完整移动仍需独立验收。

### Task8 local-submission 续作（2026-12-13，历史）

[本地实体提交与独立接收](../../research/portal-official-rebuild/task5-local-submission-progress.zh-CN.md)。已离线核对全量与增量的实际复制条件、独立读取位置、失败 tick 撤销和全量恢复。两种构建各通过 310 组提交测试和 158 组出口查询。1,536 个受控组合逐行通过。游戏内写入与接收时点、撤销覆盖和写入保护仍待验证。离线 pe-6B1D9345，游戏仍为 pe-6B1B8CFE，无需进游戏。

- [x] 核对全量和增量的实际复制分支及接收读取器，离线验证待接收、跳过、中止、失败 tick 撤销和更新的全量恢复。
- [ ] 核实宿主写入、复制及解码成功后的独立观察时点和异步取消次序。验证连接、实体登记与删除覆盖、两侧写入保护及实际开销。
- [ ] 同分、起始重叠、静态道具次序和完整移动仍需独立验收。

### Task8 client-removal 续作（2026-12-13，历史）

[待删除实体与已发布清单撤销](../../research/portal-official-rebuild/task5-client-removal-progress.zh-CN.md)。离线修复清理中发布、已标记实体仍可返回碰撞、入口过滤后寿命失效及描述回调后继续读取。两种构建各通过 38 组删除测试和 216 组出口查询。384 次受控交接符合预期。查询读取次数上升，仍需核实开销及宿主写入保护。离线 pe-6B1D9A57，游戏仍为 pe-6B1B8CFE，无需进游戏。

- [x] 静态核对主列表、渲染和物理队列排空顺序。离线验证发布及查询检查、单帧撤销、先后交接和增量拒绝后的全量恢复。
- [ ] 沿真实内存读取路径核对额外成本和保护范围，验证减少重复读取是否保持生命周期检查，核实宿主提交、接收、直接释放、重入与两侧写入保护。
- [ ] 同分、起始重叠、静态道具次序和完整移动仍需独立验收。

### Task8 query-cost 续作（2026-12-13，历史）

[动态查询成本与身份一致性](../../research/portal-official-rebuild/task5-query-cost-progress.zh-CN.md)。修复读取删除标记时更换有效接口表仍被接受的问题，合并同一次核验中的重复读取。计入双方玩家身份复核后，离线单次出口命中从 2,355 次读取降至 1,785 次。额外 128 个入口对象均被拒绝时，单页回放仍需约 22 毫秒。296 组提供器测试通过，真实线程保护和帧耗时待核实。离线 pe-6B1D9F21，已安装 pe-6B1B8CFE 未变，无需进游戏。

- [x] 核对读取器和两端玩家复核，合并同一检查中的版本与身份判断，验证有效接口表替换和异步撤销。保留清单重扫和实际回调前后检查。
- [ ] 核实双域写入和直接释放的同步保护、真实提交与解码后的观测时点和取消次序。继续分析有保护前提下的读取成本。
- [ ] 同分、起始重叠、静态道具顺序及完整移动继续独立验收。

### Task8 partition-order 续作（2026-12-13，历史）

[空间分区遍历与动态碰撞顺序](../../research/portal-official-rebuild/task5-partition-order-progress.zh-CN.md)。离线验证先收集候选，再过滤和碰撞。原生遍历内的来源、借用、过滤和碰撞回调均为零。保留玩家与世界的即时核验，修复短暂删除漏检。379 组提供器测试通过。单个出口命中额外读取 192 次，额外 128 个入口对象时少读 6,080 次。离线 pe-6B1DA68B，已安装 pe-6B1B8CFE 未变，无需进游戏。

- [x] 核对分区锁与候选消费顺序。离线覆盖两端和两种查询入口的分批收集、完整性、回调后重查、重入、容量和短暂失效。
- [ ] 结合命令入口和异步任务核实双域写入、直接释放、取消、提交与独立读取的保护范围，保留未覆盖时的拒绝路径。
- [ ] 同分、起始重叠、静态道具次序及完整移动继续独立验收。

### Task8 host-prediction 续作（2026-12-13，历史）

[客户端出口查询与宿主预测时序](../../research/portal-official-rebuild/task5-host-prediction-progress.zh-CN.md)。客户端出口使用服务端清单前，必须核对正常预测阶段、本次玩家命令和同一份发布。收包期间的预测、失效命令和异步任务重叠均拒绝。两种入口共 336 次逐次取消均阻止了后续服务端读取。离线预测 88 组、提供器 758 组通过。真实宿主通知、写入保护和直接释放仍待核实。离线 pe-6B1DAB89，已安装 pe-6B1B8CFE 未变，无需进游戏。

- [x] 核对常规预测、收包预测、服务端执行和延后工作的相对次序。离线覆盖同命令重放、错误发布、缺失汇合、异常顺序和跨线程取消，保留缺证仍成功的旧反例。
- [ ] 核实提交与接收前后相互独立的观察点、异常退出、直接释放和重入时的实际撤销，确认双方更新与同步读取互斥。保持普通预测纠正，游戏内接线暂不启用。
- [ ] 同分、起始重叠、静态道具次序和完整移动继续独立验证。

### Task8 packet-return 续作（2026-12-13，历史）

[接收结束、释放前通知和查询撤销](../../research/portal-official-rebuild/task5-packet-return-progress.zh-CN.md)。本地接收在外层成功返回后交付最终实体清单。同批中间更新只保留增量依据。直接释放前核对实体身份，失去覆盖时中止两端读取。离线通过 78 组接收与释放测试、778 组提供器测试。逐次撤销覆盖两种入口的 2,994 个读取位置。真实通知覆盖与写入排他性尚待验证。离线 pe-6B1DFC71，游戏目录仍为 pe-6B1B8CFE，暂时无需进游戏。

- [x] 复现过早交付和直接释放后的多余读取。离线覆盖同批多条更新、外层中止、跨连接迟到取消、释放与移除配对及两端逐次撤销。
- [ ] 核实服务端物理回调、立即删除和延迟清理对可借用时间的影响，核对实际写入、解码后和外层返回的独立观察范围，验证同步保护与重入约束。
- [ ] 继续移动同分、起始重叠、静态道具顺序、物理后端、C04、选择与唯一提交。游戏内路径保持关闭。

### Task8 server-removal 续作（2026-12-13，历史）

[服务端移除时序与命令撤销](../../research/portal-official-rebuild/task5-server-removal-progress.zh-CN.md)。删除标记、监听器和列表移除都可能迟于首次变化。服务端和客户端本地查询在 3,448 个受控位置撤销命令后不再继续读取。配对查询另有 2,994 个位置核对三种撤销方式。普通与优化构建各通过 818 组提供器测试。真实写入保护和删除观察尚未接入。离线 pe-6B1E027A，游戏目录仍为 pe-6B1B8CFE，暂时无需进游戏。

- [x] 复核物理队列、立即删除、玩家解绑和资源释放的源码顺序。受控回放核验同一绑定的跨线程撤销、嵌套失效、迟到信号和读前读后检查。
- [ ] 复核两端分区预查询的隐式更新、重入和不可延迟写入，确认实际观察、等待读取退出和重新绑定条件。核对真实提交、解码后及异常退出。
- [ ] 保留移动同分、起始重叠、静态道具顺序、物理后端、C04、选择和唯一穿越提交。游戏内路径保持关闭。

### Task8 partition-writes 续作（2026-12-13，历史）

[分区预查询、重入和写入交接](../../research/portal-official-rebuild/task5-partition-writes-progress.zh-CN.md)。预查询可移动分区实体，骨骼更新中的实体还可留在队列。本轮修复过滤时允许嵌套查询和读取中可重新绑定的问题。受控写入须等读取结束，更新完成才可重新绑定。普通与优化构建各通过 890 组提供器和 16 组参与者测试。真实宿主写入保护仍未证实。离线 pe-6B1E0794，游戏目录仍为 pe-6B1B8CFE，暂时无需进游戏。

- [x] 区分两域树访问、预查询更新、延迟队列和直接刷新。对照旧失败，核对完整查询重入、同一绑定的写入申请、读区退出和重新绑定。四种信号分别覆盖相同的 2,994 个配对读取位置。
- [ ] 下一项离线工作核对移动同分、起始重叠和静态道具顺序。保留原始射线、碰撞掩码和普通预测纠正。
- [ ] 核对两端写入前后、不可推迟更新、骨骼重排队及禁用重算时的真实保护。继续验证实际提交、解码后、异常退出及直接释放。保持物理后端、C04、选择和唯一穿越提交独立。游戏内路径保持关闭。

### Task8 movement-order 续作（2026-12-13，历史）

[移动命中顺序、接地和位置判定](../../research/portal-official-rebuild/task5-movement-order-progress.zh-CN.md)。已跳过全程阻挡后的多余道具回调。接地与位置检查可消费受控动态结果。81 组顺序对照中，交换道具和动态实体顺序会改变 20 组命中归属和 17 组移动条件。旧日志 24 个外层返回复现，均无命中。真实顺序和宿主保护仍待确认。离线 pe-6B1E0F3E，游戏目录仍为 pe-6B1B8CFE，暂时无需进游戏。

- [x] 核对 TERROR 走动与基础 Try、Step、Ground、Position 和 Stuck 分支。复现全程阻挡后的多余道具回调并修正。接通动态查询值，保留原始结果、完整身份和接地恢复值，回放真实无命中输入及受控阳性。
- [ ] 查明实际混合列表、组内访问和回退顺序，关联原始输入与两域身份。检查同一次过滤与裁切的顺序和完整性，保留原射线、掩码及重叠语义。实际消费者尚未替换。
- [ ] 继续双域写入和寿命保护、实际收发、异常退出、TraceEntity、物理后端、C04、参与者选择和唯一穿越提交。保留普通预测纠正。游戏内路径保持关闭。

### Task8 candidate-order 续作（2026-12-13，历史）

[候选顺序与原查询回放](../../research/portal-official-rebuild/task5-candidate-order-progress.zh-CN.md)。离线回放已区分普通混排、列表分组和越界回退。972 组受控对照中，80 组与固定道具优先的命中归属不同。旧射线配合模拟碰撞的 3,720 组里，744 组满足本地比较条件。真实列表、完整射线和出口顺序仍待取证。离线 pe-6B1E1511，游戏目录仍为 pe-6B1B8CFE，暂时无需进游戏。

- [x] 以受控值配对列表代次、越界嵌套调用和双域完整身份。核对原始返回、过滤、包围盒剔除和提前停止，复用命中合并逻辑。保留空过滤器和只查实体的首轮失败。
- [ ] 在同一场景和所有者借用期间分别提供不含道具的静态结果和逐件已归因的道具结果，核对同分、裁剪后移除首个阻挡、缺失过滤结果与中途撤销。不得重复调用过滤器。建立实际有序清单、完整射线、入口与出口的独立对应证据。
- [ ] 继续双域写入与寿命保护、实际收发、直接释放和异常退出、TraceEntity、物理后端、C04、参与者选择与唯一穿越提交。保留普通预测纠正。游戏内路径保持关闭。

### Task8 ordered-scene 续作（2026-12-13，历史）

[静态道具裁剪与同场景有序查询](../../research/portal-official-rebuild/task5-ordered-scene-progress.zh-CN.md)。两个方向均按各自门的前平面裁剪道具。现在可在同一次场景读取中先取得世界和引导几何，再按已经核对的顺序取得获准道具结果。用实采凸体和受控门位做了 2,166 次离线物理查询，部分裁剪后命中从 388 次降至 233 次。真实顺序、完整射线和出口覆盖仍待核实。离线 pe-6B1E1BC4，游戏目录保留 pe-6B1B8CFE，暂时无需进游戏。

- [x] 在构建快照时按门前平面裁剪道具，保留原始来源和已裁空记录。同一场景提供不含道具的静态结果和获准道具的单独命中，验证提前结束、缺少后续决定、回调重入和撤销。保留初次失败与两组斜切反例。
- [ ] 核对世界截短、终点舍入和穿过门洞时，完整射线需要哪些额外对象及过滤决定。区分两侧的候选顺序、来源、姿态和可见性，验证真实观察点和受保护的单次过滤。不得从普通查询补猜出口结果。
- [ ] 继续双域写入与寿命保护、实际收发、直接释放和异常退出、TraceEntity、物理后端、C04、参与者选择与唯一穿越提交。保留普通预测纠正。游戏内路径保持关闭。

### Task8 full-ray 续作（2026-12-13，历史）

[完整扫掠路径与过滤决定](../../research/portal-official-rebuild/task5-full-ray-progress.zh-CN.md)。界内列表复核原表，普通或回退查询另核对完整路径上的混排。1,860 组受控输入补齐证据后可比较，撤掉证据仍停止。200 对出口对照中，入口原返回相同，完整静态结果全部改变。实际触及门洞时，有序比较仍等待出口清单与过滤证据。离线 pe-6B1E221B，游戏目录保留 pe-6B1B8CFE，暂时无需进游戏。

- [x] 核对单侧世界截短与端点舍入后的候选和过滤义务，区分相同原表与重新收集的完整路径。保留短段、完整段、拒绝、漏项和出口变化反例，仅比较离线值。
- [x] 在受控场景中复用墙到墙与地面到墙的 200 对出口反例，在同一受保护场景中单独读取两侧模型。核对出口候选身份、姿态、可见性、顺序与获准来源，比较两侧同一对象、同分、起始重叠及途中撤销。保留完整玩家盒体。缺少独立证据时不能用入口或服务端清单补齐客户端出口。
- [ ] 核对实际全路径收集与单次过滤、两端写入排他与寿命、实际收发、删除、异常退出、TraceEntity、物理响应、C04、参与者选择和唯一穿越提交。保留原预测纠正。游戏内有序查询未开启。

### Task8 linked-order 续作（2026-12-13，历史）

[双侧有序碰撞比较](../../research/portal-official-rebuild/task5-linked-order-progress.zh-CN.md)。在同一场景中分开核对两侧道具、动态接触和过滤来源。200 对受控出口样本中，400 次结果与完整静态对照一致。600 次边缘障碍对照核实完整玩家盒体、远近顺序和拒绝决定。实际收集与过滤、两端写入排他和交付寿命仍开放。离线 pe-6B1E2924，游戏目录保留 pe-6B1B8CFE，暂时无需进游戏。

- [x] 复核独立身份、混排、过滤、重叠、可见性和取消的离线处理。在相同出口道具样本上另加近处、远处及明确拒绝的边缘盒体。保留缺证时不比较的路径。
- [x] 沿 BBox、辅助盒体与列表回退的源码调用链及既有记录核对收集、单次过滤和交还次序。列出哪些信息已经由原调用提供，哪些还需要独立证据。检查错序、早停、临时改动和重入。不能因离线重放通过就启动实机替换。
- [ ] 继续核对两端写入排他与寿命、实际交付、删除及异常退出，保留预测纠正。TraceEntity、物理响应、C04、参与者选择及唯一穿越提交仍开放。

### Task8 movement-filter 续作（2026-12-13，历史）

[移动查询和原始过滤决定](../../research/portal-official-rebuild/task5-movement-filter-progress.zh-CN.md)。12 份旧日志中有 134 次直接 BBox，同命令还使用列表，未见嵌套回退。动态诊断已停止在返回后重复调用非空过滤器。75,259 条移动记录核对了选路，仍缺原始过滤决定和收集顺序。离线 pe-6B1E3132，游戏目录保留 pe-6B1B8CFE，暂时无需进游戏。

- [x] 保留由实际调用位置确认的选路。动态诊断停用返回后的非空过滤器回调。将每次查询和过滤器寿命分开，通过离线事件检查阶段、次序、短路与原返回。外层日志和空场景对照分开计数。
- [ ] 优先核对列表辅助盒体的准备、成员顺序、世界区间、类型读取、拒绝、剔除与裁剪是否能由原执行完整提供。用同命令下直接 BBox 核对归属、失效、重入和提前返回。新增出口候选没有实际决定时继续停止，不能重调过滤器或抄用另一侧的决定。
- [ ] 分开核对两端写入保护、交付、预测发布、删除和异常退出。保留普通预测纠正、TraceEntity、移动消费、物理、C04、参与者选择和唯一穿越提交的验收条件。

### Task8 movement-observer 续作（2026-12-13，历史）

[移动列表、直接查询与未命中表面](../../research/portal-official-rebuild/task5-movement-observer-progress.zh-CN.md)。从旧日志选出 134 组混用列表和直接查询的移动。用列表轨迹估算边界，离线引擎重现了 1,050 次列表与 134 次直接选路。原准备范围、插入次序和过滤决定仍缺证据。直接查询只测到世界提前返回。离线 pe-6B1E3975，游戏目录保留 pe-6B1B8CFE，暂时无需进游戏。

- [x] 检查客户端、服务端列表的原生分配、分组、扩容、重置和释放。用受控成员与原生查询核对类型、世界截短、拒绝、边界剔除、裁剪和未命中表面。单列强制列表回退，保留独立进程异常。
- [ ] 核实直接查询进入分区所需的服务、归属、写入保护和释放顺序，再验证世界未提前返回时的成员遍历。保留原准备范围、跨类插入顺序及过滤器实际回调的独立观测要求，核对中止、重入和撤销。不能从最终命中倒推缺失的实体段，也不能重调过滤器。
- [ ] 两端保护、真实交付、预测纠正、TraceEntity、移动消费、物理、C04、参与者选择和唯一穿越提交仍需分别验证。缺少新增出口成员的决定时保持不可用。

### Task8 direct-partition 续作（2026-12-13，历史）

[直接查询、列表收集和落地判断](../../research/portal-official-rebuild/task5-direct-partition-progress.zh-CN.md)。连接受控缓存服务后，独立进程已能遍历目标引擎分区。复用了 134 条移动盒与 309 条位置检查输入，障碍由测试放置。另用原生盒查询构造 8 个列表，20 次地面查询通过。完整路径新遇到的角色缺少原过滤决定时保留原结果。两种构建的 1,687 行一致。离线 pe-6B1E5228，游戏目录保留 pe-6B1B8CFE，无需进游戏。

- [x] 独立进程中接通受控缓存与原生分区，核对双域直接查询、缩短段、独立完整段、回退归属、重入、撤销和接收者释放。使用分区盒查询与真实列表插入，核对受控的 Position 与四象限 Ground。
- [ ] 先确认有地图时的原始准备入参、BSP 叶、实体插入顺序、列表代次和重置及释放。核对原始世界结果、回调、裁剪与同一命令的绑定，逐项追踪 Step、Stuck 和 TraceEntity 的消费。无地图时禁止直接执行依赖地图根节点的准备入口。
- [ ] 仍需真实的双域写入保护、交付和预测、缓存寿命、重入退出、动态物理、C04、参与者选择与唯一穿越提交。完整路径出现没有决定的新角色时停止比较。保留普通预测纠正，不重调过滤器。

### Task8 movement-leaves 续作（2026-12-13，历史）

[移动列表的 BSP 准备与碰撞](../../research/portal-official-rebuild/task5-movement-leaves-progress.zh-CN.md)。已在独立进程走通地图与实体的完整列表准备。两张地图的 1,624 个受控范围各在客户端和服务端核对一次，刷体、地形编号和非实心标志全部一致。地形包围盒为离线重建。另验证了实际世界裁剪、角色过滤与列表复用。离线 pe-6B1E5FF0，游戏目录仍是 pe-6B1B8CFE，无需进游戏。

- [x] 用测试自有地图表、原生列表准备入口与独立遍历核对刷体、地形、非实心标志和实体分组。验证范围相切、队列、重置、扩容、释放后的拒绝、世界截短和过滤顺序，保留所有失败。
- [ ] 沿服务端和客户端 SetupMove 确认准备调用、玩家与命令的绑定及精确输入。区分站立 hull、移动速度上限、帧时长、实际台阶高度与输出步高。核对真实重置、释放、跨类顺序与逐件决定，不能从轨迹包围盒补填。追踪 Step、Stuck、TraceEntity 消费。
- [ ] 真实双域保护、缓存与实体寿命、交付和正常预测纠正、出口清单、动态物理、C04、参与者与唯一穿越提交仍需分别验证。游戏内路径保持关闭。

### Task8 movement-command 续作（2026-12-13，历史终点）

[移动命令、准备范围与选路](../../research/portal-official-rebuild/task5-movement-command-progress.zh-CN.md)。已核对两端准备、复用与释放路径。12 份日志中的 15,840 条命令复用了列表地址。两组准备参数都能解释 75,259 次查询选路，其中 12,828 条命令的准备范围不同。离线实现要求原始入参、当前命令和独立列表代次。pe-6B1E6A95 未部署，游戏目录仍为 pe-6B1B8CFE。

- [x] 对照实际两端模块，区分列表重置、命令清理与析构。以命令票据、独立代次和原始运动字段核对准备，并在同一命令内接入列表、直接与 Position 查询的离线比较。保留地址复用、重入与撤销失败。
- [ ] 追踪 Step、Stuck 和 TraceEntity 的实际消费者与返回语义，区分是否经过测试位置、玩家自身和其他对象。未记录的原始顺序与决定保持未知。
- [ ] 真实命令范围与原回调、对象和分区寿命、两端写入保护、交付与正常预测纠正、物理与 C04、参与判定、唯一穿越提交尚未通过。保持实时路径关闭。
