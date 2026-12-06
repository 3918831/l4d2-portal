# M2-B/C02：局部碰撞查询验证

**2026-10-24 最新实测：** [C02 第二轮](c02-round2-analysis.zh-CN.md)取得 701 条对照及 19 次模型创建/释放平衡，四象限/辅助/direct/loop 取证取得进展。12 条墙地法线选择、2 条临界终点与 1 条显著提前命中说明必须先验证官方组合与结果契约；brush118 参考 BSP 公式已可离线解释，冻结 L4D2 尚待核对。地面/重叠阳性仍缺，原生 allsolid 反例继续有效，不批准查询替换。

**2026-10-23 第一轮实测：** [C02 第一轮](c02-round1-analysis.zh-CN.md)已将真实玩家查询与局部 world-brush 模型关联：832 个有效只读对照，几何主字段接近，26 次自有模型创建/释放平衡。完整 trace 的命中选择、plane/surface/entity 适配及地面分区/重叠覆盖仍未通过；下文独立进程实验及 allsolid 反例继续有效。

日期：2026-10-18。**已证明指定 L4D2 二进制可以查询自建 CPhysCollide 盒体/compound：点、完整 AABB hull、模型平移和非轴对齐旋转均获得预期命中。** 上次失败的直接原因已收敛为查询重载与模型表示不匹配。此结论是静态真实调用者核对 + 独立进程原生实验，不是游戏内完整门洞、玩家代理或任意几何等价性证明。

## 版本和调用契约

2026-10-21 C04 第二轮更新：已捕获 655 次游戏内自然 slot36 查询，返回地址均为 `engine+0x17918c`，原始 Ray 未变化；但均为未关联本地玩家命令的射线或小盒查询，没有重叠/释放样本。实际几何归属、最终 movement 语义及完整生命周期继续开放，见[第二轮分析](c04-round2-analysis.zh-CN.md)。10 月 18 日独立实验的 native contract exit 0 / strict allsolid exit 8 结论保持。

实际目录为 `J:\Games\Left 4 Dead 2 v2.2.4.3\bin`；不是另一 Steam 安装目录。完整模块身份见 [M0](baseline-and-assets.zh-CN.md)及本轮 [验证记录](evidence/validation-2026-10-18.json)。

- engine SHA-256：`677bbdc3430879a3c2bf25bd3a181791f2286e540260c946425746456cd3ce2f`。
- vphysics SHA-256：`fb67731de574e015cfcbd5c2544098f4a2305695bbcd3c529356bc22890323bf`。

以下地址全部是 RVA，不是运行地址。先检查实际调用者和完整相关指令，随后才运行新的原生调用；没有继续扫候选槽号。

| 链路 | 实际二进制证据 |
| --- | --- |
| engine 获取接口 | `0x150a60` 附近经 factory 请求 `VPhysicsCollision007`（字符串 `0x38336c`），结果存入全局 `0x6886b4` |
| engine 普通碰撞调用者 | `0x178d70..0x1791a6`，由 ClipRayToVPhysics 警告字符串定位。无 model 分支从 physics object 的 `+0x128` GetCollide 取模型，在 `0x178e21` 调接口 `+0x90`；studio/brush 分支在 `0x17918a` 使用相同槽位，传 `vcollide->solids[0]` |
| 正确 masked 查询 | VPhysicsCollision007 **slot36**，`0x81430` 调整 `this+4` 后转 `0xa9530`，ECX=this，七个栈参数：`Ray&, mask, convexInfo*, CPhysCollide*, origin&, angles&, trace*`；`ret 0x1c` |
| 默认查询包装 | **slot37** `0x81400`，五个栈参数 `Ray&, CPhysCollide*, origin&, angles&, trace*`；补 mask=-1/info=null，转 slot36，`ret 0x14` |
| 模型编译 | slot14 `0x82780` 转 slot15 `0x832f0`；编译 compact 数据后创建 28 字节 wrapper，vtable `0x15eee0`，`+4` 持有 compact 数据；后者带 IVPS 标记 |
| wrapper 消费 | 正确查询经 `0xa9688→0xa7500`，调用 wrapper `+0x40/+0x38` 虚函数获取内部表示。engine 的其他分支还用 slot32，不能视作同一签名/模型类型 |
| 创建/释放 | slot2 `0x81af0` 接 planes/count/merge，slot16 `0x83df0` 释放 collide；编译消费 convex。探针仅持有自己创建的模型，在查询返回后释放 |

历史 slot34 `0x81450` 转 slot33 `0x814e0→0xa7a60`，走另一模型表示。它与正确 overload 参数个数相同也不能互换。原失败源码与日志完整保留，不把错误调用解释成 L4D2 不支持局部碰撞。

详见 [engine 调用者](evidence/engine-c02-caller-2026-10-18.txt)、[vphysics 契约指令](evidence/vphysics-c02-contract-2026-10-18.txt)。本地 CSGO enginetrace 源码仅用于查找语义；ABI 以目标 L4D2 指令为准。10 月 21 日自然调用补证见上文；当前证据仍不足以证明任意回调阶段的调用/释放安全。

## 实验及结果

独立 32 位 EXE 只加载 vphysics 及依赖，不加载 client/server/engine，不连接或修改游戏进程。模型是解析六平面盒体，另有两个凸体组成的侧框，中间保留空隙。

