# Task 4：同机位新旧轮廓对照（2026-12-11）

**已完成，不再执行（2026-12-11）：** [结果分析](task4-shared-render-ab-analysis.zh-CN.md)确认机位一致、placement1→0→1，但三段均在门后5.864单位，near proxy未启用；截图受菜单关闭瞬间影响。用户接受该越界观察，当前无需补采、不回退24点。以下为原操作历史，尤其不能再用同批toggleconsole+jpeg保证正常游戏帧。下一步为[Task5离线接入基础](../../superpowers/plans/2026-12-11-portal-task5-query-entry.zh-CN.md)。

仍使用已安装 **pe-6B197950**，SHA `5b7e9e0ca66cd2e2c1876678f5156fb32d2a8f792ecac33127a40ed20bce112d`，没有新DLL或参数补丁。[本次分析](task4-shared-render-analysis.zh-CN.md)已确认静态查询/地形通过，但“门框内只剩一条门景”尚未归因。本次**只需蓝门一处**，在同一位置和朝向比较共享24点与旧12切平面；不重做双门贴地验证。

## 开始

用新游戏进程，在主菜单运行游戏目录的 `L4D2_Portal.exe`，渲染模式1。控制台：

```text
portal_bsp_phase1 0;
map c2m1_highway;
sv_cheats 1;
god 1;
```

恢复本次同一墙面的两门，蓝约 `(892,3679,-914)`、橙约 `(1023,3679,-914)`，等完全打开。新进程需要一次生产初始化来建立共享轮廓：

```text
portal_source_probe start;
```

朝两门各看2秒，再输入：

```text
portal_source_probe status;
```

仅当 `bounded-production-complete`、active=0、queries=48、模型释放平衡且restartRequired=0时继续。下面不再执行start，也不替换门。

## 操作

### A：共享24点

```text
portal_source_probe calibrate;
sv_noclipspeed;
noclip;
```

记下原noclip速度，关闭控制台等1秒。先移到蓝门前；靠近后使用慢速：

```text
sv_noclipspeed 0.01;
```

复现“门框内只剩一条门景”，**松开移动键，保持这个位置和朝向**。接下来A→B→A期间不要移动、转头或重新放门。

打开控制台执行以下一组。它会记录状态/机位、导出console、自动关闭控制台并保存游戏图像：

```text
echo task4_ab_A24;
portal_source_probe status;
getpos;
getpos_exact;
condump;
toggleconsole;
jpeg task4_ab_a24_20261211 95;
```

该组status应为placement=1；关控制台后静候2秒。

### B：旧12切平面

保持刚才机位，打开控制台：

```text
portal_source_probe stop;
```

**先关闭控制台等待2秒，再重新打开**，让stop在游戏帧中生效。不要移动视角，然后执行：

```text
echo task4_ab_B12;
portal_source_probe status;
getpos;
getpos_exact;
condump;
toggleconsole;
jpeg task4_ab_b12_20261211 95;
```

status应为placement=0。这里stop只切回旧轮廓，已完成的生产模型已释放；共享值仍保留。观察条状缺失是否消失。

### 再次A：确认可重复

同一机位打开控制台：

```text
portal_source_probe calibrate;
```

先关闭控制台等2秒，再打开执行：

```text
echo task4_ab_A24_return;
portal_source_probe status;
getpos;
getpos_exact;
condump;
toggleconsole;
jpeg task4_ab_a24_return_20261211 95;
```

status应恢复placement=1。观察是否回到首次A的表现，然后结束。本对照不改变zNear、孔径常数、frame guard、深度保护或渲染模式。

## 停止

退回可站立地面后关闭本次临时开启的noclip：

```text
noclip;
```

恢复刚才记录的 `sv_noclipspeed`；原值若为5，执行：

```text
sv_noclipspeed 5;
```

然后：

```text
portal_source_probe stop;
```

关闭控制台等1秒，重新打开：

```text
portal_source_probe status;
```

正常退出整个游戏，回复 **A条状/B正常/再A条状** 或 **A、B都条状** 等实际结果即可。图片自动写入游戏的 `screenshots/task4_ab_*.jpg`，console dump为 `condumpNNN.txt`；traversal和production日志仍自动保存。我会直接读取并归档，无需手工整理或上传。

若初始化失败、出现restartRequired或其他错误，停止并退出，不反复start。若某个保存命令提示未知命令，保留提示并反馈，不为截图重做整轮。参考命令来源为新树 `engine/cl_main.cpp` 的jpeg、`engine/console.cpp` 的toggleconsole、`game/client/view.cpp` 的getpos/getpos_exact，以及`vgui_controls/consoledialog.cpp`的console导出；这是用户控制台操作，不增加原生ABI调用。

判据：日志应出现同一颜色、相同机位附近的24→0→24轮廓事件，配合三张图像。只看开关返回值不算实际绘制对照。无论哪组正常，本次都不认证玩家运动、C04或完整渲染生命周期。
