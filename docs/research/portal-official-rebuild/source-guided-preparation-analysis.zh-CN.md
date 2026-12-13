# 2026-12-07 定向采集分析与环境资源实现

**结论：这次原生模型准备成功，旧失败未复现，不能认定已修复。** 已把完整输入转成可离线重放的基线，并继续实现新计划 Task 4b 的环境资源管理核心。完整静态查询、尺寸校准、实际 movement 接入和 C04 仍未通过；本轮没有部署新 DLL。

## 1. 本次证据身份

用户完成游戏操作后，直接读取 `J:/Games/Left 4 Dead 2 v2.2.4.3` 下的日志。日志名使用 UTC `20261206_1616…`，对应香港时间 **2026-12-07 00:16**。5 份原文件逐字节保全在 `.superpowers/artifacts/source-guided-preparation-2026-12-07/raw/`，共 9,136,221 bytes；[保全清单](evidence/source-guided-2026-12-07/preservation.json)记录路径、长度和 SHA-256，原游戏文件未修改。

| 项目 | 实际记录 |
| --- | --- |
| 候选 | `pe-6ADE08CC`；新会话头、准备输入和分组头一致，四个模块 SHA 与冻结目标一致 |
| 地图与门版本 | `maps/ssv1.bsp`，generation 5，entrySide 0（blue），准备线程 79324，attempt 1 |
| 蓝门 render | center `(-439.28125,-1520.46875,-65.96875)`，angles `(0,90,0)`，墙面 |
| 橙门 render | center `(-415.46875,-1173.0625,-119.46875)`，angles `(-90,0,0)`，地面 |
| collision frame | 蓝门 y `-1520.96875`，橙门 z `-119.96875`；与 render 相差 0.5，角度相同 |
| 输入 SHA-256 | `6d91719c5d1382d177657ce1990043359c33615ece31de0312d78fcaa3bb3f63` |
| 顺序 | 只有一次准备、成功启动并手动停止；没有记录失败、重试或“墙组成功→重建地面组”的完整连续尝试 |

`portal_l4d2_traversal.log` 的关键锚点：552 行记录 BSP disabled / writesCompleted=0；881–884 行保存准备输入/回执、prepared ownedModels=4、启动 group 与 schema3 consumers=1；1224–1226 行记录两份采集保存、模型释放及双域样本数。门激活记录也是 Phase1Disabled，没有观察到 BSP 写入。

## 2. 采集能证明什么

| 检查 | 结果与边界 |
| --- | --- |
| 准备 | ready=true，geometryIssues=[]，firstFailure=none，restartRequired=false。准备回执的 captureStarted=false 是写回执时尚未启动 movement 的阶段值，后续日志已证明实际启动。 |
| 自有模型 | world/wall/tube/hole 四组非空，remote 组为空。准备回执 retained=4 是当时库存，停止 footer created=4/destroyed=4，错误为零。不能把中间回执的 destroyed=0 当成泄漏。 |
| movement 质量 | 15,613 条事件，手动完整保存，无 dropped/contention/incomplete；604 个双域共享命令。每域 710 次 BBox 均关联一个 slot8 列表查询，没有该路径 direct/fallback。共享命令数只证明关联，不代表本报告已检查所有位置/速度相等。 |
| 分组 | 66 条真实查询（server 34/client 32）及 22 条合成诊断；质量 complete，issues=[]。brush-only 收集范围内 spatiallyUnproven=0，不证明完整静态类型覆盖。 |
| 与原世界的差异 | 46 条分组选择差异，其中 32 条真实；以 contents、fraction、end 等为主。局部裁剪结果本来就可能不同，这不是要求恢复原墙的等价失败，也不能据此批准回写。 |
| 来源与 surface | 两端墙/地的 brush 与材质记录存在；候选来源 82，多解 2。unavailable=356 是所有组的分类，包含未命中和空组，不能解释成 356 次有效命中全部丢失来源。 |
| 消费者 | 21 次 server Position 均 clear / invalid handle；没有 Ground，没有 client Position。消费者分析器按“覆盖不足”返回 exit 1，quality 仍 complete、issues=[]。没有支撑、重叠/有效 handle 或 remote 最终获选阳性。 |

详细结果：[准备](evidence/source-guided-2026-12-07/preparation-analysis.json)、[movement 摘要](evidence/source-guided-2026-12-07/movement-summary.json)、[分组](evidence/source-guided-2026-12-07/group-analysis.json)、[消费者](evidence/source-guided-2026-12-07/consumer-analysis.json)。另保留[条件化消费者回放](evidence/source-guided-2026-12-07/conditional-consumers.json)，其中 bound/forced 是假设，不是实际 ownership。

**故障处置：** 这次没有错误阶段或失败网格，不能追认旧故障原因。成功输入可以推进已证 adapter 上的资源管理和回放工作；复用该路径的产品发布仍保留旧失败依赖。暂不要求用户重复泛采集，也不恢复其他旧队列。后续只有出现具体可区分的条件或候选时才安排新实测。

## 3. 已实现的 Task 4b 核心

新增 `PortalLocalEnvironment.h/.cpp`，注册进 solution。它管理查询模型，不负责玩家代理或物理接触，当前没有游戏 Hook 创建该对象。