1. 原探针重跑：六个断言仍只有 miss 通过，exit 8，见 [RED](evidence/c02-2026-10-18-red.log)。
2. 最小修改只将 slot34/预期 RVA 换成已证明的 slot37/`0x81400`，同六项断言全通过，fraction 容差仍为 **0.002**，见 [GREEN](evidence/c02-2026-10-18-green.log)和[最小修正版源码](evidence/collision_query_probe-minimal.cpp)。原、新源码和当时 EXE 身份见 [清单](evidence/c02-2026-10-18-minimal-identities.json)。
3. 扩展检查包括平移、反向、pitch/yaw/roll `(23,41,67)`、站立尺寸及非对称 hull、斜向 sweep、零长度、内部起点、contents callback/mask、compound 空隙/边框/宽 hull。解析结果由独立双精度连续 SAT 计算，没有调用被测引擎来生成期望值。
4. 最终原生契约模式 **23 类场景、122 次查询、101 次创建/释放调用平衡**，exit 0，见 [契约结果](evidence/c02-2026-10-18-contract.log)。其中 99 次为模型重建后重复查询；不是 122 个不同场景，也不是分配器无泄漏证明。
5. 未知二进制身份用无效文本 fixture 在加载前拒绝，exit 10，见 [拒绝记录](evidence/c02-2026-10-18-identity-rejection.log)。

每次查询检查 fraction、startsolid、起终点、空 entity、contents，以及紧邻 84 字节 trace 的前后 guard、输入 Ray 未变。解析用例额外检查命中法线与 allsolid；已知重叠案例按原生契约或严格模式分别断言，其他用例记录 allsolid。Ray 是目标 80 字节、16 对齐布局（axis 指针 offset64、flags68/69），不是直接照搬参考 Ray。standing hull `[-16,-16,0]..[16,16,72]` 只是合成夹具，不声称已测量当前游戏玩家尺寸。

## 必须保留的 allsolid 差异

扩展实验最初 exit 8：起点在盒体内、终点已完全在外的 sweep，解析几何应为 `startsolid=1, allsolid=0`，原生返回 `fraction=0, startsolid=1, allsolid=1, fractionLeftSolid=0`。单独在终点做零长度查询，确认终点无碰撞。

实际指令 `0xa72cf` 把内部两个标志一起写为 `0x0101`，`0xa779a/0xa77a3` 复制到 trace 的 offset55/54。原生输出差异不是 trace 布局读反；未据此声称所有原生重叠情况都相同。

**没有扩大容差、去掉失败案例或重写原生输出。** [初始扩展失败](evidence/c02-2026-10-18-expanded.log)保留；最终探针将该案例明确标成“已知原生契约”，并提供 `-StrictAllsolid` 模式继续要求数学含义，该模式依然 **exit 8**，只有此例失败，见 [严格模式记录](evidence/c02-2026-10-18-strict-allsolid.log)。因此默认模式通过不代表它能直接替代 BSP movement trace。

后续 C02 游戏接入/C03 必须对照原引擎 `ClipRayToVPhysics` 的调用环境和 movement 的 stuck/ground 处理，确定如何组合原生重叠结果。不得为消除阻挡而统一清 allsolid、返回空 trace，或把“可从内部退出”误判为完整有效路径。这是剩余的明确语义门槛。

## 可复现与尚未证明的部分

从仓库根执行，入口会在编译/加载前校验 engine 与 vphysics SHA-256：

```powershell
powershell.exe -NoProfile -ExecutionPolicy Bypass -File docs/research/portal-official-rebuild/evidence/run-c02-query-probe.ps1 -GameBin 'J:\Games\Left 4 Dead 2 v2.2.4.3\bin'
# 已知几何差异应继续 exit 8：
powershell.exe -NoProfile -ExecutionPolicy Bypass -File docs/research/portal-official-rebuild/evidence/run-c02-query-probe.ps1 -GameBin 'J:\Games\Left 4 Dead 2 v2.2.4.3\bin' -StrictAllsolid
```

不要绕开版本校验对未知 DLL 直接运行 EXE。构建脚本的 VS 路径是本机配置，不是游戏 ABI。

尚未证明：真实 brush/static prop/displacement 的完整提取与材质语义、门洞裁剪生成、真实玩家尺寸及任意姿态全矩阵、借用模型与 physics object 的引用寿命、游戏帧阶段/释放安全、movement 覆盖、客户端预测、出口 NPC/prop 阻挡。surfaceProps/flags 在合成模型中为 0，不能声称真实材质已验证。Ray 的 axis 指针在本实验为 null；旋转的是被测模型，未假设原生支持任意旋转玩家 hull。

**2026-10-23 更新：C03 第二轮已完成本地玩家基线查询关联，下一步推进 C02 真实查询只读对照，同时保留 C04 代理启用/生命周期关口。** [第二轮证据](c03-round2-analysis.zh-CN.md)提供实际 hull 半高 35.5/27.5、两种 BBox mask 及独立辅助查询，不能沿用合成夹具尺寸代表全部真实输入。需在有效调用生命周期内比较，不能离线调用日志中的 filter/list/model 原指针。实际几何、重叠语义、出口候选空间和对象寿命仍是门槛；随后推进 C05 出口实体阻挡。这些门槛通过前不锁 M3，不启用原墙过滤或正式替换碰撞结果。


2026-10-23 后续实施：已新增[真实查询只读对照候选](c02-live-query-comparison.zh-CN.md)。第一段限定 world brushes，在同次真实 movement 调用内比较自有模型与 world-only 参考，原查询返回不变；包括绕过 BBox 的辅助 hull、地面分区和位置检测。游戏实测待执行，原 allsolid、其他几何、出口空间和 C04 门槛不变。
