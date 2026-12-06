# C02：官方职责分组与薄边框构建实验

日期：2026-10-24；分支 `codex/portal-official-mechanism`。本轮为独立进程实验，未修改游戏碰撞、原 BSP 或部署 DLL。

**官方分组的离线查询链已通过本轮检查；同时发现并排除了一个会影响后续移植的构建路径差异。** `ConvexFromPlanes` 对官方 0.1 单位厚 tube 出现漏检和异常法线；换成已核对 L4D2 ABI 的 `ConvexFromConvexPolyhedron` 后，同一批几何/查询通过。不能因此宣布玩家穿越已实现，也不能将该反例泛化为所有 `ConvexFromPlanes` 输入都不可靠。

## 1. 本轮完成的范围

| 部分 | 实现与证据 | 边界 |
| --- | --- | --- |
| local world | 门前半空间裁剪，候选 mask 含玩家/怪物 clip | 合成有界 brush，不是完整地图提取 |
| local wall | 门后部分，保留不与洞相交的墙，将相交部分分为上下左右四片 | 未移植官方 float CPolyhedron 裁剪内核 |
| tube / hole | 四片薄边框与独立 hole detector，各自编译为 compound | hole detector 只决定远端查询资格，不能当门洞碰撞面 |
| remote world | 出口几何独立构建，用链接矩阵导出的 origin/QAngle 查询 | 远端动态实体、static prop、displacement 未包含 |
| 官方结果消费 | world→tube→wall→remote，保留 startsolid/allsolid 规则，实际 native 输出接已有值合同 | metadata 使用明确的测试 backbrush/entity 符号，不是完整游戏 surface 适配 |
| 地面辅助查询 | 实际完整 hull 与四象限查询；仅 ++ 象限支撑时，合同选择该象限并保留 full fraction/end | 未运行游戏 CategorizePosition 或真实 ground 状态更新 |

研究代码：[几何/分组](../../../tools/portal_group_geometry.py)、[输入与检查](../../../tools/portal_group_experiment.py)、[独立原生程序](evidence/collision_group_probe.cpp)。

官方依据为项目内 `Reference Code/portal-sdk-2013`，并非承诺其与零售 Portal 二进制逐位相同：

- `PortalSimulation.cpp:61–96`：常量和孔大小；`250–300`：hole detector；`352–390`：Source forward/left/up、链接 180° 翻转。
- `PortalSimulation.cpp:1835–2220`：候选范围、mask、world/wall 裁剪、四片墙与 tube；`2612–2660`：每个 polyhedron 先转 convex，再按职责一次合成 collide。
- `portal_util_shared.cpp:606–781`：分组结果选择；`portal_gamemovement.cpp:396–490`：ground 象限回退。
- `mathlib/polyhedron.cpp:201–240` 及 `public/mathlib/polyhedron.h`：外侧看顺时针、共享边及“终点”引用语义。

输入保持官方尺寸：world 前界 +0.1；wall 后界 −0.01；tube 深 1、后移 0.01、厚 0.1；孔半宽 32.1/半高 54.1；hole detector 半宽/高为 32/54 的 0.98 倍，前界 −0.5、后界 −500。候选 AABB 只做筛选，不冒充精确几何裁剪。

## 2. 构建反例与因果对照

| 批次 | 构建路径 | 实际结果 |
| --- | --- | --- |
| [run01](evidence/c02-groups-2026-10-24/run01/receipt.json) | planes，merge=0.01 | 125 样本/875 次查询；12 个 tube 点射线漏检，部分命中法线偏斜；其余场景检查通过 |
| [tube-recenter](evidence/c02-groups-2026-10-24/tube-recenter/receipt.json) | 仅将 tube 平面平移到门中心，查询用对应 origin | 仍 12 个漏检，具体侧面改变；单纯改坐标原点不足 |
| [polyhedron01](evidence/c02-groups-2026-10-24/polyhedron01/receipt.json) | 显式顶点/边/顺时针面 → slot8 | 原 125 样本全部通过；tube 法线回到门前向 |
| [planes-control](evidence/c02-groups-2026-10-24/planes-control/receipt.json) | 同一版原生程序切回 planes，原始输入不变 | 875 条 trace84 与 run01 **逐字节一致**，12 个漏检复现 |
| [polyhedron02](evidence/c02-groups-2026-10-24/polyhedron02/receipt.json) | slot8，增加出口非对称障碍与法线检查 | **157 样本、63 模型、1,099 查询、383 项检查全部通过** |

没有放宽原有 remote 对照阈值（fraction 0.002 / endpoint 0.05 / normal 0.01），也没有放宽 tube 的命中期望。新增 tube 前向法线检查让“命中了但形状不对”同样失败。原失败记录完整保留，单元测试同时消费失败与成功的原生记录。

目前证明的是：在本批数据及冻结版本上，构建入口改变足以消除反例。**没有进一步证明 planes 构建器内部是哪一次合并/三角化造成失真**；无需为主线修补这条与官方不同的构建路径。

## 3. L4D2 二进制接入证据

固定 `vphysics.dll` SHA-256：`fb67731de574e015cfcbd5c2544098f4a2305695bbcd3c529356bc22890323bf`。PE image base `0x10000000`。

