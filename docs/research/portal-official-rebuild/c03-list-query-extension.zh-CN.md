# C03 列表查询增量说明

2026-10-23，承接第一轮分析。产品机制未改变，本次仅扩展只读探针。

实测更新：[第二轮分析](c03-round2-analysis.zh-CN.md)确认全部已观察 BBox 覆盖及 ground 读取有效，普通运动基线关联子项通过。用户两次均手动保存，无明显卡顿／抖动；完整替代接入与 C02/C04 仍独立保留。本文后续“待实测”描述为候选交付时的状态。

## 接入与静态证据

`collect_c03_list_static.py` 核对冻结三模块 hash、六个接口表项，生成三项指纹（原 slot5、服务端 ProcessMovement、新 slot8），保存 `c03-list-static-manifest.json`，不覆盖第一轮 manifest。运行时还通过 engine 的 `CreateInterface("EngineTraceServer003")` 取得真实服务端对象，验证其表及 slot5/8 选择的共享函数；客户端沿用 SDK 实际接口。

slot8 为 `engine+0x17a240`：ECX=self，栈参数依次 ray、list、mask、filter、trace，`ret 0x14`。入口反汇编中 ebx+8/+c/+10/+14/+18 对应这五项；`engine+0x17a325` 是内部回退 slot5 后的返回位置。detour 原样转发一次，仅记录 list 地址，不读候选数组，不改变列表准备／缓存。

old-buttons 的 SDK 偏移为 CMoveData+0x28，编译期断言保护。新增连续反汇编从两端真实 FullWalkMove 表项开始：server+0xf9720／client+0x100850 测试 mv+0x24 的跳跃位；server+0xf9736／client+0x100866 在释放分支清除 mv+0x28 的同一位。另一普通分支为 server+0xf9780/+0xf9796、client+0x1008b0/+0x1008c6。这为当前／旧按钮的解释提供实际二进制依据，不能仅因 SDK 声明存在而宣称整个 CMoveData 语义已验证。

ground 在每次 start 前绑定一次：服务端复用 `PortalNativeFallProbe::InspectServer` 的 native save-datamap 身份／类型／字段大小校验资产；客户端复用 SDK 的 `CBasePlayer.m_hGroundEntity` RecvTable 查找，并拒绝零、负数或超界偏移。回调只针对本次已绑定 local player 做受保护复制；不调用 getter、遍历元数据或写游戏状态。未绑定明确未知，不回退硬编码字段。它观察逻辑 ground handle，不等同于 C04 的 VPhysics 代理。

## schema2

沿用 schema1 的事件编号及 payload，追加 `ListRay=13`，Ray/mask/filter/trace 与 EngineRay 相同，d[22] 为 list 参数。保留原 root/parent，因此 `BBox→ListRay→EngineRay` 是一次外层 BBox 的内部回退。

移动事件新增前／后 d[9]/d[25] old-buttons（valid bit8/9），d[10]/d[26] ground handle（bit10/11）。header `groundOffsets=[server,client]`，0 表示该域未绑定。解析器保留读失败为 null，绑定缺口列于 `stateGaps`；有绑定但读取失败会使 quality=partial。duck 状态和真实预测重放尚待按需补证。

解析器对 schema2 必须满足双域原有主链、共同 cmd/tick，并检查**每一条** BBox 是否有最近归属于它的 slot5／slot8 查询。`bboxDetails` 保留查询与 fallback 的具体 seq，`bboxCoverage` 汇总 total/covered/missing/direct/list/listWithFallback。绕过 BBox 的最外层引擎查询归入 `auxiliaryQueries`；内部回退不重复算辅助查询。NativeRay 是模型子查询，不代替最终 Engine 查询。

schema1 仍保持历史最小门槛，另输出新覆盖统计与状态缺口；因此旧第二份日志的 exit0 不会被改写为“完整覆盖”。实际第一轮回放仍为 13,234/14,278 事件、670/720 组共同命令，双方各 3,539 条 BBox 缺失引擎后代，与原报告一致。

此次没有打开尚未验证的客户端 Categorize/Try/Step hook，也没有宣称辅助 caller 已完成 ground/stuck 命名。第二轮先拿完整列表查询实际样本，再决定是否需要观察列表准备入口或补阶段。C02、C04 仍独立保留。

测试操作见 [第二轮采集](c03-round2-game-capture.zh-CN.md)。构建、测试、独立审查和部署身份以候选 manifest 为准；测试者尚未实测前不宣布运行覆盖完成。

## 交付检查

- Python 全发现 35 项通过（C03 20 项），C03/C04/文件日志 policy/runtime 四组 C++ runner 通过。新协议、漏采门槛和 ground 未知状态均有失败后通过的测试记录。
- Debug Win32 DLL 与 Launcher 构建通过；DLL 保留既有 convar.cpp 的 5 个 C4355 警告，0 错误，Launcher 无警告。
- 一次独立只读审查结论为 Ready for test，无 Critical/Important/Minor 待处理项。实测覆盖、性能和 ground 绑定有效性仍待本轮游戏数据；C02/C04 不因本次交付获得验收。
