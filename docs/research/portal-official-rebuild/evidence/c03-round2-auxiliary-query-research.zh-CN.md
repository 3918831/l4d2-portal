# C03 第二轮：绕过 BBox 的移动辅助碰撞查询

日期：2026-10-23（Asia/Hong_Kong）。范围：两份已保存的 C03 日志、其派生分析 JSON、本地参考源码、冻结 L4D2 模块的只读静态检查。没有启动游戏，没有修改探针、产品代码、原始日志或既有证据。

## 结论

**仅在 `TracePlayerBBox` 接入官方组合碰撞查询，会遗漏已经实际执行的自定义 hull、四象限地面测试和零位移位置测试。** 两份日志的 BBox→ListRay 覆盖均达到 100%，回答的是“已观察 BBox 的下游是否有引擎查询”，不能回答“所有玩家移动碰撞是否经过 BBox”。

本轮把先前“可能漏地面辅助查询”的源码推断推进为：**日志确有无 BBox 祖先的移动查询，冻结二进制确有独立的引擎调用入口，四象限与位置测试又能与参考源码的语义对照。** 仍未证明完整 C03 通过，也未证明 C02 的组合查询正确或 C04 的代理生命周期正确。

以下分别标注：**运行观察**＝已保存事件；**二进制事实**＝实际文件内的指令与表项；**源码语义推断**＝本地参考树与这些指令/事件的对应；**未知**＝本轮未恢复或未观察的行为。函数的语义名称不当作 L4D2 调试符号。

## 1. 输入与身份

两份手工保存的原始文件：

- [132829 / capture 1](<G:/Code_Project/Visual Studio 2022 Project/3918831/Github/l4d2-internal-base/TestLog/官方原理复刻测试/C03/2/portal_movement_probe_20261023_132829_23300_1.jsonl>)。
- [132931 / capture 2](<G:/Code_Project/Visual Studio 2022 Project/3918831/Github/l4d2-internal-base/TestLog/官方原理复刻测试/C03/2/portal_movement_probe_20261023_132931_23300_2.jsonl>)。

本报告选择读取 `.superpowers/analysis/c03-round2/` 下对应的 `*.analysis.json` 的 `queries`、`auxiliaryQueries` 和 `callers`。其中 `chain` 是**已观察阶段链**；它不列出未挂钩的中间函数，因此 `FullWalkMove→ListRay` 不能直接解释成源码层面的相邻函数调用。用户没有报告本轮主观卡顿；本报告也不由额外 query 数推断卡顿。

冻结模块位于 `J:/Games/Left 4 Dead 2 v2.2.4.3/left4dead2/bin/`，本次重新计算完整 SHA-256，与[既有 manifest](<G:/Code_Project/Visual Studio 2022 Project/3918831/Github/l4d2-internal-base/docs/research/portal-official-rebuild/evidence/c03-static-manifest.json>)一致：

| 模块 | SHA-256 |
| --- | --- |
| server.dll | `278a48dbc2668d6a9e826b3ba47ce798e343b46d4f8b26eda30e8ccc72f1d3dd` |
| client.dll | `d2553cca3a63bdd844864f5fee2c20a233ab19dee816463a90857b95309982a2` |

两模块 preferred image base 都是 `0x10000000`。下文地址均为 **RVA**；反汇编文本中的绝对地址需减去此 base。caller 是引擎调用之后的返回地址，通常不是函数入口。

按 research / reverse-engineer-anything 技能执行。REA `open_binary` 只确认了 server.dll 的 PE/x86 身份及上述 SHA，随后关闭；没有使用 REA 伪代码作为证据。新的指令证据由既有 `I:/MinGW/bin/objdump.exe -d -Mintel` 读取原文件生成：[服务端](<G:/Code_Project/Visual Studio 2022 Project/3918831/Github/l4d2-internal-base/docs/research/portal-official-rebuild/evidence/c03-round2-aux-server.disasm>)、[客户端](<G:/Code_Project/Visual Studio 2022 Project/3918831/Github/l4d2-internal-base/docs/research/portal-official-rebuild/evidence/c03-round2-aux-client.disasm>)。额外的上游/循环片段仅作为指定调用点的上下文，不用于声称完整函数边界或完整调用图。

## 2. 运行观察：BBox 之外的实际移动查询

表中计数格式为 capture 1 / capture 2；除明确标出的 command-only 部分外，均有 ProcessMovement 祖先且没有 BBox 祖先。