- 深拷贝不可变的 map/pair 版本、render/collision frame、显式凸孔径、几何覆盖声明和网格值；持久化回调必须成功保存这份精确输入，之后才允许 native Build。
- 分离 Preparing、Prepared、Ready、Retiring、Poisoned。未校准或任一端缺少完整静态类型时拒绝 Publish；Prepared 模型不能查询，空模型返回单独状态，不冒充 clear。
- native 调用限定为构造线程；过期版本、错误线程、无效 Ray 被拒绝。必须在真实查询线程构造/销毁，并在宿主模块卸载前 retire。
- 查询内触发 retire 时先撤销访问，等待当前 native 调用返回才释放；失效或失败时保留调用者原输出，不暴露模型指针。
- 保存首次 Build 失败与逐模型 release 失败，未知所有权进入 Poisoned，不重试释放或重置 adapter。正常准备阶段即记录库存；不可变值快照可安全活过模型释放。

已通过 **11 组行为测试**，包括封存失败、回调异常、旧版本、错误线程、创建/查询/释放故障、重入失效、空组与析构释放。采用 RED→GREEN；额外用例发现并修正了“Release 返回 false 但 adapter 未自行 poison，owner 却回到 Empty”的资源状态错误，以及 Prepared 阶段库存报告遗漏。这两处是新 owner 的实现问题，**不是旧游戏准备故障的修复**。

native Build/Query/Release 继续使用原有已证 slot 8/14/37/16；没有改动 `PortalGroupNative` 或猜新 ABI。覆盖和 calibrated 字段是未来生产者需要证实的声明，不是本轮已完成校准/提取的凭据。Task 4b 的完整几何生产者及 4c/4d 仍在实施。

## 4. 真实输入的独立原生重放

新增测试生成器 `tests/prepare_portal_preparation_fixture.py`，读取上述 JSON，并复用已有分析器核对质量、模块、门位、线程、版本及输入/分组网格身份。生成物保持保存的 vertex/line/ref/polygon、pose 与 Ray 原始 DWORD；不从 planes 重新构造网格，不解释游戏二进制，也不解引用捕获地址。

`tests/PortalPreparationReplayTests.cpp` 在独立 x86 进程中加载冻结的 `vphysics.dll` 及依赖，核对路径并拒绝 engine/client/server 在场。3 轮各执行新 owner 的真实 Prepare/Retire，以及原 adapter 的 88×4 查询回放。结果 **创建 24、销毁 24、查询 1,056、可比 DWORD 差异 0**，见[重放回执](evidence/source-guided-2026-12-07/native-replay.jsonl)和[夹具清单](evidence/source-guided-2026-12-07/fixture-manifest.json)。

trace 的 21 个 DWORD 中比较了 20 个；排除第 15 个 `surface.name` 进程地址，因为原采集没有相应字符串内容，跨进程地址不可直接比较。不是“84 字节全部一致”。实体指针在这批 native 结果中全部为零，生成器对此有检查。该输入仍为 brush-only、uncalibrated，新 owner 明确拒绝 Publish；没有接管游戏 movement，也没有证明 C04。

复现命令（PowerShell，在仓库根目录；原始捕获需保留）：

```powershell
$raw = '.superpowers/artifacts/source-guided-preparation-2026-12-07/raw'
$out = '.superpowers/verification/source-guided-2026-12-07/replay'
python tests/prepare_portal_preparation_fixture.py "$raw/portal_group_preparation_20261206_161622_970_80840_14701625_1.input.jsonl" "$raw/portal_group_preparation_20261206_161622_970_80840_14701625_1.receipt.json" "$raw/portal_movement_probe_20261206_161623_80840_1.groups.jsonl" $out
& tests/build_portal_preparation_replay_tests.cmd $out
& "$out/PortalPreparationReplayTests.exe" 'J:\Games\Left 4 Dead 2 v2.2.4.3\bin' "$out/replay.jsonl"
& tests/run_portal_local_environment_tests.cmd
```

运行前须核对冻结 vphysics SHA（见[基线](source-guided-baseline.zh-CN.md)），并使用 `bin` 的 Windows 绝对路径；测试自身验证加载模块路径、槽位及模型 vtable，外部 SHA 核对不能省略。完整 Debug x86 Rebuild 已通过，产物在 `.superpowers/verification/source-guided-2026-12-07/build/`，没有覆盖游戏目录；现有 convar C4355 等警告保留。命令、退出码、日志/产物哈希见[验证回执](evidence/source-guided-2026-12-07/verification.json)。

## 5. 下一项依赖

已继续 Task 4 的[完整静态几何边界核验](source-guided-static-geometry.zh-CN.md)：REA 定位双域 static prop 枚举对象/槽位及其容器增长，并确认零售 displacement 的“至少一个顶点在盒内”限制和部分错误路径。入口存在不能证明覆盖完整；下一步补齐 prop 模型/元数据与分配释放、displacement 保守收集以及共同 frame/profile 校准。完整服务也必须保留 collection bounds 和完整 hull，不能把 finite 局部模型的无命中扩展成整个世界 clear。

目前用户无需追加操作。完整 Task 4 尚未完成，不能进入实际运动替换或宣称 C02/M2/C04 通过。
