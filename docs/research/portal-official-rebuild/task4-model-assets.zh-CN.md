# Task 4：实际门模型的离线尺寸依据（2026-12-07）

**2026-12-08 更新：** 复用这些资源，已有 Crowbar 读取器确认两者 poseToBone 为单位矩阵、flags=0、linearBoneOffset=0，导出网格各 2,070 行均 bone0/weight1；结合最新游戏矩阵完成 24 点离线映射。详见[新实采分析](task4-metadata-pose-analysis.zh-CN.md)。下文“变换尚未核实”描述本资源测量检查点；挂载身份、所有动画/姿态和最终游戏孔径仍未认证。

用户提供目录 `K:\求生之路2\求生之路相关\mod及其修改\传送门模型+枪模型\models\blackops`。其中是编译后的 MDL/VVD/VTX/PHY，没有原始 QC/SMD/DMX。现已通过现成工具导出网格，获得可复核的 24 点门面轮廓，并据此修正纯值孔径模块的容量；**尚未认证游戏内的变换、动画与最终可穿孔径**。

## 资源身份与方法

1. 将 `portal`、`portal_og`、`portal_sides` 的 16 个模型文件复制至忽略目录保存原始字节和 SHA-256。
2. 用已有 Valve `vpk.exe`，仅提取游戏 `left4dead2/addons/传送门模型.vpk` 与 `传送门模型+枪模型.vpk` 的对应文件。两包的 16 个文件均与用户目录逐字节一致；5 个相关 VMT 也一致。这消除了这两个包之间的资源差异，尚不等于证明整个运行时挂载优先级。
3. 使用 [Crowbar CLI 0.68-v1](https://github.com/UltraTechX/Crowbar-Command-Line/releases/tag/0.68-v1) 导出 QC/SMD；原作者曾在[官方公告](https://steamcommunity.com/groups/CrowbarTool/announcements/detail/1610513461633227353)介绍该命令行项目。工具 SHA-256 为 `4b5fc8f5092448c1f8fe12f6849bf8ee3996406f02109ec90ab800c6cf145b2a`。导出文件是重建结果，不能称为原始建模源文件。
4. 分析导出的**文本**顶点/三角形，按平面提取只出现一次的边，核对闭合凸轮廓；没有新写 MDL/VVD/VTX/PHY 二进制解析器。REA `capture_process_scenario` 明确返回 Windows PTY 不支持 descendant cleanup；按其恢复说明保留该限制。这里的工具执行记录是普通 Windows shell 证据，不冒充 REA Evidence；引擎 ABI 证据仍来自已有 REA 记录。

完整身份、工具、源目录、导出 SHA 和轮廓坐标见 [model-assets.json](evidence/task4-static-calibration-2026-12-07/model-assets.json)。原始副本、导出文件、分析脚本及日志位于 `.superpowers/verification/task4-static-calibration-2026-12-07/model-assets/`。VPK 首次选定文件提取虽返回 0，但日志报告目标目录不存在，不能算成功；创建目标目录后重提并逐文件核对 SHA，才纳入结果。Crowbar 为 Windows GUI 子系统程序，使用隐藏窗口、等待进程结束的方式顺序导出。

## 测量结果

以下为 Crowbar 导出的 SMD 坐标，不能跳过 bone/model/world 变换直接当成运行时坐标。

| 对象 | 实测或导出结果 | 用途限制 |
| --- | --- | --- |
| 两色门模型 | 各 690 个三角形、408 个唯一位置；几何边界相同，材质名分别为 `blborder` / `ogborder` | 整个模型还包含分层动画边框 |
| `SMD y=0` 的填充门面 | 25 个点、24 个三角形、24 条边界；严格凸、无非流形边 | 作为真实门面的候选轮廓，等待运行时坐标对应 |
| 门面宽度 | x 从 `-31.661100` 到 `31.659599`，全宽 `63.320699` | 保留小幅不对称，不重造理想椭圆 |
| 门面高度 | z 从 `-53.948399` 到 `53.948399`，全高 `107.896798` | 贴地应使用轮廓最低支撑点，不固定减 54 或 56 |
| 内部分层几何 | 18 点边界，宽 `58.580002`、高 `97.525596`，多个深度层 | 不能把动画边框内层误当完整门面 |
| QC `$bbox` | `(-13.492,-32.25,-54.25)` 至 `(8.25,32.25,54.25)` | 包围盒有余量/不同坐标用途，不能充当孔径 |
| `portal_sides` | 宽 96、高 140、厚 2 | 另一模型，不作为两色门的孔径 |

![门面轮廓与旧尺寸假设比较](evidence/task4-static-calibration-2026-12-07/model-outline.png)

实际模型使用 `sprites/blborder` / `ogborder` 的透明动画材质；仓库 renderer 在写 stencil 时会强制替换为 `dev/write_stencil`，再绘制原模型，随后单独绘制边框。目录中还存在 `portalblue/portalred` 的实时纹理材质，但不能仅凭这些文件就认定它们定义模型边界。near-plane proxy 的扩张仍是显示补偿，不是孔径测量。

## 已落地与剩余条件

`PortalApertureQuery` 的上限由 16 点调整为 32 点，边表共享同一容量，避免截断实测 24 点轮廓。新增夹具保留全部 24 个点；先观测 16 点版本在完整 hull 和贴地断言失败，再验证修改后通过：孔径共 9 组，校准共 10 组，owner 11 组回归通过。测试还证明包围盒内的 hull 仍可能被曲线边角挡住，以及 90° roll 后最低支撑点由侧边决定。

夹具只作为几何测试输入；没有把它标成运行时已认证的 Observation，也没有据此改变生产放置/渲染/移动。下一步仍使用[静态提取候选](task4-static-calibration-capture.zh-CN.md)观察真实模型 bounds 和 draw frame，再结合模型骨骼、缩放与放置变换完成统一坐标映射。该采集同时补充静态几何数据，因此用户仍只需恢复门位并分别看两扇门，不增加过门、跳跃或蹲伏操作。
