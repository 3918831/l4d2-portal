# Task5：原生凸体 gameData 输入与混合过滤

**后续检查点：** [studio内容快照与同缓存借用](task5-studio-contents-progress.zh-CN.md)补长度/骨骼内容边界及同缓存复查。本页保留当时的受控gameData证据；真实资源代次和游戏寿命仍开放。

日期：2026-12-12。接续[逐凸体 contents 服务与寿命审计](task5-physical-contents-progress.zh-CN.md)。本轮补齐了**冻结 Legacy VPhysics 的几何与原始 gameData 成对复制，以及真实原生模型内的混合过滤对照**。没有接通动态跨帧缓存或游戏查询入口，完整 Task5 继续开放。

离线 **pe-6B1D1CFD**，SHA `9c8353c81fe6bc62d57ca448bcc3a7bac1292db5a27b1d0a8d0f19d01fb09625`，包 `.superpowers/artifacts/task5-physical-native-input/pe-6B1D1CFD/`；[核验清单](evidence/task5-brush-2026-12-12/verification-physical-native-input.json)。Debug x86 0警告/0错误。安装版仍为 **pe-6B1B8CFE**；没有游戏请求、部署、启动/注入、提交或推送。

## 1. 本轮新增的原生证据

参考快照仍为 `c6e36f88f0ce10ee115451060d56d3efe0b46c82`。`public/vphysics_interface.h:197,254,260,365` 区分原始 gameData 与回调返回的 contents；`utils/vbsp/ivp.cpp:561,636` 展示 brush 编译时写入 ID。两树 Portal 静态缓存均将枚举出的凸体逐个转换为多面体，但这不能证明动态资源寿命，也不能把其 all-solids 循环套到宿主 studio 的 `solids[0]` 路径。

复用原 VPhysics 快照和既有虚表记录，仅新增 `SetConvexGameData` 的 REA 分析：冻结 **slot5/RVA813d0** 接收两个栈参数、`ret8`，只有 `byte[convex+8] & 3 == 0` 时才把完整32位字写到 `convex+4`。因此读取该字必须检查格式，不能假设任何凸体格式都兼容。证据为 [29条记录的导出包](evidence/task5-brush-2026-12-12/physical-native-input-vphysics-evidence.json) 和 [已关闭会话快照](evidence/task5-brush-2026-12-12/physical-native-input-vphysics-snapshot.json)，其中28条复用旧记录。没有重新映射已证的枚举、转换、销毁、masked TraceBox 或 engine contents 回调。

本轮 native helper 只给**自身创建的模型**设置 gameData、临时注入格式/计数故障，并在检查前恢复。产品代码只读这些字段，不写游戏资源或原生全局。

## 2. 复制合同与实现

[PortalStaticNative](../../../src/Portal/PortalStaticNative.h) 新增 `ConvexInput` 和 `Extractor::CopyInputs`，每项包含完整复制几何及原始 unsigned32 gameData；`geometry.contents` 仍为0，明确不推断内容、材质或 bone。

- 新入口在复制前、发布前分别核对已证的 slot5/30/55。旧几何接口匹配本身不足以许可新增布局；原 `Copy` 仍只依赖原有几何边界。
- 几何来自**同一次枚举的同一个凸体指针**。复制前后核对该凸体的 gameData/完整 flags；最终重新枚举并核对数量、顺序、指针及字段。观察到变化就拒绝发布。
- 复用累计分配预算、凸体 scratch 限制、返回对象虚表、原分配器释放及 sticky poison。失败保留调用者旧输出，已完成的临时多面体及时释放；不确定原生所有权继续保留并 poison。
- 发布结果不含借用的 native 指针。原模型销毁后，已复制的值仍可查询。几何容差、mask、完整 ray、offset、isRay/swept 均未调整。

这些检查只能识别**观察到的变化**。复制前后地址相同不等于没有中途 ABA、没有原地修改或已获得资源锁。`CopyInputs` 没有给出跨帧资源代次，当前没有游戏调用点；不能把这个入口直接放进每次 movement trace，也不能据此解除动态 tiny 保护。