- [独立 PE 字节检查](evidence/c02-groups-2026-10-24/vphysics-identity.json)：接口表 VA `0x1015f0b8`，slot8 指向 `0x10081be0`，返回 `ret 4`；旧 slot2/14/16/37 同时核验。
- [实际指令](evidence/c02-groups-2026-10-24/constructors.disasm)：slot8 读取 +4/+8/+12/+16 四个数组，+20/+22/+26 的计数；顶点步长 12、边/引用步长 4、面步长 16。输入 vptr 未被调用。原生程序用 static_assert 固定 28 字节布局，提供只读值结构，未伪造游戏实例生命周期。
- slot2 与 slot8 分别进入 `0x100c08a0` 和 `0x100c10a0`。两者均有 Source→IVP 坐标/单位变换，`0x1017d190` 为 float32 的 0.0254；不能把 source 单位与物理内部米制混用。
- REA 的目标专用 [seed](evidence/c02-groups-2026-10-24/rea-vphysics-seeds.tsv) 和 [调用计划](evidence/c02-groups-2026-10-24/rea-plan.json) 保留在证据目录；四个函数分析全部成功；[Evidence bundle](evidence/c02-groups-2026-10-24/rea-seeded/evidence.json)、[逐函数索引/限制](evidence/c02-groups-2026-10-24/rea-seeded/index.json) 与 [关闭记录](evidence/c02-groups-2026-10-24/rea-seeded/91-close.json) 已保存。seed 只建立已由 vtable/指令确认的函数入口，不是调试符号或独立 ABI 证明。

默认 REA 会话未自动识别入口；目标专用 seed 重建后成功。首次独立 REA 会话受 Windows 沙箱临时副本权限限制，获准后仅对静态分析重试，未改全局配置；失败日志保留于本轮 scratch。

原生进程在加载前验证 vphysics/tier0/vstdlib 身份，验证实际模块路径及接口地址；不加载 engine/client/server。所有模型由该进程创建并在最后释放。逐条检查 trace84 前后护栏和 Ray80 未改，63 次创建/释放平衡。调用平衡不等于分配器无泄漏或游戏回调生命周期证明。

## 4. 通过意味着什么

覆盖墙、地、天花板和非轴对齐门；入口与出口角度不同。每类有空出口/实心障碍、中心穿入、门中零长度占位、退回、四侧门框、四片 tube、洞外资格、出口重叠与终点。增加向出口左右/上下发散的查询，对单侧 post 的命中/空隙分别断言，避免对称障碍掩盖镜像错误。

远端 model pose 与独立烘焙进入口坐标的几何使用同一条原始 Ray；hull 保持世界轴对齐，未把 extents 当向量旋转。不是两个标签共享同一次查询。原始 word 差异仍保留在结果中，不宣称逐位相等。

四个 blocked 场景中，从出口障碍内部向外 sweep 仍出现 `startsolid=1/allsolid=1`，独立终点查询为空；如实交给官方选择合同，没有清除 flags。此类结果怎样影响真实 stuck/ground/movement，仍需后续实机链路验证。

**未证明**：游戏中玩家真的能在门面停住、代理不会拉回、客户端预测/服务端一致、真实地图全部几何和表面正确、感染者能阻挡，以及运行中的换图/门重建/引用释放安全。M2/C02 总门槛、C04、C05 均不整体升级。

## 5. 验证与资产保全

- [独立审查](evidence/c02-groups-2026-10-24/final-review.md)通过，未发现 Critical/Important/Minor 问题；审查者独立复验全套测试、生成输入、结果和 receipt 哈希。
- Python 全套 **85/85** 通过；新增分组/拓扑/记录检查 15 项，含实际 RED→GREEN 与失败原生记录回归。
- v142 x86 独立程序编译通过；唯一 C4324 警告来自有意对齐的护栏，检查包含尾部填充。
- [最终结果](evidence/c02-groups-2026-10-24/polyhedron02/result.json) 与 [receipt](evidence/c02-groups-2026-10-24/polyhedron02/receipt.json) 记录输入、源文件、EXE、目标模块和输出 SHA-256。最终 input digest：`8d25b63e88707f09a0687f516f143347013b74b34a3b43761ead130e6fac2620`。
- [保全核验](evidence/c02-groups-2026-10-24/preservation.json)：314 个冻结输入无变化；HEAD `bd6ae1b`，BSP 分支 `f32267b`，已部署 DLL SHA `727b01a7…81e114d` 均保持。未混合提交/清理既有工作。

运行方式（研究终端，不是游戏指令；RunName 必须全新）：

```powershell
& 'C:\Python314\python.exe' -m unittest discover -s tests -p 'test_*.py'
& 'docs/research/portal-official-rebuild/evidence/run-c02-group-probe.ps1' -GameBin 'J:\Games\Left 4 Dead 2 v2.2.4.3\bin' -RunName 'new-review-run'
```

## 6. 下一阶段入手点

1. **把本轮组装链承接到默认关闭的 C02 只读候选。** 明确采用已验证的 polyhedron→convex 路径；C++ 几何裁剪/拓扑需移植并回归，不能把本轮 Python 半空间内核当作官方数值内核已完成。
2. **接真实地图几何和来源元数据。** 门位固定后创建自有组，按双域原始 Ray 查询，记录命中职责/面/contents/surface；无法覆盖的 static prop、displacement、实体明确 unavailable，不能报告为空出口。仍不覆盖原查询返回。
3. **再做有目标的实测。** 准备完成后测试中心、四侧门框、出口障碍、ground 阳性、门中占位/退回和重建/换图；给测试者分阶段、带分号的指令与预期日志。当前无需重复旧采集。
4. **保留 C04/C05 独立关口。** 本轮自有模型寿命不替代玩家代理/过滤/反馈验证；出口感染者阻挡仍为首版必需。它们成立前不启用正式穿越回写，不回到清空 BSP。

本轮决策：保留 dirty 工作区而不混合提交；研究裁剪暂用显式数值内核，数值退化仍是移植关口；遇到 tube 反例后改用核对过的官方构建入口，保留失败路径和原验收标准。这些决策不改变最终玩家体验目标。
