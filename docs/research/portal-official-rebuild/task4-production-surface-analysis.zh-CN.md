# Task 4：第 84 号 brush 表面属性拒绝（2026-12-09）

本次 `pe-6B1952C5` 定向采集已经完成。已把 `collection-unavailable` 缩小到蓝门第 84 号 brush 的 `brush-metadata / surface-unavailable`；并确认实现把宿主允许的表面属性 `-1` 错当成读取失败。代码现已修正这一合同错误。**本次旧日志没有失败面的原始属性值，尚不能断言它就是这次失败的唯一原因，也不能称生产查询已经跑通。** 下一候选见[具体步骤](task4-production-surface-candidate.zh-CN.md)。

## 实际运行证据

先归档后解析；[归档回执](evidence/task4-production-diagnostics-2026-12-09/archive.json)记录原件与副本一致。原始文件保存在 `.superpowers/artifacts/task4-production-diagnostics-2026-12-09/raw/`，未覆盖以前采集。

| 项目 | 结果 |
| --- | --- |
| JSONL | `PortalProduction_20261209_133354_53272_1.jsonl`，16,312 bytes，SHA `6436a71e10538cd473c65cb844659bdb66edcbcf12aeac23e9db9c617baf4f2c` |
| traversal | 362,299 bytes，SHA `ae012f9f71b5f66e623d4108e25d41288577880b1c6bd974fee52b6940cfd316`；生产状态已能落盘 |
| 场景 | `c2m1_highway`，mapGeneration 5 / pair 1；蓝 `[901.875,3679.46875,-913.96875]`、橙 `[1081.3125,3679.46875,-913.96875]`，均 `[0,-90,0]` |
| 资产与校准 | 四份挂载资源身份、两色 checksum/骨骼观测通过；共享值已准备，placement 未启用 |
| brush | 可用 2,053，蓝侧选中 71；146、193、378、1121、340、80 的读取和 Make 完成；84 的表面读取失败 |
| 未执行部分 | 生产 queries=0、models=0、extractions=0；无 poison，restartRequired=false；未接管 movement、未写 BSP |

[解析结果](evidence/task4-production-diagnostics-2026-12-09/analysis.json)保留全部缺失项。用户本次反馈仅“已完成”；上次“贴地正常”仍属主观历史证据，不能代替本轮未执行的查询。

## 源码与冻结二进制合同

沿用参考提交 `c6e36f88f0ce10ee115451060d56d3efe0b46c82` 和已核实的 `engine_inc.vpc → cmodel_bsp.cpp` 活跃路径。

- 新树 `src/engine/cmodel_bsp.cpp:395–459`：`CMod_LoadTextures` 从材质 `$surfaceprop` 查询并直接赋给 `csurface_t.surfaceProps`，没有将负值拒绝或归零。旧树 `src/public/cmodel.h:50–54` 也声明为 signed short；Portal 的完整 trace 继续携带该字段，不能以类型同名推断新版 ABI。
- 已有冻结 engine 加载器 RVA `150ea0` 的 [REA](evidence/task4-static-production-2026-12-08/engine-boundaries.json)，记录 `ev_1b8888277dc9138b4fc7c2d4aae094de4b5d369ba8063e4538d41eb2b1a8dc19`，直接把查询返回低 16 位写入 surface `+4`。此前 8-byte surface 布局、箱形面顺序继续有效。
- 新增冻结 vphysics SHA `fb67731de574e015cfcbd5c2544098f4a2305695bbcd3c529356bc22890323bf` 的 [REA 完整证据](evidence/task4-production-diagnostics-2026-12-09/vphysics-surface-evidence.json)：`VPhysicsSurfaceProps001` factory RVA `92360` 返回全局对象，ctor RVA `93a80` 写入 vtable RVA `15ff90`。槽 3/4/5 对应 RVA `92e40/92740/92840`，与公共接口所列职责相符。
- `GetSurfaceIndex` 无匹配且 auto-create 关闭时，在 `10092fd3` 执行 `OR EAX,ffffffff` 后返回。Ghidra 伪代码误呈 void，必须复用 `read_function_instructions` 的完整指令证据 `ev_35962603a5a543347fdb73258e9b87b6e5ecfb4815bf01d156e568c11f31811b`，不能从伪代码丢失的返回值下结论。
- `GetSurfaceData(-1)` 和 `GetPhysicsProperties(-1,...)` 回退到默认记录，ctor 建立默认项。证据分别为 `ev_6057670ddc1f4ea701fb4260f4a3e437d85f9a2ad3ac47a014060f612610c598`、`ev_bff7eb5d53058cc8000be23c99a964c8baeb09672bee7901b3a0756da9591bf6`。本轮没有新增这些 native 方法的调用。