| 引擎种类与 caller（server / client） | 两次保存的计数 | 已观察链与输入特征 |
| --- | --- | --- |
| ListRay `f5777 / ff507` | 每端 `1536 / 1299` | 分布于 PlayerMove、FullWalkMove、WalkMove；横向 extents 为 `(16,16)`；不全是地面查询，包含水平及上下移动 |
| ListRay `f5191 / 101011` | 每端 `42 / 60` | 全部在 FullWalkMove 内；横向 extents `(8,8)`，几乎精确向下 2 单位 |
| ListRay `f5268 / 1010e8` | 每端 `42 / 60` | 同上，第二个子 hull |
| ListRay `f533a / 1011ba` | 每端 `42 / 60` | 同上，第三个子 hull |
| ListRay `f540f / 10128f` | 每端 `42 / 60` | 同上，第四个子 hull |
| EngineRay `f5835 / ff655` | server `20 / 17`；client `0 / 2` | 全部在 PlayerMove 内；全部 delta `(0,0,0)`；横向 extents `(16,16)` |
| EngineRay `3d3f1 / 64e61` 的 movement 部分 | 每端 `30 / 38` | PlayerMove / FullWalkMove；既有零位移也有扫掠，不能仅由这个共享 caller 唯一命名用途 |
| EngineRay `2a7cf9 / —` | server `248 / 362` | 全部在 FullWalkMove 内；非零 delta；横向 extents `(16,16)`，绝大多数 z extents 为 `27.5` |

`server+3d3f1` 的**总计**是 `33 / 42`，还含 `3 / 4` 条只有 Command 祖先的查询（mask `33636875`）。其 movement 部分及上表其他行的 mask 均为 `33638923`。客户端该 caller 总计恰为 movement 的 `30 / 38`。不能把服务端的总数与客户端的 movement 数混用。

`f5777 / ff507` 的阶段分布两端相同：capture 1 是 FullWalkMove 直接阶段 `569`、WalkMove `967`；capture 2 是 PlayerMove `4`、FullWalkMove 直接阶段 `418`、WalkMove `877`。这说明同一 helper 被多个场景复用，**不能把所有 `f5777` 事件统一命名为 CategorizePosition**。

四象限的 4 个 caller 在各端每份保存中都各出现 `42 / 60` 次，extents 为 `(8,8,27.5)` 或 `(8,8,35.5)`。本次这些查询的结果均没有同时满足 `entity != 0 && normal.z >= 0.7`。这与 helper 连续尝试后续象限相符，不能外推为四象限通常不会提供有效地面。

可复核的 capture 1 样本：`seq=7` 的 server `f5777` 是 FullWalkMove 下的向下 24 单位 hull，extents `(16,16,33.5)`，最终命中地面；`seq=3835` 的 `f5191` 是 FullWalkMove 下向下约 2 单位的 `(8,8,27.5)` 子 hull；`seq=12` 的 `f5835` 是 PlayerMove 下的零位移 `(16,16,35.5)` 位置测试。三者均没有 BBox 祖先。

## 3. 二进制事实与源码语义对照

### 3.1 自定义 hull helper：server `f5700` / client `ff490`

**二进制事实：** 两端函数接收调用者提供的 start、end、mins、maxs、mask、filter、trace，构造 Ray 后检查 GM 中的列表对象，再直接分派 EngineTrace。没有调用前一轮已确认的 BBox 入口（server `f5630` / client `ff3c0`）。

| 指令位置 | server | client |
| --- | --- | --- |
| 构造 Ray 的调用 | `f5735` | `ff4c5` |
| 读取列表对象 | `f573a: [esi+7cc]` | `ff4ca: [esi+748]` |
| 列表对象 slot3 / AL 检查 | `f5746–f5751` | `ff4d6–ff4e1` |
| EngineTrace slot8 调用 → 返回 | `f5775 → f5777` | `ff505 → ff507` |
| slot5 fallback 调用 → 返回 | `f579c → f579e` | `ff52c → ff52e` |
| 栈清理 | `ret 1c` | `ret 1c` |

**源码语义推断：** 这与 [CGameMovement::GameMovementTraceHull](<G:/Code_Project/Visual Studio 2022 Project/3918831/Github/l4d2-internal-base/Reference Code/CSGO-Source-Code/cstrike15_src/game/shared/gamemovement.h:327>) 的任意 hull + `CanTraceRay` 双路结构吻合。L4D2 上游静态直调点至少包括 server `f725e`、`f9170`，全文件反汇编检索还能找到多处派生移动函数中的直调；本轮没有把每个上游全部命名。

**接入含义：** 该 helper 已执行列表查询，不受 BBox 包装覆盖。上表的 slot5 fallback 在本轮没有出现，仍是该 helper 的真实可能路径。不能因为当次采集只走列表，就只改 slot8 分支；mins/maxs 必须保留调用者输入，不能统一替换成完整站立 hull。

