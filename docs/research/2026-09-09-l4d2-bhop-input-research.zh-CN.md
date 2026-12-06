# L4D2 连跳：输入辅助与状态修改的源码边界

日期：2026-09-09。范围：`c2m1_highway`、固定环境、单人基本移动与 bunnyhop。仅研究作者公开工具代码／教程；未运行插件或游戏，不使用泄漏引擎源码，不宣称已完成实机连跳。

## 自动接跳与空中转向是两件事

TAS-Kit 当前提交 `29f92e54c3daa35a0dd81d82fe17d17cc01733b8` 的 `TLS_Think()` 自动连跳分支读取接地实体与 MoveType，空中禁用 `IN_JUMP`、恢复接地后解除禁用；没有在该分支计算水平加速或路线。房主方案则发送 `+jump`／`-jump`。前者修改 `m_afButtonDisabled`，不能称作已经形成可复现的原始 usercmd 日志，但可参考其接跳条件。[tls.nut:529](https://github.com/sw1ft747/TAS-Kit/blob/29f92e54c3daa35a0dd81d82fe17d17cc01733b8/scripts/vscripts/modules/tls.nut#L529)、[房主分支:356](https://github.com/sw1ft747/TAS-Kit/blob/29f92e54c3daa35a0dd81d82fe17d17cc01733b8/scripts/vscripts/modules/tls.nut#L356)

同作者另有更直接的输入层参考 **SM-AutoStrafer**。README 称其用于作者的 Dead Air 跑图，并说明算法部分移植自 HLStrafe／SourcePauseTool。核对提交 `be031aad9eabdb314bccebd8052db7dfe6dab8af`：`OnPlayerRunCmd()` → `PerformStrafe()`，仅在空中、步行 MoveType 且未按方向键时工作；读取实体水平速度，求转向，再写命令的 `move[0]`、`move[1]`，普通模式还写 `angles[1]`。此执行路径没有写实体速度或位置。[README](https://github.com/sw1ft747/SM-AutoStrafer/blob/be031aad9eabdb314bccebd8052db7dfe6dab8af/README.md)、[输入处理:147](https://github.com/sw1ft747/SM-AutoStrafer/blob/be031aad9eabdb314bccebd8052db7dfe6dab8af/sm_autostrafer.sp#L147)、[命令输出:205](https://github.com/sw1ft747/SM-AutoStrafer/blob/be031aad9eabdb314bccebd8052db7dfe6dab8af/sm_autostrafer.sp#L205)

**推论：自动接跳处理跳跃时机；air-strafe 处理空中的输入方向与视角，使引擎计算加速／转向。二者组合才是移动控制器，仍不等于路线搜索器。** 引擎输出速度是观测值，usercmd 的 forward／side move 是输入值。

## TAS-Kit 不能整体当作纯输入工具

作者 README 明说工具改变游戏行为、状态和随机种子；其中 “Totally Legit Scripts” 是模块名称，不能据此证明规则保真。[README](https://github.com/sw1ft747/TAS-Kit/blob/29f92e54c3daa35a0dd81d82fe17d17cc01733b8/README.md)

还要区别版本：当前 `tls.nut` 未找到 README 所列 AutoStrafer 实现；历史提交 `da0f0375bc4a92aea4b84885aa78ace440c3b5bc` 确有该分支，读取速度方向后调用 `TP(hEntity, null, eAngles, null)` 改朝向。此证据是**朝向修改**，不能误写成直接设置速度，也不能当成当前版本仍有该功能。[历史 tls.nut:488](https://github.com/sw1ft747/TAS-Kit/blob/da0f0375bc4a92aea4b84885aa78ace440c3b5bc/scripts/vscripts/modules/tls.nut#L488)

对本次验证，直接填入位置／速度会绕过待验证的输入→运动结果关系。应只让控制器产生动作，再独立观察引擎结果；这与上轮 Movement Reader 默认 explay 的风险相同。[上轮工具核查](2026-09-08-l4d2-tas-tools-research.zh-CN.md)

## 站立、蹲伏与限速仍需目标环境测量

作者实操教程区分站立和蹲伏连跳，并描述蹲伏加速、失败减速和地形影响；这说明蹲伏应是明确的输入策略，而不是把跳跃键一直按住即可。[BHOP 101 作者教程](https://steamcommunity.com/sharedfiles/filedetails/?id=3054245146) 此处仅采用技巧分类，不采用其未经当前环境验证的定量／绝对表述。

SM-AutoStrafer 虽然读取 `sv_airaccelerate`，却写死 `frametime=1/30`、局部 `wishspeed_capped=30`，其加速估算旁还注释掉摩擦属性项。[初始化:50](https://github.com/sw1ft747/SM-AutoStrafer/blob/be031aad9eabdb314bccebd8052db7dfe6dab8af/sm_autostrafer.sp#L50)、[估算:282](https://github.com/sw1ft747/SM-AutoStrafer/blob/be031aad9eabdb314bccebd8052db7dfe6dab8af/sm_autostrafer.sp#L282) 这些是工具模型假设，**不是当前 L4D2 的已核实参数，也不是玩家总速度上限**。没有从本次材料取得目标 build 的站立／蹲伏完整速度限制证明。

研究建议：先以纯输入在平地对比走跑、连续接跳、接跳加空中转向，并分别测试站立／蹲伏；记录每 tick 输入、接地、姿态、水平速度及落地损速，再扩展到地图坡面。确定控制器可重复后才接路径优化。不得将本笔记理解为插件已安装或实验已通过。
