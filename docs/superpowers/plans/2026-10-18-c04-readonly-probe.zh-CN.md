# C04 只读接入探针与 C02 补充验证

基线：`codex/portal-official-mechanism`，`70f5f92`。约束继承 2026-10-10 scope 与 rebuild plan；本次仅执行用户授权的接入调查和观测准备，不改变碰撞结果，不开启官方物理接管。BSP 分支及已部署产物保留。

1. **ABI 证据**：冻结目标 server/vphysics 的哈希、调用点、虚表、栈清理、玩家代理字段及读写阶段。四参数参考 solver 不能替代目标六参数接口；未知附加参数只记原值。
2. **采集基础设施**：先验证容量上限、跨 capture 失效、事件配额、丢样统计，再实现默认关闭的进程内探针。明确启用时验证文件身份、PE 和入口字节；只转发自然调用，不追加物理查询、不改引擎字段。
3. **接入与日志**：观察 PostThinkVPhysics、UpdateVPhysicsPosition、ShadowUpdate、solver、controller Update/GetShadowPosition/GetShadowVelocity，以及 native TraceBox/DestroyCollide。回调内仅做有界内存拷贝；结束采集后写独立日志。停采、地图切换和实体更换使旧 capture 失效；失败不冒充无事件通过。
4. **C02 补证**：保留离线 allsolid 反例和严格模式失败，重跑 native 查询验证；准备真实查询参数、trace 原字节和销毁事件采集。借用模型绝不释放，未观察创建的地址复用不能视为完整生命周期证明。地图几何及 movement 可用性须由后续实测确认。
5. **交付**：x86 构建、便携策略测试、日志解析器负例、静态 ABI 校验；一次独立审查；给出候选 DLL 身份、明确游戏测试步骤、未闭合项与下一阶段建议。

验收：源码/独立测试/构建可验证；未取得玩家日志前，C04 只到“可观测接入候选”，C02 地图级语义不宣称完成。采集期间关闭 BSP 挖空与传送，不要求玩家先体验穿门。

接口约定：固定事件编号及 payload schema 由探针和解析器共享；capture epoch 与 active command 分开，禁止把最后一个命令当成当前命令。每次只开始一个采集，日志写失败保留缓冲并允许重试。创建失败只删除本探针尚未启用的 hook；启用失败尝试禁用本探针目标，保留 trampoline，要求重启。启用后 DLL 固定驻留到进程退出，停止命令仅停止采集。仓库没有已验证的全局热卸载协议，本轮不补做 C08。
