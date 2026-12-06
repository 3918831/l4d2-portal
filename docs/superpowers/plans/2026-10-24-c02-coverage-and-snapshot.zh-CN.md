# C02 分调用点覆盖与几何取证实施计划

> **For agentic workers:** REQUIRED SUB-SKILL: Use superpowers:executing-plans. 按任务执行，不改变游戏碰撞结果。

**Goal:** 修正首轮采样盲区，保存可重放的局部碰撞模型输入，交付下一轮有明确覆盖反馈的只读候选。

**Architecture:** 纯策略层负责调用点分类、区域余量、独立配额和几何快照；运行层只在 start 创建模型，查询回调内记录，不自动重建或回写。C02 schema2 在同一 sidecar 保存几何、查询和计数，分析器兼容 schema1，并区分几何差异、结果元数据差异及覆盖质量。

**Tech Stack:** Windows x86、MSVC v142/C++17、既有原生 slot36、Python unittest。

**Spec:** `docs/research/portal-official-rebuild/c02-round1-analysis.zh-CN.md` §5，以及已批准的官方机制范围文档。

## Global Constraints

- 在 `codex/portal-official-mechanism` 当前工作区承接；保全所有既有未提交资产和 BSP 分支 `f32267b7a16ce56b4505305fb97f44d4b25584e9`。
- world-brush-only；不改 BSP、filter、借用列表或原 trace，不开启代理，不修饰 native allsolid。
- 区域半宽 192、收集半宽 200、模型上限 256；快照只复制已验证的 planes/contents/索引，不猜测 BSP surface 字段偏移。未取得的面材质明确 unavailable；原 trace 的 surface/entity 原始字段继续保留。
- 用户已授权按建议继续；本计划是已批准方向的执行细化，无需再次目标确认。使用当前分支，不另开工作区；基线快照与审查包保留，不自动提交混合历史修改。
- 游戏指令逐条以分号结尾；需要角色操作的 start/stop 分开，便于复制。

## Review Focus

- 四象限周期与 direct/list 分支：共享配额不能饿死某个调用点；位置检查仍每次采样。
- 先范围外再回到区域：只对区域内调用推进 stride，非法/旋转 Ray 分开统计，整段 hull 越界不能当通过。
- 持久化真实构模数据：保留位级 plane 输入、来源索引、创建顺序、编译 merge 参数；释放后保存不得读悬空指针。
- 损坏/截断/不配对日志：不得因 metadata 多了就绕过 C03 完整性和输入不变验证。
- 只有第一个地面 caller 或只有 miss：不得报告完整地面/重叠语义覆盖；指针差异不当作可复用身份。

### Task 1: 调用点分层采样和区域诊断

**Files:** `src/Portal/PortalQueryComparisonPolicy.h/.cpp`、`tests/PortalQueryComparisonTests.cpp`。

**Interfaces:** `Site` 共 12 类（BBox list/direct、hull list/direct、ground0–3、position、utility hull、server loop、other）；`ClassifySite(domain,rva)`、`RoleForSite(site)`、`InspectRegion(ray,region)`、`Sampler::Take(domain,site,eligibility)`。每域各 site 配额分别 64/64/64/64/32/32/32/32/128/32/32/32，总上限 1216；普通 site 对区域内 seen 每8次采样，position 每次。逐 site 保存 seen/inside/selected/outside/unsupported/invalid/stride/limit。

- [x] 以首轮四 caller 序列先复现旧采样只选第一象限的失败；再覆盖独立域/direct 分支、区域外不推进 stride、配额边界、完整 hull 余量。
- [x] 实现策略，保留原角色分类及 `Inside` 兼容接口；`Reduction` 行为不改变。
- [x] `tests\run_portal_query_comparison_tests.cmd` 通过并记录 RED→GREEN。

### Task 2: 自有几何快照和运行集成

**Files:** 同策略文件、`src/Portal/PortalQueryComparison.cpp`、策略测试；如需序列化复用，新增 `PortalQueryComparisonCapture.h/.cpp` 并接入项目/runner。

**Interfaces:** `GeometrySnapshot` 保存 brush/type/firstSide、原始和本地 planes（4 floats/plane）、plane/side 索引，`CaptureGeometry(view,brush,center,out)` 返回 bool；运行模型拥有快照。schema `c02-live-query-2`：header 带 map、merge、geometryCount；随后 type=geometry 行，query 增 site，footer 保留角色总数并增加逐 site 计数与最新余量。

- [x] 先测试盒体六平面与一般 brush 的平移、索引和位级序列化 roundtrip；非法面/非有限中心拒绝，输入不变。
- [x] start 一次性复制完整建模输入、按该快照编译；stop 释放自有模型后保存仍只访问自有值。记录真实编译顺序；source surface 标注 unavailable。
- [x] start 输出区域中心，status 输出最新 sweep 余量和逐调用点 seen/selected/excluded；不在热路径打印每条查询，不自动跟随重建。
- [x] 策略、序列化测试通过；保留原输出不变保护和故障处理。

### Task 3: schema2 校验与语义分栏

**Files:** `tools/analyze_portal_query_comparison.py`、`tests/test_portal_query_comparison_log.py`，可提取专用 schema 辅助文件。

**Interfaces:** 兼容 `analyze(rows,movement=None)`；新增 geometry 验证（计数/唯一 brush/planes/模型引用/位级本地输入），site 覆盖与四象限独立缺口；结果单列 plane/surface/entity 差异、命中/重叠阳性统计和同 fraction 的模型竞争。指针仅同次调用证据，不做跨帧复用。

- [x] 先测试仅第一象限不能通过、坏快照拒绝、site 与 caller 不符拒绝、footer 计数不符拒绝、metadata 差异不冒充几何误差。
- [x] 实现 schema2，旧三份采集保持 complete/incomplete 和已知差异计数，`replacementApproved=false`。
- [x] 运行全部 Python tests，通过；验证 C++ 输出可由真实 Python parser 解析，避免手工 fixture 掩盖写出格式错误。

### Task 4: 验证、审查和实测交付

**Files:** 新候选文档 `docs/research/portal-official-rebuild/c02-round2-game-capture.zh-CN.md`、阶段/能力资料；本计划独立 `.superpowers/sdd/` 与 `.superpowers/artifacts/`。

- [x] 运行 26 组 C++ runners、全部 Python tests、Debug x86 solution（独立输出目录，x64 host），保存结果。
- [x] 用包含本轮修改前副本的审查包做一次独立最终审查；重要问题按失败用例修复，不混入其他分支资产。
- [x] 冻结源码/测试输入 SHA 与 DLL/EXE/PDB，确认 BSP 分支不变；游戏未运行时按已有授权部署并核对哈希，不启动游戏。
- [x] 写定点步骤：到目标墙角/坡边再 start，数步折返并蹲跳，status 检查范围和缺样项；所有命令以分号结尾。说明当前只采集，不验收完整 trace 替换、重叠或 C04。