这里要区分：面索引 `0xffff` 表示已有的 `**empty**`；**表面属性位值** `0xffff` 表示 signed `-1`。后者不使几何、材质名称或 flags 消失，也不应把查询标成属性读取不全。

## 材质线索及其限度

使用已有 [bsp_tool](https://snake-biscuits.github.io/bsp_tool/supported/left4dead.html) 0.7.0 解码本地图，未编写替代二进制解析器。独立安装目录、安装回执和脚本留在 `.superpowers/verification/task4-production-diagnostics-2026-12-09/`。地图 SHA `d07bca1e51805ae0feedea28edc8f31d9a48645ef0b74ee35547ca58b3e3aaf9` 前后不变；无 decoder loading error。

[地图记录](evidence/task4-production-diagnostics-2026-12-09/map-materials.json)中 brush 84 的六平面与实采相符；运行时 box firstSide 与磁盘原始 side 下标分别保存，不混用。该 brush 包含 `STONE/STONE_EXT_04`，名称长度正常，VMT 的 `$Surfaceprop` 为 `stone`；另外两种非工具材质为 `concrete`。枚举的 base/update/DLC/addon VPK 中，相关材质只在 base 中找到；update/base 的 surfaceproperties 脚本有 concrete，没有 stone。见[包定位](evidence/task4-production-diagnostics-2026-12-09/material-script-locations.json)、[脚本 CRC/哈希](evidence/task4-production-diagnostics-2026-12-09/surface-script-extract.json)。

该线索支持“stone 得到 -1”的推断，但没有重新证明全部实时 GAME 挂载/散文件/BSP 嵌入覆盖关系，更没有补造失败面的运行字段。最初 Valve vpk 工具对 update 外部分卷脚本输出全零，未用作证据；之后使用现成 Vpk reader，仅处理 preload=0 的条目，并逐项核对归档 CRC。失败输出也保留。

## 修正、验证与下一判定

1. `PortalBrushMetadata` 接受已确认的 `-1` 位值；读取、绑定、生成面和查询结果保留原始 `0xffff`，不偷偷替换成 0。其他负位值、越界、不可读、名称异常、复读变化继续拒绝；prop/displacement 的独立合同未放宽。
2. `PortalStaticQuery` 对 brush 和来自承载面的 guide 允许该位值；原生几何计算、完整 hull、owner/poison、预算和错误重试规则不变。
3. 元数据拒绝细分为索引越界、surface 不可读、名称不可用、属性不支持。可选 `ReadDiagnostics` 保存最后尝试面的 index/address、读成功标志、名称、props/flags；失败结果仍没有可发布的部分 faces。JSONL 同时记录无符号位值和 signedProps。
4. 回归先 RED 后 GREEN：brush 19 组、query 18 组；既有 owner 16 组、production/shared 7 组及 Python 167 项通过。Debug x86 完整构建通过，只有五处既有 convar C4355 警告；测试编译的既有 C4324 对齐提示保留。query 新测试最初把 Guide 放入非法 World 组，已改为实际 Tube 组后通过，没有为测试放宽 scene 规则。

新候选 **pe-6B195EAB**，2,636,800 bytes，SHA `0f964a1239fc481fddfa2cd31c58903b0d5ee3d055f1514a6347a4868c009cb1`。下一轮只判定：brush 84 的实测属性及完整枚举是否通过，随后能否组装双向生产快照并完成原定 48 次查询；若有下一失败，保留首次失败及其输入再定位。原始 trace oracle 的语义比较在拿到真实结果后进行，不因查询返回完整就宣布等价。

Task 4、非空地形实采、实际校准 placement/draw 对应、movement 接入、C04 和历史 preparation 故障继续开放。未提交或推送。部署与最终保全核验见[回执](evidence/task4-production-diagnostics-2026-12-09/deployment.json)和[检查记录](evidence/task4-production-diagnostics-2026-12-09/verification.json)。