### 3.2 四象限地面 helper：server `f50b0` / client `100f30`

**二进制事实：** 两端同一函数内，先保存 trace 的 fraction 与 endpos；分别把 XY mins/maxs 与零比较，生成四组子 hull；每组都重复“列表对象非空且 slot3 返回 true → EngineTrace slot8，否则 slot5”；命中实体后检查 trace 法线 z 是否达到阈值，可提前退出；最后在 bool 参数要求时恢复原 fraction/endpos。第三组使用固定 `0.7` 常量比较的形态也与参考源码一致。

| 象限（源码语义） | server slot8 返回 / slot5 返回 | client slot8 返回 / slot5 返回 |
| --- | --- | --- |
| −x, −y | `f5191 / f51ad` | `101011 / 10102d` |
| +x, +y | `f5268 / f5284` | `1010e8 / 101104` |
| −x, +y | `f533a / f5356` | `1011ba / 1011d6` |
| +x, −y | `f540f / f542b` | `10128f / 1012ab` |

例如 server `f518f` 通过 `[EngineTrace vtable+20]` 调用后返回 `f5191`；fallback `f51ab` 通过 `+14` 调用后返回 `f51ad`。server `f5436–f545f` 的可选恢复写回原 fraction/endpos，client 对应 `1012b6` 起。helper 入口没有 BBox 递归调用；本轮四组运行 caller 与这四个 slot8 返回点逐个对应。

**源码语义推断：** 完整结构匹配 [TracePlayerBBoxForGround 与 DoTrace](<G:/Code_Project/Visual Studio 2022 Project/3918831/Github/l4d2-internal-base/Reference Code/CSGO-Source-Code/cstrike15_src/game/shared/gamemovement.cpp:4028>)。该源码明确用于主 hull 找到陡面等情况下，尝试寻找可站立平面；[CategorizePosition 的调用](<G:/Code_Project/Visual Studio 2022 Project/3918831/Github/l4d2-internal-base/Reference Code/CSGO-Source-Code/cstrike15_src/game/shared/gamemovement.cpp:4238>)还解释了为何要保留主查询的 fraction/endpos，避免把玩家拉到倾斜墙面的错误位置。对 L4D2 的精确上游派生函数名称本轮保留未知，FullWalkMove 阶段足以证明其移动相关性。

**官方 Portal 参照：** [TracePlayerBBoxForGround2](<G:/Code_Project/Visual Studio 2022 Project/3918831/Github/l4d2-internal-base/Reference Code/portal-sdk-2013/src/game/shared/portal/portal_gamemovement.cpp:397>)独立读取玩家 portal environment，对每个象限选择 Portal trace 或普通 trace；它不依赖覆盖 `CPortalGameMovement::TracePlayerBBox` 来自动获得此语义。其地面分类调用在同文件 `541` 行。

**接入含义：** 必须覆盖独立 ground helper 或其经确认的实际查询分派。组合 trace 也必须维持地面 helper 的提前退出及 fraction/endpos 恢复规则，不能把四个象限误当成四次完整玩家移动，不能丢掉半宽 hull。

### 3.3 零位移位置测试：server `f57b0` / client `ff5d0`

**二进制事实：** 两端从 GM 虚方法取 mins/maxs，并将**同一个 pos 指针压入两次**构造 Ray（server `f57e5–f57ed`，client `ff605–ff60d`）；取 filter 与 solid mask 后直接调用 EngineTrace slot5，返回 `f5835 / ff655`。之后检查结果 contents 与实体，返回其 handle 或 `ffffffff`。函数内无 BBox 调用，也无列表分支。

用既有只读 `inspect_pe.py::PE` 再核对静态表项：server GM vtable `68d66c` 的 slot61 指向 `f57b0`；client GM vtable `5bdb44` 的 slot61 指向 `ff5d0`。这只是冻结表项事实，不是对未来 hook ABI 或任意运行对象的额外授权。

**源码语义推断：** 与 [CGameMovement::TestPlayerPosition](<G:/Code_Project/Visual Studio 2022 Project/3918831/Github/l4d2-internal-base/Reference Code/CSGO-Source-Code/cstrike15_src/game/shared/gamemovement.cpp:939>) 的“pos→pos、完整玩家 hull、检查 solid contents 与实体并返回 handle”一致。[CheckStuck](<G:/Code_Project/Visual Studio 2022 Project/3918831/Github/l4d2-internal-base/Reference Code/CSGO-Source-Code/cstrike15_src/game/shared/gamemovement.cpp:3765>)会调用这个接口，且 PlayerMove 的卡住检测会影响是否提前停止移动（同文件 `5016–5029`）。因此应把它列为卡住/占位语义的接入要求；但当前只有 PlayerMove 阶段观察，**不能把每条零位移事件的精确上游都标成已观察 CheckStuck**。

