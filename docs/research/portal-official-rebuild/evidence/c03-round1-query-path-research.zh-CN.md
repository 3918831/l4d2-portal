# C03 第一轮：BBox 下缺少 TraceRay 子事件的查询路由证据

日期：2026-10-22（Asia/Hong_Kong）。范围：本地源码、已冻结 L4D2 二进制的只读静态检查；不修改产品代码、不调用游戏运行时接口。

## 结论与证据等级

**当前 C03 只观察 EngineTrace 的 slot5 `TraceRay`，而冻结版本的客户端、服务端 `TracePlayerBBox` 都存在另一条 slot8 查询路径。** 这不是仅根据参考源码猜测：两端实际 BBox 函数里都能直接看到“缓存指针及其可用性检查 → slot8 / slot5 二选一”的分支；日志里少数 BBox→EngineRay 的返回地址，恰好对应 slot5 分支后的地址。

因此，大量完整 BBox 事件没有 EngineRay 子事件，并不意味着没有执行碰撞查询。它与未覆盖的叶片／实体列表查询路径高度一致。**仍需补 slot8 的运行时只读观察，才能把每一次缺失事件实际归属到该路径，不能把推断数量写成已采到的数量。** 目前不能宣布实际碰撞查询覆盖闭环。

## 1. 当前探针真正覆盖的入口

- `src/Portal/PortalMovementProbe.cpp:54` 的 `EngineRay` 记录原函数前后的 Ray/trace；`:78–85` 只核验 EngineTrace slot5，另一新增目标为服务端 ProcessMovement slot1。没有 slot8 观察入口。[探针实现](<G:/Code_Project/Visual Studio 2022 Project/3918831/Github/l4d2-internal-base/src/Portal/PortalMovementProbe.cpp:54>)
- `src/Hooks/GameMovement/CCSGameMovement.cpp:718–725` 的 BBox 作用域包围真正的 original 调用，因此从 BBox 内执行的引擎查询可以继承其上下文；`:1165–1171` 显示客户端 BBox 已挂钩，但 Categorize/Try/Step 尚未挂钩。[BBox 作用域](<G:/Code_Project/Visual Studio 2022 Project/3918831/Github/l4d2-internal-base/src/Hooks/GameMovement/CCSGameMovement.cpp:718>)
- SDK 明确同时声明 `TraceRay`、`SetupLeafAndEntityListRay`、`SetupLeafAndEntityListBox`、`TraceRayAgainstLeafAndEntityList`；不能以只有一种引擎查询入口为前提。[SDK 接口](<G:/Code_Project/Visual Studio 2022 Project/3918831/Github/l4d2-internal-base/src/SDK/L4D2/Interfaces/EngineTrace.h:194>)

## 2. 冻结 L4D2 二进制的直接证据

本次重新读取文件并核对 SHA-256，与 C03 的冻结 manifest 一致。三个 PE 的 preferred image base 均为 `0x10000000`；下表全部使用 RVA，不是 ASLR 后运行地址。

| 模块 | SHA-256 |
| --- | --- |
| engine.dll | `677bbdc3430879a3c2bf25bd3a181791f2286e540260c946425746456cd3ce2f` |
| server.dll | `278a48dbc2668d6a9e826b3ba47ce798e343b46d4f8b26eda30e8ccc72f1d3dd` |
| client.dll | `d2553cca3a63bdd844864f5fee2c20a233ab19dee816463a90857b95309982a2` |

已有身份记录：[c03-static-manifest.json](<G:/Code_Project/Visual Studio 2022 Project/3918831/Github/l4d2-internal-base/docs/research/portal-official-rebuild/evidence/c03-static-manifest.json:1>)。本次使用同目录 `inspect_pe.py::PE` 读取表项，使用 `I:/MinGW/bin/objdump.exe -d -Mintel` 从函数入口连续反汇编。

| 证据位置 | 服务端 | 客户端 |
| --- | --- | --- |
| BBox 函数入口 | `0xf5630` | `0xff3c0` |
| 读取非空检查对象 | `0xf5684: mov ecx,[esi+0x7cc]` | `0xff414: mov ecx,[esi+0x748]` |
| 调该对象 slot3，检查 AL | `0xf5693–0xf569e` | `0xff423–0xff42e` |
| 成功分支读取 EngineTrace slot8 | `0xf56ab: mov edx,[edx+0x20]` | `0xff43b: mov edx,[edx+0x20]` |
| slot8 调用 / 返回地址 | `0xf56c2 / 0xf56c4` | `0xff452 / 0xff454` |
| 空指针或 AL=false 的分支读取 slot5 | `0xf56d1: mov eax,[eax+0x14]` | `0xff461: mov eax,[eax+0x14]` |
| slot5 调用 / 返回地址 | `0xf56e1 / 0xf56e3` | `0xff471 / 0xff473` |
| 函数栈清理 | `0xf56fa: ret 0x14` | `0xff48a: ret 0x14` |

