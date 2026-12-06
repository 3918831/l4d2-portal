# C04：玩家代理与碰撞过滤只读探针

2026-10-18 建立，2026-10-21 更新，官方机制分支。**第二轮已取得有效空代理基线、1299 次玩家 PostThink 与 655 次全局原生查询；尚未取得玩家代理/solver 链或玩家 movement hull 的完整关联，不代表碰撞接管通过。** 参考源码给职责，下面的 ABI、槽位和偏移来自本机目标 DLL，不能外推其他版本。

第一轮发现控制台反馈被日志策略屏蔽、空闲 stop 没有确认、controller 读值为零使 start 拒绝。目标二进制进一步定位到 `sv_turbophysics_shadow` 对 CTerrorPlayer 代理初始化的控制，编译默认值为零。见[第一轮分析及调整](c04-round1-analysis.zh-CN.md)。第二轮 176 个样本均成功读取空 controller，实际开关为 `sv_turbophysics=1 / sv_turbophysics_shadow=0`。

2026-10-21 第二轮已修正命令反馈和空闲 stop，允许通过身份校验的有效空 controller 基线，并记录两个开关的实际读取值。三次游戏采集分别以 timeout、timeout、console 正常保存；超时后的 idle 是空闲确认。见[第二轮分析](c04-round2-analysis.zh-CN.md)、[采集步骤](c04-game-capture.zh-CN.md)及[实施计划](../../superpowers/plans/2026-10-21-c04-baseline-repair.zh-CN.md)。

## 已核实的链路

下表均为模块 RVA；完整模块 SHA、入口字节及重定位掩码见 [manifest](evidence/c04-static-manifest.json)，有界反汇编由 [脚本](evidence/collect_c04_static.py) 生成。

| 环节 | 目标证据 | 本轮观测 |
| --- | --- | --- |
| 玩家目标生成 | server `16fe40` PostThinkVPhysics；生成位置 `20d4`、速度 `20e0`，datamap 注册及代码一致 | 函数前后目标、代理指针、flags、local origin/velocity、缓存 abs 值 |
| 目标提交 | server `170230`，PhysicsSimulate 在 `17ef86` 附近调用；controller 虚表 `+4` | 原始 position/velocity/time；不改目标 |
| controller | player `1dd8`；站立 `1ddc`、蹲伏 `1de0`；当前物理对象 `224`。env slot27 创建 | Update 自然参数含 ground object；原始 GetShadowPosition/Velocity 输出 |
| controller this | vphysics `9a920` 创建对象后返回 **对象+4**；接口表 `1607d0` | 接口 this 原样转发，不能把它当完整对象起点 |
| shadow 回写 | CTerrorPlayer slot169 `2fb910` → CCSPlayer `23f960` → base `177640`，两层有条件转发 | 探针在 CTerrorPlayer 外层；记录前后玩家状态和内部自然 getter 输出。特殊状态可能跳过下层，不强制执行 |
| solver 安装 | server `13604a` 调 env `+84`（slot33）；env 位于全局 `7fe19c`；vphysics setter `8add0` 写 helper+0c | 开始采集前校验 env/solver 实例关系 |
| solver this | CCollisionEvent 全对象 `7fcfe8`，solver 子对象 **`7fcfec`**，表 `6249b8`，目标 `137130` | 只采集 gameData 指向本地玩家的碰撞对 |
| solver 参数 | vphysics helper `8c5b0` 的 `8c64d` 调用，六参数，callee `ret 18h` | obj0、obj1、data0、data1、两侧对象虚函数 `+160` 的返回原值；原 int 返回值完全保留 |
| C02 原生查询 | vphysics slot36 `81430`，内部 this+4 → `a9530`；slot37 经 slot36 | Ray80、mask、callback/model 地址、origin/angles、可选轴矩阵、trace84、输入是否变化 |
| C02 释放 | vphysics slot16 `83df0` | 借用模型地址及自然销毁事件；不解引用已销毁模型 |

第 5/6 个 solver 参数的**来源已经确定，语义名称仍未确定**。目前没有依据把它们命名为 contents、collision group 或 material。本探针按两个 32 位原值传递，避免参考四参数接口造成栈错误。

local origin `388`、velocity `2d8`，缓存 abs origin `2cc`、abs velocity `260` 来自目标 datamap 初始化指令。缓存值可能尚未由引擎刷新；探针不主动调用 getter 迫使刷新。它们与 target、自然 shadow 输出分别保留，分析时不能混成同一时刻的“正确位置”。

## 采集边界与验证

