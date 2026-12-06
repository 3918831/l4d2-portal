# L4D2 离线 demo 工具：source2-demo 与 sdp 源码研究

研究日期：2026-09-07。目标操作：裁剪、分段、合并、镜头调整。本文仅研究两个参考项目；未运行它们的脚本、构建或测试，未修改本仓库实现，未验证修改后文件在游戏内的播放结果。下文“存在测试”表示已阅读测试源码，不表示本次运行通过。

## 结论

**以 L4D2 专用的 Source 1 原始记录读写层为基础；借鉴 `sdp` 的容器／CmdInfo API，再借鉴 `source2-demo` 的按需解析和原始 bit 区间复制设计。不要直接把任一项目当作已经支持 L4D2 的成品后端。** `sdp` 更适合小范围扩展或移植；`source2-demo` 更适合借鉴 writer 架构。前者的 `Packet.read()` 把 protocol 4 固定为两个 CmdInfo，后者入口只接受 `PBDEMS2\0`。[sdp Packet 实现](https://github.com/NeKzor/sdp/blob/20a965958e64780718235ad150801a214150c276/src/messages.ts#L75)，[source2-demo 文件入口](https://github.com/Rupas1k/source2-demo/blob/c9f91d90c7a49fd3a19d7c3bd5963b6d0f634b9f/source2-demo/src/parser/mod.rs#L144)

“能将 demo 写出来”和“能从任意 tick 开始播放、将不同 demo 无缝合并”是不同能力。`sdp` 的实体消息仅解析包头并保留实体数据 bitstream，没有重建实体属性状态；其 `adjustRange()` 只更新头部时长与 tick 数，`rebaseFrom()` 只改外层 message tick。不能把这些 API 当作完整裁剪器。[实体消息](https://github.com/NeKzor/sdp/blob/20a965958e64780718235ad150801a214150c276/src/types/NetMessages.ts#L561)，[范围和 tick API](https://github.com/NeKzor/sdp/blob/20a965958e64780718235ad150801a214150c276/src/demo.ts#L405)

## 来源与版本

| 项目 | 本次核对版本 | 第一手材料 |
|---|---|---|
| Rupas1k/source2-demo | `c9f91d90c7a49fd3a19d7c3bd5963b6d0f634b9f`；提交说明 `0.5.8` | [固定提交](https://github.com/Rupas1k/source2-demo/commit/c9f91d90c7a49fd3a19d7c3bd5963b6d0f634b9f)、README、Rust 源码、测试、Cargo 清单、许可证 |
| NeKzor/sdp | `20a965958e64780718235ad150801a214150c276`；清单版本 `0.10.1` | [固定提交](https://github.com/NeKzor/sdp/commit/20a965958e64780718235ad150801a214150c276)、README、TypeScript 源码、测试、公开样本目录、许可证 |

源码通过 Git 只读获取并放入系统临时目录后检查；使用固定提交链接，避免把当前分支后续改动当成本次证据。检索了两个项目的核心实现和测试中的 `l4d`、`left4dead`、`2042`、`2100`，未发现 L4D2 协议配置／分支。**这只说明此次检查没有找到支持证据，不推断两个协议的布局相同，也不推断全部历史版本不支持。** `sdp` 的公开样本列表包含 Portal、Portal 2、HL2 及相关模组，未列 L4D2；`source2-demo` 的功能开关是 Dota、Deadlock、CS2。[sdp 样本目录](https://github.com/NeKzor/sdp/tree/20a965958e64780718235ad150801a214150c276/demos/public)，[source2-demo 功能配置](https://github.com/Rupas1k/source2-demo/blob/c9f91d90c7a49fd3a19d7c3bd5963b6d0f634b9f/source2-demo/Cargo.toml)

本任务主代理独立检查本地 `c2m1.dem` 得到 `HL2DEMO`、demo protocol 4、network protocol 2100，并报告需要每 packet 四个 76 字节 CmdInfo、文件尾 Stop 只有 type + tick 五字节。本文只将这些作为**当前本地样本约束**来评估扩展量，不将它们推广成全部 L4D2 版本的协议事实；2042 仍需独立样本／可靠协议实现验证。

## source2-demo：writer 架构有价值，文件与网络格式不适配

### 核心调用链和可复用思路

读取入口 `Parser::from_slice()`／`from_reader()` → `SliceReader`／`SeekableReader` → demo commands／packet messages → `Context` 中的 classes、serializers、string tables、baselines、entities → observers。入口检查 Source 2 魔数；消息外层是 command、tick、size 的 varint 编码，并可用 Snappy 解压。要改成 L4D2，需要另外实现 Source 1 文件 framing、网络消息和实体编码，不能只增加一个 Cargo feature。[Parser](https://github.com/Rupas1k/source2-demo/blob/c9f91d90c7a49fd3a19d7c3bd5963b6d0f634b9f/source2-demo/src/parser/mod.rs)，[Context](https://github.com/Rupas1k/source2-demo/blob/c9f91d90c7a49fd3a19d7c3bd5963b6d0f634b9f/source2-demo/src/parser/context.rs)，[消息读取](https://github.com/Rupas1k/source2-demo/blob/c9f91d90c7a49fd3a19d7c3bd5963b6d0f634b9f/source2-demo/src/stream/reader/msg.rs)

写入链为 `DemoWriter::from_reader()` → `register_rewriter()`／`add_rewriter()` → `run()` → `read_next_raw_message()` → command／packet／entity／string-table rewriting → 输出与文件头偏移回填。输出要求 `Write + Seek`，最终回填 file-info offset。它维护改写所需解析状态，且通过 `RewriteInterests` 跳过无关解码。[Writer 公共 API](https://github.com/Rupas1k/source2-demo/blob/c9f91d90c7a49fd3a19d7c3bd5963b6d0f634b9f/source2-demo/src/parser/demo/writer/mod.rs)，[运行器](https://github.com/Rupas1k/source2-demo/blob/c9f91d90c7a49fd3a19d7c3bd5963b6d0f634b9f/source2-demo/src/parser/demo/writer/runner.rs)，[输出回填](https://github.com/Rupas1k/source2-demo/blob/c9f91d90c7a49fd3a19d7c3bd5963b6d0f634b9f/source2-demo/src/parser/demo/writer/output.rs)

真实支持的改写层次包括外层 demo message、单条 packet message、packet 消息列表、string-table 消息及条目、实体字段。`MessageRewrite` 提供 `Keep`、`Rewrite`、`Replace(Vec<u8>)`、`Drop`；字段回调还能按 entity/class/field 选择目标。它是实际实现，不是只有 README 示例。值得移植的是这些接口边界及依赖声明；Source 2 serializers／field-path 编码本身不应移植成 L4D2 的默认编解码器。[Rewriter 接口](https://github.com/Rupas1k/source2-demo/blob/c9f91d90c7a49fd3a19d7c3bd5963b6d0f634b9f/source2-demo/src/parser/demo/writer/rewriter.rs)，[实体字段写入](https://github.com/Rupas1k/source2-demo/blob/c9f91d90c7a49fd3a19d7c3bd5963b6d0f634b9f/source2-demo/src/parser/demo/writer/entity.rs)

### “保留 unknown”具体保留什么

| 层次 | 源码证据与边界 |
|---|---|
| 未改写的已识别外层 command payload | `RawDemoMessage` 保存 `raw_payload` 和压缩标志；无必要扫描时写回原 payload。外层 varint header 仍重建，不能推广成所有非规范编码都字节不变。[input.rs](https://github.com/Rupas1k/source2-demo/blob/c9f91d90c7a49fd3a19d7c3bd5963b6d0f634b9f/source2-demo/src/parser/demo/writer/input.rs)、[output.rs](https://github.com/Rupas1k/source2-demo/blob/c9f91d90c7a49fd3a19d7c3bd5963b6d0f634b9f/source2-demo/src/parser/demo/writer/output.rs) |
| 未知 packet message ID | packet 层先读取数值 type 和长度，可将未处理消息保存为原始 bit 区间；只改其他消息时调用 `copy_original_bits()`。不要求未知消息先成功 decode 为具体 protobuf。[packet.rs](https://github.com/Rupas1k/source2-demo/blob/c9f91d90c7a49fd3a19d7c3bd5963b6d0f634b9f/source2-demo/src/parser/demo/writer/packet.rs) |
| 修改某个实体字段后的其余实体数据 | 记录每个目标 value 的 `value_start`／`value_end`，目标区间重新编码，其余区间原样复制，包含最后剩余 bits。前提是解析器知道各字段边界、serializer 和 entity 状态。[entity.rs](https://github.com/Rupas1k/source2-demo/blob/c9f91d90c7a49fd3a19d7c3bd5963b6d0f634b9f/source2-demo/src/parser/demo/writer/entity.rs)、[copy.rs](https://github.com/Rupas1k/source2-demo/blob/c9f91d90c7a49fd3a19d7c3bd5963b6d0f634b9f/source2-demo/src/stream/copy.rs) |
| 未知外层 command ID | `EDemoCommands::try_from(...)?` 会拒绝 enum 不认识的值，没有通用 unknown-command 直通对象。[input.rs](https://github.com/Rupas1k/source2-demo/blob/c9f91d90c7a49fd3a19d7c3bd5963b6d0f634b9f/source2-demo/src/parser/demo/writer/input.rs#L29) |
| 被 decode 后重编码的 protobuf 内部未知字段 | 当前材料没有提供全量未知字段保真证明。改变实体消息时会 `CSvcMsgPacketEntities::decode()` 再 `encode_to_vec()`；因此不能把“未动的 entity_data bits 复制”扩大为整个 protobuf 任意未知字段必保留。[entity.rs](https://github.com/Rupas1k/source2-demo/blob/c9f91d90c7a49fd3a19d7c3bd5963b6d0f634b9f/source2-demo/src/parser/demo/writer/entity.rs#L16) |

还有两条容易遗漏的限制：启用 `PACKET_MESSAGES` 列表回调后，代码将消息 type／长度重新编码；启用外层 `DEMO_MESSAGE` callback 即使返回 `Keep`，runner 也会 materialize payload，可能走重新压缩路径。因此“Keep”是内容操作语义，不能当成在所有回调模式下都保持原始压缩字节的承诺。[packet.rs](https://github.com/Rupas1k/source2-demo/blob/c9f91d90c7a49fd3a19d7c3bd5963b6d0f634b9f/source2-demo/src/parser/demo/writer/packet.rs#L230)，[runner.rs](https://github.com/Rupas1k/source2-demo/blob/c9f91d90c7a49fd3a19d7c3bd5963b6d0f634b9f/source2-demo/src/parser/demo/writer/runner.rs#L44)

`demo_writer_without_rewriters_preserves_demo_bytes` 使用合成 replay，内含未知 packet type `9999`，断言完整输出等于输入；另有压缩消息往返、packet 替换／删除、列表添加等测试。它证明作者针对这些路径设计了可验证行为，**不是 L4D2 真机样本或任意实体改写后全文件保真的测试**。[无改写往返测试](https://github.com/Rupas1k/source2-demo/blob/c9f91d90c7a49fd3a19d7c3bd5963b6d0f634b9f/source2-demo/src/tests.rs#L262)，[packet 改写测试](https://github.com/Rupas1k/source2-demo/blob/c9f91d90c7a49fd3a19d7c3bd5963b6d0f634b9f/source2-demo/src/tests.rs#L1020)

### 依赖与许可

Workspace 声明 Rust edition 2021、最低 Rust 1.79。核心依赖包括 `bitter`、`snap`、`hashbrown`、`rustc-hash`、`thiserror`、`anyhow`、`bitflags`、默认启用的可选 `mimalloc`，以及项目内 macros／protobufs crate；protobuf crate 使用 `prost`、`serde`，构建依赖包含 `prost-build`、`itertools`、`ureq`。更新 protobuf 的构建脚本受 `UPDATE_PROTOBUFS` 等环境变量控制；本次只阅读，没有执行。[workspace 配置](https://github.com/Rupas1k/source2-demo/blob/c9f91d90c7a49fd3a19d7c3bd5963b6d0f634b9f/Cargo.toml)，[核心依赖](https://github.com/Rupas1k/source2-demo/blob/c9f91d90c7a49fd3a19d7c3bd5963b6d0f634b9f/source2-demo/Cargo.toml)，[protobuf 配置](https://github.com/Rupas1k/source2-demo/blob/c9f91d90c7a49fd3a19d7c3bd5963b6d0f634b9f/source2-demo-protobufs/Cargo.toml)，[build.rs](https://github.com/Rupas1k/source2-demo/blob/c9f91d90c7a49fd3a19d7c3bd5963b6d0f634b9f/source2-demo-protobufs/build.rs)

项目声明 `MIT OR Apache-2.0`，附两份许可证。复制代码应保留所选许可证要求的声明；如果只借鉴接口分层，不必引入整个 Rust／protobuf 依赖链。[MIT](https://github.com/Rupas1k/source2-demo/blob/c9f91d90c7a49fd3a19d7c3bd5963b6d0f634b9f/LICENSE-MIT)，[Apache-2.0](https://github.com/Rupas1k/source2-demo/blob/c9f91d90c7a49fd3a19d7c3bd5963b6d0f634b9f/LICENSE-APACHE)

## sdp：更接近目标，但需要 L4D2 profile 和新的保真写入约束

### 读取与写入 API

`SourceDemoParser.parse()` → `prepare()` → `SourceDemo.readHeader()`／`readMessages()` → 可选 `readPackets()`、`readUserCmds()`、`readDataTables()`、`readStringTables()`。默认仅开 header 和外层 messages，内部 payload 以 `SourceDemoBuffer` bit slice 保存。对应 `save(demo, bufferSize)` 可按 options 调用内部 write 方法，再写 header 和所有 messages。这种“容器可读写，深层解析可选”的分层适合离线镜头工具。[parser.ts](https://github.com/NeKzor/sdp/blob/20a965958e64780718235ad150801a214150c276/src/parser.ts)，[demo.ts](https://github.com/NeKzor/sdp/blob/20a965958e64780718235ad150801a214150c276/src/demo.ts)

CmdInfo 显式暴露 flags、viewOrigin、viewAngles、localViewAngles，以及对应第二组字段；每项都有 read/write。Packet 写入遍历实际 `cmdInfo` 数组，因此写端本身可输出四组；阻碍当前 L4D2 样本的是读端固定两组，以及协议选择和 Stop 处理。修改 CmdInfo 可避免解码整个 entity stream，但是否得到期望的游戏回放镜头，还需分别验证相关 flags、两组视角字段及游戏回放模式。[CmdInfo.ts](https://github.com/NeKzor/sdp/blob/20a965958e64780718235ad150801a214150c276/src/types/CmdInfo.ts)，[Packet.read/write](https://github.com/NeKzor/sdp/blob/20a965958e64780718235ad150801a214150c276/src/messages.ts#L75)

### L4D2 适配缺口

| 位置 | 当前行为 | 对 L4D2 的影响／扩展建议 |
|---|---|---|
| `Packet.read()` | `demoProtocol === 4 ? 2 : 1` 个 CmdInfo | 当前四槽样本会错位。应由经验证的游戏／demo／network profile 决定槽数，不能把全部 demo4 改成四槽。[源码](https://github.com/NeKzor/sdp/blob/20a965958e64780718235ad150801a214150c276/src/messages.ts#L75) |
| `readMessages()` | demo4 的所有 command 都读 slot | 当前五字节 Stop 会读入 `prepare()` 添加的 padding。应保留真实文件长度和 Stop 实际 framing，不靠补零掩盖 EOF。[源码](https://github.com/NeKzor/sdp/blob/20a965958e64780718235ad150801a214150c276/src/demo.ts#L123)、[prepare](https://github.com/NeKzor/sdp/blob/20a965958e64780718235ad150801a214150c276/src/parser.ts#L42) |
| `readPackets(netMessages?)` | 默认 demo4 选择 Portal2Engine 表；type 固定 6 bits；未知 type 抛错 | 可注入自定义 class 表，但仍需核验 L4D2 ID、字段长度及版本分支。给 `left4dead2` 改个名字不能证明网络兼容。[源码](https://github.com/NeKzor/sdp/blob/20a965958e64780718235ad150801a214150c276/src/demo.ts#L302) |
| `SvcUserMessage`／`SendProp` | 根据 `isNewEngine()`／`isPortal2Engine` 选不同长度／字段 | 只有浅容器解析通过，不能推出 UserMessage、userinfo、SendTable 深层解析通过。2042／2100 应分别核验，不填猜测偏移。[NetMessages](https://github.com/NeKzor/sdp/blob/20a965958e64780718235ad150801a214150c276/src/types/NetMessages.ts#L489)、[DataTables](https://github.com/NeKzor/sdp/blob/20a965958e64780718235ad150801a214150c276/src/types/DataTables.ts#L65)、[StringTables](https://github.com/NeKzor/sdp/blob/20a965958e64780718235ad150801a214150c276/src/types/StringTables.ts#L119) |
| `SvcPacketEntities` | 保存 isDelta、deltaFrom、baseline、entries、dataLength 和原 data bits | 有 envelope，无 entity 属性解码、baseline 合成或中段起播快照输出器。裁剪／合并需要另建这一层。[源码](https://github.com/NeKzor/sdp/blob/20a965958e64780718235ad150801a214150c276/src/types/NetMessages.ts#L561) |

`examples/custom/strata.ts` 通过继承 `SourceDemo`／`SourceDemoParser` 覆盖 `readPackets()` 和 `readDataTables()`，说明定制 engine 有可参考的扩展路径；但它只是 Strata 的 protobuf 读取示例，不含对应定制 write 方法，也不是现成 L4D2 profile。若采用 TypeScript，可沿这个接口扩展；若工具需与本项目 C++ 集成，移植小型 framing/CmdInfo/bit-span 逻辑通常比引入整个运行时更直接。这是本次工程判断。[Strata 示例](https://github.com/NeKzor/sdp/blob/20a965958e64780718235ad150801a214150c276/examples/custom/strata.ts)

### 原始数据与往返测试的真实范围

`Packet`、`UserCmd`、`DataTable`、`StringTable` 默认保留原始 payload，`readBitStream()` 保存准确 bit 起点和长度，`writeBitStream()` 用 peek 复制而不消费源 cursor。可选深解析会记录 `restData`，写入时拼回。因此**在外层 framing 正确且不重写该 payload 的前提下，可以保留里面未知内容**；遇到外层未知 command 或需要解析却不认识的 NET message，则直接抛错，没有通用可续读的 unknown 对象。[messages.ts](https://github.com/NeKzor/sdp/blob/20a965958e64780718235ad150801a214150c276/src/messages.ts)，[bit slice 读写](https://github.com/NeKzor/sdp/blob/20a965958e64780718235ad150801a214150c276/src/buffer.ts#L189)，[消息解析失败路径](https://github.com/NeKzor/sdp/blob/20a965958e64780718235ad150801a214150c276/src/demo.ts#L123)

UserCmd 的有用细节：每条记录创建新的 `UserCmd`，只在 presence bit 为 1 时赋值，缺失字段保持 `undefined`；write 以 `!== undefined` 输出 presence，不从前一条继承值。剩余 bits 另存 `restData` 并拼回。可借鉴它保留“字段有没有编码”和尾位的策略；它没有证明 L4D2 缺省字段的游戏语义。本地样本标准字段后的三位也应原样保留，不能当作必为零的 padding。[UserCmd.ts](https://github.com/NeKzor/sdp/blob/20a965958e64780718235ad150801a214150c276/src/types/UserCmd.ts)，[逐条读取和 restData](https://github.com/NeKzor/sdp/blob/20a965958e64780718235ad150801a214150c276/src/demo.ts#L160)

其 writer 还不能直接承担可变长度编辑和普遍字节保真：

- `save()` 要求调用者提供完整输出 `bufferSize`，结果固定该长度；没有自动测量实际写入长度。内部 `writePackets()`、`writeUserCmds()` 等按**原 payload bit 长度**分配，增删／扩长字段需另行计算和分配，不能沿用原文件大小。[save](https://github.com/NeKzor/sdp/blob/20a965958e64780718235ad150801a214150c276/src/parser.ts#L66)，[内部 write](https://github.com/NeKzor/sdp/blob/20a965958e64780718235ad150801a214150c276/src/demo.ts#L176)
- header 字符串被读成文本再写入，NUL 之后的原字节不会保留：读取停止收集字符，写入剩余固定区间补零。因此未编辑文件若含非零字符串尾部，就不能保证逐字节相同；应为未改区域保存原 header bytes。[header 实现](https://github.com/NeKzor/sdp/blob/20a965958e64780718235ad150801a214150c276/src/demo.ts#L93)，[字符串编解码](https://github.com/NeKzor/sdp/blob/20a965958e64780718235ad150801a214150c276/src/lib/bit-buffer.ts#L387)
- `prepare()` 总会多加 1–4 字节 padding；`Stop.read()` 把剩余数据全部纳入 `restData`，固定输入长度 save 又裁掉缓冲尾部。这种实现足以使某些原尺寸往返通过，却不等于 Stop／物理 EOF 已正确建模。[prepare/save](https://github.com/NeKzor/sdp/blob/20a965958e64780718235ad150801a214150c276/src/parser.ts)，[Stop](https://github.com/NeKzor/sdp/blob/20a965958e64780718235ad150801a214150c276/src/messages.ts#L166)

`tests/save_test.ts` 确实逐字节比较 Portal、Portal 2 原文件和 save 结果，并有 Portal 2 全部深解析选项开启后的往返。它没有 L4D2、变长镜头/消息修改、四槽 packet、任意区间裁剪、跨文件合并测试。因此可保留其测试形式，不能继承其“已兼容 L4D2”结论。[往返测试全文](https://github.com/NeKzor/sdp/blob/20a965958e64780718235ad150801a214150c276/tests/save_test.ts)

### 依赖与许可

核心实现为 TypeScript，源码使用项目内模块，包含 vendored `inolen/bit-buffer` 的 TypeScript 改版；README 提供 Deno 和 Node 的使用方式。测试依赖 Deno 与 `@std/assert`／`@std/testing`，构建／示例依赖与核心读写层应分开评估。项目是 MIT，vendored bit-buffer 文件还带原作者和修改者声明，应一并保留。[README](https://github.com/NeKzor/sdp/blob/20a965958e64780718235ad150801a214150c276/README.md)，[deno.jsonc](https://github.com/NeKzor/sdp/blob/20a965958e64780718235ad150801a214150c276/deno.jsonc)，[LICENSE](https://github.com/NeKzor/sdp/blob/20a965958e64780718235ad150801a214150c276/LICENSE)，[bit-buffer 许可](https://github.com/NeKzor/sdp/blob/20a965958e64780718235ad150801a214150c276/src/lib/bit-buffer.ts#L1)

## 针对目标操作的建议

以下是基于上述源码缺口的工程建议，不是两个上游项目已实现的功能承诺。

| 目标 | 推荐实施边界 | 当前两项目欠缺的验证／机制 |
|---|---|---|
| 镜头调整 | 优先修改经过确认的 CmdInfo slot、flags、origin／angles；原 packet、UserCmd、table bits 直通 | L4D2 flags／双组角度实际播放语义；仅改镜头是否需要附带其他字段；确认非目标字节完全不变 |
| 保留开头、裁掉结尾 | 可先作为受控裁剪类型，保留原 signon 和所需早期状态，重建文件尾及相关元信息 | 精确 Stop 写法、最终 frames/ticks/time、一致的序列／回放行为；游戏内完整播放测试 |
| 任意起点分段 | 先区分“保留前导状态后快速跳过”和“片段从新起点独立播放”；后一种要求可重建起点状态 | entity baselines、delta 引用、string-table updates、事件定义和 signon 的处理；不能仅删记录／减 tick |
| 合并 | 第一阶段宜输出多片段及播放顺序；真实单文件拼接需明确兼容条件和状态转接 | 相同地图／协议也不足以证明实体与字符串表索引相同；需要验证／重建状态、修正引用并处理重连／换图边界 |

底层推荐保存 `raw header`、每条记录原始 byte span、解析后的公共字段、原 payload bit span、可选 decoded view 和 dirty 标记。未修改的区域直接复制；修改区间才重新编码并计算新长度。遇到内部未知消息，如果还不知道其长度规则，应保留整个外层 packet 并标记不可编辑，不能猜测下一个 message 的起点。这个方向结合了 `sdp` 的可选深解析和 `source2-demo` 的 `Original { start_bit, bit_len }` 写入策略。[sdp 原始 payload](https://github.com/NeKzor/sdp/blob/20a965958e64780718235ad150801a214150c276/src/messages.ts)，[source2-demo 原始区间](https://github.com/Rupas1k/source2-demo/blob/c9f91d90c7a49fd3a19d7c3bd5963b6d0f634b9f/source2-demo/src/parser/demo/writer/packet.rs)

建议验收顺序：每个已确认 profile 的真实样本完成无修改全文件 byte equality；再验证所有未知/尾部 bits；定点改 CmdInfo 后核对只有指定字节改变；再做截尾播放验证；最后才引入任意分段及合并的状态重建。2042 与 2100 分别保存样本、profile 和预期结果，未经验证的 profile 明确拒绝结构编辑。两个上游的 roundtrip 测试提供了可复用的验收方法，但不能替代 L4D2 样本和游戏回放验证。[sdp 保存测试](https://github.com/NeKzor/sdp/blob/20a965958e64780718235ad150801a214150c276/tests/save_test.ts)，[source2-demo 保存测试](https://github.com/Rupas1k/source2-demo/blob/c9f91d90c7a49fd3a19d7c3bd5963b6d0f634b9f/source2-demo/src/tests.rs#L262)