这证明**二进制存在并选择两条真实引擎调用路径**。将对象称为 `m_pTraceListData`、slot3 称为 `CanTraceRay`，是依据下一节源码语义对照的命名；未在运行时解引用该对象，也没有据此授权直接复用上述 GM 偏移。

主分析统计中的 EngineRay caller `server+0xf56e3` / `client+0xff473` 与表中的直接 slot5 返回位置精确一致。这是少数已采样 BBox→TraceRay 的实际路由证据。未采样的 slot8 返回位置预计为 `server+0xf56c4` / `client+0xff454`，应作为下一轮观察项。

EngineTrace 的两个已冻结表 `engine+0x3873fc`（server）、`engine+0x387474`（client）在文件中均为：

| slot | 两个表共同的函数 RVA | 接口语义 |
| --- | --- | --- |
| 5 | `0x179760` | TraceRay，当前已观察 |
| 6 | `0x177d60` | SetupLeafAndEntityListRay，未观察 |
| 7 | `0x177da0` | SetupLeafAndEntityListBox，未观察 |
| 8 | `0x17a240` | TraceRayAgainstLeafAndEntityList，未观察 |

slot8 的连续反汇编还显示：函数先计算并比较边界；超出时在 `0x17a319` 读取自身 slot5，`0x17a323` 调用，返回地址 `0x17a325`；普通路径继续实际查询，最后 `0x17a720: ret 0x14`。因此下一版需保留“列表查询内部又 fallback 到 TraceRay”的父子关系，不能把两个事件当两次独立玩家查询。

复核命令（纯文件读取）：

```powershell
& 'I:\MinGW\bin\objdump.exe' -d -Mintel --start-address=0x100f5630 --stop-address=0x100f56fd 'J:\Games\Left 4 Dead 2 v2.2.4.3\left4dead2\bin\server.dll'
& 'I:\MinGW\bin\objdump.exe' -d -Mintel --start-address=0x100ff3c0 --stop-address=0x100ff48d 'J:\Games\Left 4 Dead 2 v2.2.4.3\left4dead2\bin\client.dll'
& 'I:\MinGW\bin\objdump.exe' -d -Mintel --start-address=0x1017a240 --stop-address=0x1017a723 'J:\Games\Left 4 Dead 2 v2.2.4.3\bin\engine.dll'
```

## 3. 源码解释及其边界

本节中的 CSGO/Portal 参考树是本地源码参照，不代表与 L4D2 二进制逐行相同。

1. **缓存的是查询候选集合，不是直接复用旧的最终 trace。** `CGameMovement::SetupMovementBounds` 重置或分配 `m_pTraceListData`，根据速度、最大速度、帧时长、站立 hull、台阶高度扩展边界，再调用 `SetupLeafAndEntityListBox`。引擎收集该边界内的 BSP 叶片和实体。`TracePlayerBBox` 仍然为本次起终点构造 ray，并在 `CanTraceRay` 成功时使用列表查询，否则使用 TraceRay。[移动边界](<G:/Code_Project/Visual Studio 2022 Project/3918831/Github/l4d2-internal-base/Reference Code/CSGO-Source-Code/cstrike15_src/game/shared/gamemovement.cpp:1284>)、[BBox 双路选择](<G:/Code_Project/Visual Studio 2022 Project/3918831/Github/l4d2-internal-base/Reference Code/CSGO-Source-Code/cstrike15_src/game/shared/gamemovement.h:308>)、[列表准备](<G:/Code_Project/Visual Studio 2022 Project/3918831/Github/l4d2-internal-base/Reference Code/CSGO-Source-Code/cstrike15_src/engine/enginetrace.cpp:1793>)。

2. **列表查询包含真正的世界与实体碰撞。** `TraceRayAgainstLeafAndEntityList` 自身也检查边界并可 fallback TraceRay；通常先 `CM_BoxTraceAgainstLeafList`，再根据 filter 裁切静态道具和实体，合并 trace。[引擎列表查询](<G:/Code_Project/Visual Studio 2022 Project/3918831/Github/l4d2-internal-base/Reference Code/CSGO-Source-Code/cstrike15_src/engine/enginetrace.cpp:1817>)、[实体结果合并](<G:/Code_Project/Visual Studio 2022 Project/3918831/Github/l4d2-internal-base/Reference Code/CSGO-Source-Code/cstrike15_src/engine/enginetrace.cpp:1897>)。因此后续官方门环境若在另一个空间查询出口，不能直接无条件复用入口侧候选列表；需要明确列表适用空间及其失效／重建语义。此处是重构约束，不是要求本轮修改缓存。