## 3. 可复核结果

冻结 VPhysics helper 使用一个真实模型内三个分离盒体，原生 gameData 分别为 `0 / 37 / 0x80000005`。回调按不同 ID 返回三个不同 contents 集合，覆盖零值、共享掩码、最高位与全位。这次建立了同一模型内**不同原生凸体实际使用不同 contents 的整段查询**；上一轮只覆盖 gameData0、每模型常量回调的限制仍如实保留。

432种请求覆盖双向 sweep、静止重叠、从重叠中穿出、后续凸体重叠、clear、8种 mask，以及点/tiny/正常 hull。由保存盒体输入独立计算有理数 slab 判定：

| 检查 | 结果与边界 |
| --- | --- |
| 命中/初始重叠/完整 contents | 432/432通过；243命中，含90初始重叠；342种有候选，90种全部过滤 |
| 非首凸体获选 | 126条；排除初始位置所处凸体的126种输入不会被其抢占 |
| 复制对应 | 三个原始 ID、32位高位、各自8个顶点及旧几何路径一致；仅证明这组冻结模型 |
| 资源与保护 | 每次完整运行模型1/1、多面体7/7；原 ray和trace保护字节保持；无 solver 提示 |
| 普通/优化 | 最终432条与 `/O2 /fp:strict` 的432条原始输出逐字节相同；这是重复验证，不计作864种独立输入 |
| 失败控制 | 原缺实现 RED、缺新增 ABI、格式不支持、预算不足、部分转换失败均保留输出；把 gameData 全改为0的单变量 mutant 在 ID 断言失败，非编译失败 |
| 原几何回归 | 189对原生 hull 重放通过，6/6多面体；累计预算控制另2/2释放 |
| 相关回归 | contents11、Owner14、Provider67通过；Debug x86 0警告/0错误 |

**原生与值算法并非全部字段相等。** 120条 fraction 差异、89条 endpoint 差异、89条 plane distance 差异分别保存；其余已记录字段在这组输入中相等。fraction 按体积分类：

| 输入（各144条） | 有差异条数 | 最大绝对差 |
| --- | ---: | ---: |
| 点 | 43 | `5.96046448e-8` |
| tiny | 51 | `6.67572021e-6` |
| 正常 hull | 26 | `2.98023224e-8` |

独立 slab 计算支持这组轴对齐盒体的命中、初始重叠、完整 contents 和值 fraction（容许最终float舍入）；不认证任意斜面/旋转模型、原生接触插值或材质名。raw trace没有比较 native surface指针、entity、hitgroup、physicsBone、hitbox。高位 gameData 是原始位值对应测试，**不是合法 studio bone 索引**；真实 studio header/bone 范围及外层归属仍须单独处理。

初始失败源码/exe、gameData mutant、普通/优化原始输入输出、独立分析、回归、构建及新REA均保存于 `physical-native-input/` 工作目录与核验清单。分析器 Counter 误用和构建目录引号错误也保留，未混为产品失败。修改前核验上一轮3,348条记录及613份归档源文件；没有重跑旧封存脚本或覆盖旧包。

## 4. 下一步与游戏配合

继续为实际 studio header/bone contents 提供有边界的同步复制；无模型物理保留空回调默认SOLID合同，Physics2仍独立处理。随后落实资源代次/撤销、同一 Source/Owner 的帧间准备和原始输入持久化，再接通动态 tiny 与原生外层归属。现有 Set/Swap/Destroy、MDL Flush/shared VCollide 证据必须复用，不能仅以 handle/指针相等建立长期缓存。

实际 Physics2、custom/hitbox/其他阻挡类型、client出口/PVS、缩短ray与消费者、C04、参与者选择和唯一穿越提交继续开放；Task4实际消费者、历史准备失败及正式穿越/R08也未关闭。当前不需要进游戏。需要实机回答的具体问题和候选完成后，再给出开始、操作、停止步骤。
