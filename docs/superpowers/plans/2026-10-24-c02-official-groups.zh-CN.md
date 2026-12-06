# C02 官方分组离线模型实施计划

> **For agentic workers:** Use superpowers:executing-plans，按任务执行、最终一次独立审查。用户已批准上一轮报告§6的方向，继续执行，不重复请求目标确认。

**Goal:** 在不改BSP和游戏DLL行为的前提下，用冻结L4D2 vphysics实际构建官方职责分组，验证平墙/地面/天花板/斜角门洞及出口障碍。

**Architecture:** 纯值几何模块根据官方PortalSimulation的平面分组规则生成自有凸体；每组一次ConvertConvexToCollide。独立x86进程查询各组，远端使用链接矩阵导出的origin/QAngle；实际输出交给上一轮官方结果合同，保留原始solid flags。通过平面烘焙远端模型做独立交叉检查。

**Tech Stack:** Python3.14标准库，C++17/v142/x86，已验证VPhysicsCollision007 slot2/8/14/16/37；本地Portal源码。

**Spec:** [已批准的下一阶段§6](../../research/portal-official-rebuild/c02-offline-replay-and-contract.zh-CN.md#6-下一阶段入手点)。本文件记录本轮具体设计与执行，不扩大为玩家碰撞回写。

**执行修订：** 初始 planes 构建出现 12 个 tube 漏检；核对目标 slot8/28 字节 CPolyhedron 值布局后，切换到官方 polyhedron 构建入口。保留原失败与同程序 planes 对照，不改几何尺寸或放宽阈值。裁剪内核仍为研究 halfspace 算法，不能宣称官方 float 裁剪已移植。

## Global Constraints

- `codex/portal-official-mechanism`原地推进；HEAD bd6ae1b264807c3c0f820678dc6620caa3bdd53c、BSP ref f32267b7a16ce56b4505305fb97f44d4b25584e9保持；保全现有dirty资产，不混合提交/清理。
- 仅新增研究工具/测试/证据，不部署、启动、注入游戏；真实实体阻挡与C04保持后续运行关口。
- local world平面为forward≥planeDist+.1；local wall为forward≤planeDist−.01、四边孔外分片；tube深1、后移.01、厚.1；孔半宽32.1/半高54.1，hole detector另为32*.98/54*.98、前界−.5、后界−500。
- 本轮采用halfspace交集构造有界研究凸体；初始ConvexFromPlanes只保留失败对照，当前用已验证ConvexFromConvexPolyhedron编译，不冒认与官方CPolyhedron裁剪/ConvexFromConvexPolyhedron在退化边界上数值完全相同。数值容差明确，缺失/无界/非有限几何拒绝；空交集与unavailable区分。
- 保留Source角度/矩阵手性；hull始终世界轴对齐，不能把Ray.extents当向量旋转冒充OBB。远端模型origin/angles接受实际原生查询。
- 原生allsolid/trace不修改，不以旧BSP全字段相等为门槛。

## Task 1：平面分组、来源和坐标系

Files: `tools/portal_group_geometry.py`, `tests/test_portal_group_geometry.py`。
Interfaces: `Plane(normal,dist,source)`, `Convex(planes,brush,contents)`, `Frame(center,angles)`；`clip(convex,planes)->Convex|None`；`build_groups(brushes,frame,simulate_wall=True)->dict[str,tuple[Convex,...]]`；`link_transform(entry,exit)->(matrix,translation,angles)`。

- [x] RED：断言world/墙两侧分离、四片tube、原输入不变、非相交墙保留、禁用full-wall时tube仍存在、非有限/无界/坏法线拒绝、来源标签保留；平移/倾斜/地面/天花框架变换往返。
- [x] 实现有界半空间交集与维度检查；官方候选AABB用于筛选而非裁剪；world/wall masks分开，保留官方FastRemove顺序与upper/lower/left/right分片顺序。
- [x] GREEN：`python -m unittest discover -s tests -p test_portal_group_geometry.py`全部通过。原nativeABI与产品文件不动。

## Task 2：实际compound查询与独立形状对照

Files: `tools/portal_group_experiment.py`, `tests/test_portal_group_experiment.py`, `docs/research/portal-official-rebuild/evidence/collision_group_probe.cpp`, `build-c02-group-probe.cmd`, `run-c02-group-probe.ps1`。
Interfaces: 消费Task1分组；生成`group_inputs.h`及带digest的numeric bundle；`evaluate(bundle,rows)->dict`校验全部模型/查询身份、护栏、Ray、balance，再将实际raw候选交给`portal_trace_contract.environment`。

- [x] RED：缺行/重复/坏schema/非有限输入/guard与balance失败不可通过；中间门洞与门框的输入期望明确；remote pose与烘焙模型的查询必须对同一原始Ray。
- [x] 构建场景：平墙、墙↔地面、天花板、斜角；空出口/实心出口障碍，至少中心穿入、零长度门中占位、退回、四侧门框、洞外remote gate、出口阻挡、初始重叠→离开与终点占位。完整世界AABB hull含非对称startOffset；查询也包含point。
- [x] 原生RED→GREEN：仅核对哈希后加载vphysics及依赖，记录模型数量、逐组raw84和原始Ray，按official职责每组compile一次；模型姿态与烘焙远端独立查询对比（既有.002 fraction/.05位置/.01法线阈值），保留原始差异与固有allsolid反例。
- [x] 对实际native结果运行官方值合同；未覆盖的实体候选/代理/游戏运动过程明确标记，而非用合成体宣称NPC已验证。

## Task 3：证据与进入游戏前的决定

Files: `docs/research/portal-official-rebuild/c02-official-groups.zh-CN.md`，同目录phase/matrix；evidence/c02-groups-2026-10-24/结果与身份清单。

- [x] 保存官方源码行号/哈希、生成bundle/程序/目标/输出身份、原生结果及失败记录；复验314冻结输入/BSP ref。
- [x] Python全套与本轮原生实验通过后做一次独立审查，处理阻塞问题。把上轮ground阈值例和seed哈希口径的minor整理另列，不混同为产品问题。
- [x] 给出阶段结论：分组离线实际证明了什么、仍有哪些数值/几何/运行限制、下一步是否准备只读shadow；确实需要游戏时再提供带分号的明确步骤。

## Review Focus

1. 空交集不是缺失几何；未知模型不能静默变成通道。
2. Source手性与远端模型变换正确，AABB hull不能伪旋转；左右/上下非对称障碍能揭示镜像错误。
3. 对照使用实际不同模型构建路径，不能让两个标签共享同一次结果而伪造验证。
4. 官方world/wall/tube/hole职责、mask、选择顺序及solid例外来自源码；研究数值裁剪差异必须公开。
5. 并未执行玩家movement/物理代理，离线停留查询不能写成游戏停住已实现；原BSP和现有产物不变。