- `portal_physics_probe start|stop|status`；默认关闭。开始要求 BSP Phase1 已关闭、实际本地玩家/env/solver 身份相符。controller 成功读到 NULL 可采集；非空时必须成功读取并匹配其虚表。读取失败或身份不符仍拒绝。
- 首次安装验证两个磁盘模块的完整 SHA-256、PE32 timestamp/size，以及九个加载入口的重定位掩码字节。未知版本拒绝；创建失败只删除自己的未启用 hook。
- 激活失败尝试禁用自己的目标，但保留 trampoline，避免释放正在调用的代码；要求重启。正常停止只停采。首次安装后 DLL 固定驻留至游戏退出，不提供热卸载。
- 每轮 15 秒，保留九个透传 hook，新增普通帧 baseline 后共十类事件、每类最多 2048 条；回调不写文件、不格式化文本、不追加原生查询，记录在固定数组中。竞争与配额丢样单列。停止后在普通帧/控制台阶段落盘，失败保留缓冲，可再次 `stop` 重试。空闲 stop 明确返回 idle。
- 只记录在同一 capture 内开始和完成的调用。跨 capture 的调用丢弃；父调用带 epoch 隔离。调用完成顺序可能不同于进入顺序，`seq/parent/begin/end/thread` 用于还原关系。`cmd=0` 是没有当前 RunCommand 作用域，不能用最后一条命令补齐。
- 断图前停止并清身份；玩家指针变化或玩家/env/solver/controller 身份校验失败时停止。有效 controller 的出现、消失与替换只在普通帧采样中记录，并按 epoch 发布当前绑定。地址相关性不等于 handle/serial 级所有权证明：本轮没有新增创建/销毁 hook，不能推断两帧之间的地址复用或完整生命周期。
- 坐标读取失败由 valid 位说明，不能把零值当观测结果。读异常只限探针自身 memcpy；原函数异常不会被吞掉。
- 启动及普通帧字段变化时、至少每 250 ms 记录 baseline；开关读取失败显示 unknown，不冒充零，也不修改开关以获得回调。控制台 status 同时给出活动状态、待保存状态和采样数量。

### schema 2 基线约定

kind 9 为 baseline，actor 必须等于本轮玩家。`valid` 的 bit 0–15 分别说明 `d[0..15]` 是否读取成功：

| 字段索引 | 原始值 |
| --- | --- |
| 0–2 | player vtable、controller 指针、controller vtable |
| 3–8 | environment 指针/vtable、helper、solver 指针/vtable、solver 首函数 |
| 9–11 | stand、crouch、active physics object 指针 |
| 12–15 | sv_turbophysics parent/value、sv_turbophysics_shadow parent/value |

`result` 为 controller 状态：0 读取失败、1 有效空指针、2 存在且虚表匹配、3 身份不符。`d[16]` 为绑定是否满足启动条件，`d[17]` 为采样来源（0 启动、1 普通帧）。解析器按有效位和原始值复核状态与绑定，避免把无代理误判成读取成功或碰撞机制通过。开关值按有符号 32 位整数解释。

第二轮便携策略、日志策略/运行时及 15 项 Python 解析测试通过；Debug x86/v142 独立目录 `DebugC04Round2` 构建通过（0 错误，5 条既有 convar.cpp C4355 警告）。一次独立审查无待修项。第二轮游戏日志共 2130 条事件，三份完整且无报告丢样；解析退出码仍为 3，保留五类代理回调及 solver 的覆盖缺口。下文的九项解析测试及旧验证清单属于第一轮候选记录。

便携测试覆盖采集开关、边界、事件配额、旧 epoch 拒绝；x86 调用夹具验证六个栈参数、原 int 返回值和恰好一次调用。解析器负例覆盖截断、空记录、版本不符、计数矛盾、丢样、读取失败与输入变化。这些是测试夹具，不是游戏日志。Debug x86/v142 构建通过，使用与上一阶段相同的 x64 host 和 `DebugC02Fresh` 独立输出目录。

一次独立审查提出三项重要问题，均已修复并验证：异常停止原因保留在分析结果中并标为 partial；controller 身份只由开始/普通帧在锁内按 epoch 发布，回调不再写共享绑定；非空轴矩阵指针要求 valid bit4，否则标为缺样。新增受控旧回调交错测试及解析负例，解析测试共 9 项通过。最终产物与日志身份见 [验证清单](evidence/c04-validation.json)。

## C02 本轮补证与剩余关口

原生查询实验复验：23 类场景、122 次查询、101 次创建/释放调用，native contract exit 0；严格 allsolid 模式仍 exit 8。内部向外 sweep 的 `allsolid=1` 反例继续保留，未扩大容差或改输出。

第二轮已捕获 655 次游戏内自然 slot36 查询，全部返回到 `engine+0x17918c`。但均为 `cmd=0,parent=0` 的射线或小盒查询，不能关联到玩家完整 hull；没有重叠或释放样本。以下项目仍未完成：

1. 地图 brush/static prop/displacement 对应哪一种查询，材质字段是否有意义。
2. native 重叠结果经过引擎组合查询后，movement stuck/ground 如何使用；仅观察 slot36 不能证明最终 movement trace 相等。
3. physics object 持有 CPhysCollide 的引用顺序、地图卸载释放、创建后地址复用和无泄漏。本轮断图前停采，不覆盖完整 teardown。

解析器会将 query-after-destroy 地址列为“复用/寿命待解释”，不会自动判成 UAF；没有销毁事件也不会判寿命通过。

## 下一步

依据[第二轮分析](c04-round2-analysis.zh-CN.md)，先补齐 C03 本地玩家在 server movement/client prediction 中的查询上下文及 C02 原生/最终 trace 对照；C04 继续查初始化/销毁和开关生效时机，再设计代理启用及过滤实验。无需重复第二轮或寻找可推动道具。普通帧采样只记录所见状态，完整创建/销毁链仍未闭合。

只有上述观测闭合后，才设计一个可恢复的单参与者实验，验证“原墙过滤 + 局部替代几何 + 接触刷新”能同时维持 movement 和物理代理一致；当前不进入这一写入实验，也不把官方方案的最终可行性提前宣布为确定。