客户端调用较少不能直接解释为预测错误。参考源码的 CheckStuck 有 `CLIENT_DLL` / `cl_pred_checkstuck` 开关，以及 PlayerMove 的间隔检查；本轮没有恢复对应 L4D2 条件和实际 cvar，因此原因仍未知。

**官方 Portal 参照：** [CPortalGameMovement::TestPlayerPosition](<G:/Code_Project/Visual Studio 2022 Project/3918831/Github/l4d2-internal-base/Reference Code/portal-sdk-2013/src/game/shared/portal/portal_gamemovement.cpp:714>)**明确改为**调用 Portal BBox `TracePlayerBBox(pos,pos,...)`，注释说明要复用 Portal 特殊 trace；还有 portal collision object 的 startsolid 处理。L4D2 冻结版本并没有自动执行这一改接。若只改现有 BBox，原位置测试仍走普通世界查询。

### 3.4 其余 movement EngineRay：覆盖需求成立，精确名称保留

**二进制事实：** server `3d390` / client `64e00` 是接收任意 hull 与过滤参数、构造 filter 再直接调用 slot5 的 wrapper，返回 `3d3f1 / 64e61`。结构类似 [UTIL_TraceHull(ignore,collisionGroup)](<G:/Code_Project/Visual Studio 2022 Project/3918831/Github/l4d2-internal-base/Reference Code/CSGO-Source-Code/cstrike15_src/game/shared/util_shared.h:373>)。作为共享 wrapper，它的直接 caller 地址只标识包装层；同一个包装层既在 Command 中也在移动阶段使用，不足以区分蹲起、地面、占位或其他业务。

server `2a7cf7` 则在一个局部循环里直接通过 EngineTrace slot5 调用，返回 `2a7cf9`，之前构造 hull Ray，之后检查 allsolid/startsolid、fraction 与 normal；附近可见 `cmp eax,1e` 的循环界限。**这些实际扫掠位于 FullWalkMove 中且没有 BBox 祖先**，已足够使其成为未来拦截范围的一部分。本轮没有完整恢复该函数身份和整个求解器，不将它直接命名为 TryPlayerMove、StepMove 或某个特感专用功能。

对于这些 wrapper/循环，下一轮应从经验证的移动阶段和直接上游补语义边界，不能把全局同地址的所有 Command 查询都纳入 Portal 玩家碰撞，也不能因为尚未命名而排除已证实的 movement 部分。

## 4. 最小下一道 gate

本研究不要求为所有 Command 查询命名，也不阻止已完成的 BBox 基线关联子项收口。可以继续推进 C02 的**同一调用生命周期内只读对照**；其样本选择与未来官方组合碰撞接入范围应至少带上以下约束，不能将 BBox 覆盖率替代整个移动接入面的覆盖率：

1. 明确三类入口的两端身份和参数契约：任意 hull helper、四象限 ground helper、零位移 TestPlayerPosition；保留它们的 slot8/slot5 两路以及 filter、mask、mins/maxs、最终 trace 语义。
2. 对后续对照所选的辅助查询补经静态核验的阶段/上游归属；优先 ground 与 stuck，再解释 generic wrapper 的 movement 部分和 server `2a7cf9`。精确命名不要求一次覆盖全部调用者；若需要新的只读探针，应继续先验证实际对象、模块全 hash、入口及 ABI。
3. 接入设计必须解释列表适用空间。入口侧缓存的 leaf/entity list 不能不经适用性判断就拿去查询 Portal 出口空间；要说明出口侧列表如何准备/失效，或经确认的安全 fallback 如何执行。[前轮缓存研究](<G:/Code_Project/Visual Studio 2022 Project/3918831/Github/l4d2-internal-base/docs/research/portal-official-rebuild/evidence/c03-round1-query-path-research.zh-CN.md:1>)已有源码依据，本轮没有新增列表内部读取。
4. 已有两份保存可继续作为这些辅助查询的阶段/command 基线，无需为重复证明本轮发现而重采相同场景。后续 C02 对照和正式语义接入分别验收组合查询输出、列表空间契约与预测状态；阶段覆盖、查询覆盖和碰撞等价分开判定。

**本轮可作出的 gate 决定：BBox-only 接入范围不充分，ground / 位置测试等辅助路线必须纳入设计。** 本轮不能作出的决定：全部移动语义已经恢复、Portal 碰撞已与官方等价、C03/C02/C04 已整体通过。