3. **仅观察 BBox 也可能漏掉地面等辅助查询。** 参考树的 `GameMovementTraceHull` 和地面 `DoTrace` 同样选择列表或普通 TraceRay；地面四象限测试不需要递归经过虚函数 BBox。Portal 参考实现也在陡坡判定中调用独立 `TracePlayerBBoxForGround2`，由它按门环境选择 Portal trace；其 `TracePlayerBBox` 本身使用 `UTIL_Portal_TraceRay_With` 并有后续 portal-entity 校正。[辅助 hull](<G:/Code_Project/Visual Studio 2022 Project/3918831/Github/l4d2-internal-base/Reference Code/CSGO-Source-Code/cstrike15_src/game/shared/gamemovement.h:327>)、[ground DoTrace](<G:/Code_Project/Visual Studio 2022 Project/3918831/Github/l4d2-internal-base/Reference Code/CSGO-Source-Code/cstrike15_src/game/shared/gamemovement.cpp:4028>)、[Portal ground](<G:/Code_Project/Visual Studio 2022 Project/3918831/Github/l4d2-internal-base/Reference Code/portal-sdk-2013/src/game/shared/portal/portal_gamemovement.cpp:533>)、[Portal BBox](<G:/Code_Project/Visual Studio 2022 Project/3918831/Github/l4d2-internal-base/Reference Code/portal-sdk-2013/src/game/shared/portal/portal_gamemovement.cpp:682>)。L4D2 各具体 caller 仍需单独映射，不能直接套用这些函数名。

4. **NativeRay=0 不等于世界没有碰撞，也不证明 VPhysics 通路不存在。** 当前原生观察入口为 vphysics slot36，`:161` 的原生 Scope 直接继承已有 command/BBox 上下文，故缺少 slot8 Scope 本身不会使其被自动丢弃。源码中世界 BSP 分别走 `CM_BoxTrace` / `CM_BoxTraceAgainstLeafList`；`physcollision->TraceBox` 是 `ClipRayToVPhysics` 等针对具体模型的分支。测试中的世界碰撞无需保证调用该原生入口。[当前原生 Scope](<G:/Code_Project/Visual Studio 2022 Project/3918831/Github/l4d2-internal-base/src/Portal/PortalPhysicsProbe.cpp:161>)、[普通世界路径](<G:/Code_Project/Visual Studio 2022 Project/3918831/Github/l4d2-internal-base/Reference Code/CSGO-Source-Code/cstrike15_src/engine/enginetrace.cpp:2834>)、[VPhysics 模型路径](<G:/Code_Project/Visual Studio 2022 Project/3918831/Github/l4d2-internal-base/Reference Code/CSGO-Source-Code/cstrike15_src/engine/enginetrace.cpp:1115>)。C02 的模型查询适用性与 C04 代理生命周期仍需分别补证，不应为得到非零 NativeRay 而要求测试者寻找可推动道具。

## 4. 建议的最小下一步

1. **先补 C03 的 slot8 只读观察。** 沿用模块全 hash、真实对象表项和入口指纹核验，新增独立事件种类，记录原样输入 ray、mask、filter、trace-list 指针、最终 trace、caller、command/root/parent；不关闭缓存、不修改查询、不修改 BSP。两端表项同址不意味着运行对象相同，记录 actor/self 并按现有 domain 区分。
2. 解析器以“每条 BBox 是否有 slot5 或 slot8 后代”为覆盖度；明确 `slot8→slot5` fallback 的嵌套去重；对未经过 BBox 的引擎查询按 caller 汇总。先完成客户端 Categorize/Try/Step 的静态身份核验，再补阶段名称，避免把仅名称未覆盖误判成无移动查询。
3. 需要解释列表准备／复用时，再针对 slot7 加入轻量观察，用同一 trace-list 地址与 ProcessMovement 关联。不要第一步便读取私有列表数组或修改 `m_pTraceListData` 偏移。
4. 用一次短的站立、走动、跳落、蹲走、贴墙／台阶采集验证：主干应形成 `Command→ProcessMovement→阶段→BBox→ListRay/TraceRay`；列表路径的直接返回地址应命中上表，辅助查询可从阶段直接进入引擎。其结果用于确定官方组合查询的接入面。只有解释剩余无引擎后代的 BBox、辅助 ground/stuck 查询及身份/预测差异后，再推进修改碰撞语义。

本研究不把列表入口补齐等同于玩家代理生命周期通过，也不把现有默认场景中的两个 domain 查询数接近等同于预测一致性。C04 保留独立验收。
