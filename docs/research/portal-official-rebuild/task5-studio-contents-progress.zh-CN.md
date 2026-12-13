# Task5：studio 内容快照、长度边界与同缓存借用

日期：2026-12-12。接续[原生凸体输入](task5-physical-native-input-progress.zh-CN.md)。本轮完成带模型长度约束的 studio 内容复制、Legacy gameData 解析，以及同一缓存借用内的前后复查。**没有接通动态几何缓存、游戏调用点或 movement，完整 Task5 仍开放。**

离线 **pe-6B1D2356**，SHA `14fda0258cad0b19f66cf50c8f8da64c17d40071632409696377a75d28539543`；包 `.superpowers/artifacts/task5-studio-contents/pe-6B1D2356/`，见[核验清单](evidence/task5-brush-2026-12-12/verification-studio-contents.json)。Debug x86 0警告/0错误。安装版仍为 **pe-6B1B8CFE**；无游戏请求、部署、启动/注入、提交或推送。

## 1. 复用已有证据，只补缺失的长度边界

参考快照 `c6e36f88f0ce10ee115451060d56d3efe0b46c82` 不变。复用 `engine/enginetrace.cpp:852–898,1201–1295` 的 Legacy/Physics2/外层属性差异、`public/studio.h` 的相对 bone 表结构，以及已证的零售字段：

| 字段 | 零售证据 |
| --- | --- |
| bone count `+9c` | [DrawModelSetup冻结证据](evidence/task4-static-metadata/render-boundaries.json)，RVA `da040`；没有重做映射 |
| bone offset `+a0`、stride `d8`、contents `+b4` | [Legacy studio回调](evidence/task5-dynamic-provider-2026-12-11/remote-physics-studio-contents-abi.json)，RVA `177780` |
| header contents `+14c`、完整 surface word `+18c` | 既有 `179ff0` 与 [缓存借用合同](task5-remote-studio-progress.zh-CN.md) |
| 模型长度 `+4c` | 本轮新增 datacache `f700 → c960`：同一字段用于分配、缓存登记、复制；对应活动 `mdlcache.cpp:2416–2488,3436–3468` |

新 REA 只追踪已有 GetStudioHdr 指向的处理入口及其 MDL 分支。保留 [23条证据](evidence/task5-brush-2026-12-12/studio-contents-datacache-evidence.json) 与[关闭后的快照](evidence/task5-brush-2026-12-12/studio-contents-datacache-snapshot.json)，其中21条复用旧记录。没有调用这个加载函数、猜测反编译签名或新增 SDK 全量结构替换。

## 2. 复制与借用合同

[PortalStudioContents](../../../src/Portal/PortalStudioContents.h) 的 `Snapshot` 只保存长度、bone 表位置/数量、header内容/表面字与逐bone内容，不保存 native 指针。先读取并验证长度，再读取其他字段；整个 bone 数组必须落在声明长度内，地址加法不溢出，读取范围可访问。前后重读相关字段，失败保留旧输出。4096 bones、64MiB声明长度、1024凸体为准备预算，不宣称是零售格式极限，也不是硬耗时上界。

`ResolveLegacy` 保持完整32位内容，包括0与高位：gameData0取header；1至boneCount取bone[data−1]；越界、负数转无符号和空/超预算输入拒绝，不把未知 ID 当成header内容。

[PortalStudioCache::WithContents](../../../src/Portal/PortalStudioCache.h) 复用同一 AddRef/BeginLock/GetStudioHdr/EndLock/Release 范围和已有故障处理。新入口在**原有两项属性读取之前**使用带长度校验的读取器；回调后重新 GetStudioHdr，再比较完整内容快照。原 `With` 仍使用其已证边界，相关调用顺序不变。新实现没有第二个缓存 Owner 或原生持有。

复核发现两层读取顺序缺口并保留 RED：最初的快照先读后续属性再校验长度；修正后，又发现缓存旧入口仍会提前读属性。最终保护页控制中，声明长度不足的模型头从1次访问拒绝页变为**0次尝试**。拒绝结果、已知持有清理与旧输出均保持。

**快照不是资源代次。** 现有借用不阻止显式 Flush/reload；控制中在 EndLock 期间修改bone，借用正常清理，复制值仍为原值。该观察明确保留，不能据“前后检查通过”声称清理后资源仍相同。后续真实生产者必须使用资源失效/撤销机制，并保持同一 Source/Owner、真实实体身份与原始输入持久化。

## 3. 验证结果及边界

| 检查 | 结果 |
| --- | --- |
| 长度/索引/全位值/复制事务/读取变化 | 19组普通及优化构建通过；含0和4096 bones、地址回绕、字段拒读/变化 |
| 同缓存借用与变化 | 16组普通及优化构建通过；含回调与再次GetRef/GetStudioHdr期间变化、异常、重入、错线程、保护页及清理后变化的限制 |
| 单变量反向控制 | 全部改用header内容失败；移除回调后复查失败，均为行为断言而非编译错误 |
| 既有回归 | Cache20、DynamicStudio23、ModelBox21、Provider67通过 |
| 构建 | Debug x86 0警告/0错误；独立测试既有对齐提示单列 |

冻结 engine `177780` 实际作为 VPhysics 的逐凸体回调：一个原生模型内4个盒体携带 gameData `0/1/2/128`，header包含128 bones，内容表有零值/高位/共享掩码。**模型头和缓存端点是明确的受控夹具，回调及几何裁切来自原生库**；无原生全局写入。

12次直接回调与复制值一致。576种混合物理查询（480有候选、96全部过滤）经保存盒体的独立有理数 slab 核对，命中/初始重叠/完整 contents 无差异：339命中，含138重叠；273条选择非首凸体、raw contents不同于header。原ray和trace保护字节不变，模型1/1、多面体8/8释放，无solver提示。最终重跑与首次原始输出逐字节一致，不累加为1152种独立请求。

原生与值结果仍有**107条 fraction、endpoint、distance差异**：点21条最大 `8.94069672e-8`，tiny67条最大 `6.25848770e-6`，正常hull19条最大 `8.94069672e-8`。其余已记录字段在本组相等；native材质名/entity/hitgroup/physicsBone/hitbox未比较，不作全部字段或一般斜面几何等价声明。

这是 raw VPhysics 组件对照，**未调用引擎外层 Clip**。其中192次raw命中会被普通外层header mask排除；另72条含HITBOX位只验证32位掩码传递，不验证实际hitbox。最终studio属性仍须由外层填回header内容/表面，不能直接把这批 raw 结果当作真实实体trace。

所有 RED、保护页故障计数、变体源码/exe、原生输入/输出、分析及构建均保留。修改前核验上一轮3,487条记录及615份归档源文件；旧包和固定封存脚本未覆盖或重跑。

## 4. 继续方向

接下来结合真实模型几何与这份内容快照，补资源代次/替换/Flush撤销、同一 Source/Owner 的帧间准备/缓存和原始输入持久化，再接到动态 tiny 与外层原生归属。实际游戏资源的几何对应、生命周期、Physics2仍未由受控header/cache证明。

custom/hitbox/其他阻挡类型、client出口/PVS、缩短ray/实际消费者、C04、参与者选择和唯一提交继续开放；Task4消费者、历史准备失败、正式穿越/R08也未关闭。当前无需进游戏；候选和判别问题具备条件后，再给明确开始、操作和停止步骤。

后续：[资源失效与通知覆盖](task5-studio-lifecycle-progress.zh-CN.md)已用源码、冻结零售路径及独立回放确认普通MDL通知不足；本报告仍是内容复制与同步借用的历史检查点。
