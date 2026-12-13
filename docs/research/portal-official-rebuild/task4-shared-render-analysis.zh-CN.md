# Task 4：共享轮廓实采与极近门景缺失（2026-12-11）

**后续结论（2026-12-11，完成蓝门A/B后）：** 见[固定机位分析](task4-shared-render-ab-analysis.zh-CN.md)。三段机位在门后5.864单位，均未执行near proxy，且截图含菜单关闭瞬间；用户接受该越界观察不算当前问题，暂无补测。不据此追溯豁免此前所有未知帧或认证正常穿越显示。下文是A/B之前的分析原文；其中“下一步A/B”和“显示归因阻塞”不再作为当前执行入口。

**结论：静态生产和地形修正在游戏中通过，两个颜色的共享轮廓确实参与绘制；极近处的视觉验收未通过。** 用户先报告“条状渲染场景出现，随视角旋转”，随后明确为“门框内的门景只剩下一条”。这不是对正常补洞边界的认可，不能记作无异常。下一步是[同一候选、同一视角的新旧轮廓对照](task4-shared-render-ab.zh-CN.md)，只需蓝门一处。

## 归档和实际执行

候选仍为 **pe-6B197950**，SHA `5b7e9e0ca66cd2e2c1876678f5156fb32d2a8f792ecac33127a40ed20bce112d`。本轮没有改动产品源码、构建/更换游戏 DLL、启动游戏、注入、提交或推送。

先保全原始文件到 `.superpowers/artifacts/task4-shared-render-capture-2026-12-11/`，复制前后字节数/SHA 一致。[归档清单](evidence/task4-shared-render-capture-2026-12-11/archive.json)：

| 原始文件 | 字节数 | SHA256 |
|---|---:|---|
| `PortalProduction_20261210_160442_26096_1.jsonl` | 3,699,358 | `d35d42b979a22493c1a20eac7d36d472e3f4e5243cbd16bd5ee3d056d9e3e3bb` |
| `portal_l4d2_traversal.log` | 2,675,435 | `0a78a128fe16c171c6cbf1e529045e038f7e8d72ba358e7a7d74352295d433d6` |

文件名使用采集器时间；本次用户/分析日期为香港时间 2026-12-11，不重命名或改写原文件。

实际门位为蓝 `(891.875,3679.46875,-913.96875)`、橙 `(1023.0625,3679.46875,-913.96875)`，yaw均-90。两向库存为 brush71/114、prop17/27、terrain20/9三角形。生产 outcome `bounded-production-complete`，**48/48** 基础查询、0 unavailable、模型 **811/811**、提取 **198/198**，无 restartRequired。44个可比原始trace一致，4个保持门洞与原墙的预期差异；movementReplacement=false、bspWrites=0。[完整生产分析](evidence/task4-shared-render-capture-2026-12-11/production-analysis.json)。

6个地形请求全部 CompleteStatic，按上轮已固定的比较规则全部通过，其中2个可比字段精确相同。点余量、hull浮点末位和双方clear时原Stab保留的scratch plane/material均原样保存；没有扩大容差或把深hull选中下层brush称作terrain深体积命中。[运行时地形逐项比较](evidence/task4-shared-render-capture-2026-12-11/runtime-terrain-comparison.json)。

新实采输入另在独立进程执行 **19,882** 次原生查询：基础48/48、terrain6/6（精确2）、Ground值1次、Position值4次，模型811/811，零失败。fixture SHA `566d257be5ee18fd4ef84948d70964679917df303cc3f9d80ddae009ebaa04fd`，保留原始几何字和已预变换的远端坐标。[回放记录](evidence/task4-shared-render-capture-2026-12-11/replay-analysis.json)。仍是重建模型/合成world token上的值消费，不是游戏原生Ground/Position或movement接管。

## 显示证据和不能推出的结论

`calibrate` 在 traversal 第1353行启用；本轮实际成功proxy采样为蓝 **16** 条、橙 **13** 条，全部 `outline=24`。没有同机位 `outline=0` 对照或用户图像，不能归因于新轮廓，也不能认定旧路径同样有问题。[完整绘制分析及用户澄清](evidence/task4-shared-render-capture-2026-12-11/render-analysis.json)。

所有采样 zNear=7；蓝eyeDepth约-0.4141至10.2817，橙约2.2737至11.4336。面积从屏幕边缘的小三角到整屏都有：蓝time240.367的面积1.5876；橙time390.958的面积0.5845、bounds `(0.7022,1,-1,1)`，均小于整屏面积4。打印的0.0000仅四位小数，不能据此断言精确退化。用户没有标记具体故障帧，不把任意一条记录直接等同于其所见画面。

采样mesh均firstVertex/firstIndex=0、indexSize=1、顺序索引终点=vertexCount-1；日志还确认5,178次viewmodel前清深度、85次近处旧门框重画抑制。它们证明代码路径执行，不证明GPU stencil覆盖、RT内容或最终像素正确。现有applied日志缺精确camera angles/view/projection矩阵，不能从ndc面积独立区分“遮罩没补齐”和“填入的门景本身缺失”。

## 源码复核和本轮决定

新参考快照仍为 `c6e36f88f0ce10ee115451060d56d3efe0b46c82`。交叉检查两树 `game/client/portal/portalrenderable_flatbasic.cpp` 的 `DrawRenderFixMesh`/`ClipFixToBoundingAreaAndDraw`：主视图、near+.05、视觉1.1扩张、front-clip随相机深度钳制、NDC投影/矩阵恢复。当前共享轮廓只替换侧边界，保留这些合同；没有源码依据把znear改小、缩小孔径或关闭proxy当作本次修复。

新树 `portalrender.cpp:599–704` 与 `portalrenderable_flatbasic.cpp:673–691` 把mask、stencil内清深度、远端backbuffer绘制、fog/depth恢复和stencil回退作为完整流程。仓库仍在 `ModelRender.cpp` 中组合模型mask+near proxy+RTT全屏填充，并使用既有局部保护。这是已知的设计差异，见[旧近裁剪研究](../portal-sdk-2013-extreme-near-rendering.zh-CN.md)；**当前截图/同机位对照缺失，尚不能把这个差异定为本次根因。** 参考Portal路径由PORTAL目标选入，不是L4D2/TERROR原生已存在的renderer。

**Ruling：保留当前DLL，不作猜测性渲染补丁；先做一次A24→B12→A24原地对照。** `PortalProductionProbe::Frame` 的stop只关闭placementEnabled，已发布shared保留；calibrate可重新启用，`RenderOutline`随后选择24点或空轮廓（旧12切平面）。采集已完成、门不变时不重建模型、不更换查询输入。代价是一次有限游戏协助；收益是把“新轮廓回归”与“轮廓无关的显示链问题”分开，避免反复调几何常数。

A24异常、B12恢复、再A24复现，才支持优先调查新边界；两者相同则继续遮罩/RTT/深度合成调查。自动保存截图与console dump补足故障画面和机位，仍不能凭这一个对照关闭整个渲染生命周期。

Task4保持进行中，当前阻塞项明确为近裁剪门景缺失的归因/修复。已通过的静态/地形/共享轮廓执行证据保留；不重做此前双门贴地采集，不恢复旧广泛队列。C04和历史准备故障独立开放。[交付校验](evidence/task4-shared-render-capture-2026-12-11/verification.json)。
