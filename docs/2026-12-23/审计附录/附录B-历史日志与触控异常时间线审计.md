# 画世界 Pro（Proton / Wine）历史日志、配置与二进制只读逆向报告（子代理 B）

> **【主控交付补充说明】** 本文是**最终补丁部署前的基线审计快照**，正文中的「当前」「现网」均指**部署前基线时刻**（当时原版 `wintab32.dll` sha256 `80d415cb…`、原版 `XWinTabHelper.dll.so` sha256 `359a26ba…`；Proton 共享目录自带的 `wintab32.dll` sha256 `db35e6fe…` 至今未动）。**最终已部署版本**是 PE `wintab32.dll` v2（sha256 `e9e101405e72974aeb9e63f268a480ba0fb80c7a9383d6b6f4987a852f2264b4`）与原生 `XWinTabHelper.dll.so` v4（sha256 `e8c5382b7bc2c966b6d073f8852d47b92518b20e93e843e71ada77c48e7ad313`），均已写入生产 prefix、`manifest.json` 与 `patched-binaries/`。实时状态请以只读命令 `python3 "/home/<user>/Documents/Codex/2026-12-23/x20-steam-proton-huashijie-pro-gg/outputs/hsj_tool.py" status` 与[主报告](../画世界Pro-Proton问题优化报告.md)为准。
>
> - **触控侧两项核心修复在基线审计后才最终定型**：① 首版补丁 helper（v1 `295f0c2a…`）把 XI1 `input_info` 迭代器的 `rem`（剩余 **class 条数**）误当**字节数**比较，导致真机笔排在列表靠后时 `Load()=1` 但选不到设备——这是「启动看脸」的直接代码级根因之一；② PE `wintab32.dll` v1（`b00ec1ce…`）存在队列外全局光标同步标志被旧 normal 包抢走、`pkTime` 未来漂移、Peek/Get 截断不一致三处缺陷。两项均已修复并部署为 **helper v4 + PE v2**（helper 另有 v3/v4 两轮 reply 越界读纵深加固）。详见附录 A、附录 D 与主报告问题 1。

> 约束与口径：全程只读检查 prefix、AppData、转储、配置与历史会话，未启动/结束画世界，未改注册表、INI、数据库。文中 `LIVE` 指当前 prefix 的 `AppData/Local/HuashijiePro/log/`，`RESC` 指救援快照 `/home/<user>/画世界Pro-卡死救援-20261112-140121/HuashijiePro-AppData/log/`。账号、token 与加密字段均已脱敏。版本全为 `3.4.6` build `463`（引擎构建 `2026.10.19`），Qt `6.12.0`，GPU `AMD Radeon 780M`（radeonsi / RADV Phoenix，OpenGL 4.6）。

## 0. 一页结论（先看这里）

1. **每次启动都打印 `TabletInputManager ... api=1 ... success=true` 不能证明压感可用。** 反汇编 `TabletInputManager::initialize/applyApi`（`hsjpro.exe` `0x1401a0e80` / `0x1401a0790`）显示：它只是通过 `QWindowsApplication` vtable `+0x38/+0x40` 切换布尔开关并立即回读，回读一致即报 `success=true, restartRequired=false`；而真正 WinTab `WTOpenW` 是否成功、设备是否有压力包不在该判据内。证据强度：**高（代码+日志）**。
2. **启动后触控异常在日志里有两种截然不同、可区分的形态，都不是 `activeApi` 失败：**
   - **形态 A：笔完全变鼠标**（典型 run 8、run 59 中段）：`stylus press` 归零或极少，取而代之的是 `【HsjPaintView】 ... 鼠标按下 LeftButton` / `RightButton`，右键变 `pickcolor-begin right=true`，压感自然为 0/固定。run 8（10-20 `23:14:56` 切 `api=1` 后）日志 `activeApi=1 success=true` 但 `stylus=0`、左键鼠 77、右键鼠 5，用户 23:15:53 原话“**没有，还是靠识别速度来模拟**”。
   - **形态 B：Stylus 事件到了 Qt，但压力贴 0/1**（run 14 铁证）：`device="wintab"` 的 `stylus press` 正常出现（`mouse=0`），但内置检测器连续报 `HsjPaintView.cpp:1036 [StylusPressure] no pressure data ... samples=40/44/52 distance=1024.8/1659.03/1859.65 device="wintab"`，满 3 次发出 `stylusPressureUnavailable()`。
   证据强度：**高**。
3. **触控历史时间线与 XWinTab 当前状态：** 设备为 Wacom CTL-472（`056a:037a`），GNOME Wayland 经 winex11/XWayland。原 Wine WinTab 对 Qt 的 `HWND_MESSAGE` 消息窗口不给压力包但 `WTOpen` 仍成功（见 10-20 修复归档 `2026-10-20/h/outputs/画世界Pro-Proton修复记录.md`）。装入 XWinTab v0.5.0 后（10-21 `11:46:53` run 13 起）用户 `11:47:16` 确认“**会，真实压感正常了**”。当前落盘只读核实：`system32/wintab32.dll` SHA256 = `80d415cbde608f528a5b5976074d49d40272e047c8282278ebeb0c1715d560ca`（XWinTab v0.5.0 官方原版），`XWinTabHelper.dll.so` 在位，`user.reg:766–771` 的 `hsjpro.exe` `wintab32=native` override 仍生效，`[XWinTab]` 节为空（10-21 晚侧键实验库已按用户要求回滚）。证据强度：**高（落盘哈希+用户原话）**。
4. **用户从未在 UI 手动切过数位板 API：** 全部日志 `preferenceChanged` 0 次；除最初 `savedApi=-1 preferredApi=0 activeApi=0` 外全为 `api=1`。XWinTab 修好以后**没有** `api=0` 与 `api=1` 的对照组。证据强度：**高**。
5. **71 次启动 = 47 次有 `程序结束`（`exitEngine true`）+ 24 次无 `程序结束`。** 24 次“无正常退出”必须分层，不能一概算触控崩溃或花屏：
   - **唯一应用崩溃转储**：run 2（10-20 `23:05:16`），启动 0.87s、未开画布，`0x80000003` int3，`ntdll+0x10e74`，栈绝大多数在 `livicore.dll`（内嵌 CEF/Chromium），**与数位板/画布 GL 无关**。日志有唯一一条 `[glCrash] no pending`、`Stack trace`、`[CrashMgr] Dump generated: size=93399`。
   - **两次 glibc tcache SIGABRT（精确命中）**：run 54（11-15 `21:07:37.106→21:07:38.866`）与 run 60（11-16 `21:33:42.584→21:33:44.405`），Steam `console-linux.txt` 行 `45358` / `45925` 分别有 `tcache_thread_shutdown(): unaligned tcache chunk detected` 紧接 `game stopped`。这是 `hsjpro.exe` 内 Linux 线程退出时堆管理 abort（SIGABRT），不走 Windows SEH/CrashMgr，故无 dmp、下次 `Fatal crashes in the last hour=0`。
   - **一次明确 GUI 主线程死锁/冻结（11-12 卡死救援主事件，run 45）**：`12:20:23.729` 起，正常画到 `12:42:18` 最后自动保存；`13:21:11` 起每 ~1.5s 刷 `[HANG DETECTED 2000] id=autoSaveDraftImpl createT=beginT=endT`、`mJobs is empty`、`engine io thread test ok`、`engine GL thread test ok`、`可用物理内存 ~4341 MB`；末行 `13:21:19.269 [HANG DETECTED] Main thread frozen for 8367ms`。IO 与 GL 线程仍活着，**不是 OOM、不是 GPU 挂死**。下次应用启动为 `17:44:50`（之后用户手动救援/强杀）。证据强度：**高**。
   - **初始化早期（画布都没开）静默死**：run 11、run 16、run 42、run 69 等只活 1.6–3.7s，GL 到最后一毫秒仍 `swap-before success=true`，无异常栈，下次 Fatal=0。run 69（12-11 S3，`21:14:22.001–25.715`）精确对应 Steam scope 结束（console `21:14:26` `pid 1556993 != 1556992` + `game stopped`），外部/会话 scope 终止权重最高。注意 `console-linux.txt` 现存最早只到 `2026-11-15 00:16:27`，10 月与 11-12 的 Steam console 已滚动覆盖。
   - **`exitEngine true` 之后的收尾异常**：run 48（11-15 `18:35:34.535–40.625`）有 `程序结束`，但下次启动报 Fatal=1；console 该秒只有 pid 不匹配和 `game stopped`，无 tcache 文本。
6. **`CrashPrompt Fatal crashes in the last hour` 是滑动 1 小时计数，不是“上一次退出即崩溃”。** 10-20 唯一 dmp 后 `23:06–23:22` 连续 5 次启动（含中间正常退出后）都报 1；11-15 run 49/50 报 1 来自 run 48 残留；run 28 报 1 来自 run 27（有 `程序结束`）收尾残留。`FatalCrashHistory.bin` 和 `CrashFile.data` 均为 0 字节。所有会话 `GraphicsCrash graphics driver: false shader: false`、`shaderCrashLastRun=false` 恒定。
7. **“软件渲染会花屏”在程序里找不到对应功能开关：** 对 `hsjpro.exe`、`hsjpro_engine.dll`、`livicore.dll` 检索 ASCII / UTF-16LE / UTF-8（含中文“软件渲染/CPU渲染/渲染模式/渲染引擎/硬件渲染/花屏/isSoftware”）**0 功能命中**；INI 里也没有渲染引擎键。画布恒为 `HsjGLView` 原生 WGL OpenGL（`QQuickWindow::setGraphicsApi(3)`，日志恒 `pc_draw_type=0`），**全部 103 次画布初始化都是 `AMD Radeon 780M Graphics (radeonsi...)`，0 次 `llvmpipe` / `Microsoft Basic RenderDriver` / ANGLE / D3D11**。`livicore.dll` 里的 ANGLE/D3D/SwiftShader 属于内嵌 CEF 网页模块（`QLiteView`），与画布无关。用户历史上唯一一次说“花屏”的原话是 **10-28 Kimi 会话**：当时排查结论是 Hydrogen（Chromium）合成 + CS2 高负载，内核无 GPU reset，**不是画世界画布**；本次 prompt“时间久了，软件渲染会花屏？”本身带问号。证据强度：**高（不存在软件渲染开关）/ 中（对“用久画布花屏”来源的判断）**。
8. **`glInfoForDictionary` 是输出快照，改它完全无效；真正的官方渲染回退开关是 `pc_draw_type` 标记文件：**
   - `glInfoForDictionary` 在 `hsjpro_engine.dll` `HsjGLView::resizeGL`（`[0x180228810,0x180229580)`）写出，映射为 `glUseLock=can_use_interlock_ext`、`glFinish=drawCallUseGlFinish`、`glLoadStore/arbLock/nvLock` 探测值、`glMB/glMBBR` 支持位。初始化读的是实际 GL 探测，不读该 JSON。
   - 当前 `glUseLock=false`、`glFinish=false` 是 AMD radeonsi 无 `GL_ARB_shader_interlock` 但有 `loadStore+MBBR` 时的算法选择（`0x180455c20` 返回 0，用内存屏障替代 drawCall `glFinish`），不是“被误关”。
   - **`pc_draw_type` 文件标记**（`AppData/Local/HuashijiePro/` 下，GL 初始化只读存在性，重启生效，日志打印 `pc_draw_type=N` 自验证）：`pc_draw_type_1`（或 `.txt`）= 每 6 顶点批后 `glFinish()`；`pc_draw_type_2` = 每批后 `glMemoryBarrierByRegion(0x428)+glFlush()`；`pc_draw_type_3` = 每批后 `glMemoryBarrier(0x428)+glFlush()`。机制证据 **高**，治花屏疗效 **未验证**。
9. **日志里的渲染异常直接证据极少且集中：**
   - 全日志唯一致命同时刻组合在 **run 15**（10-21 `21:44:42`）：末两行业务为 `Shader::bindVbo previous GL error 1282 fsh= "shaders/blit.fsh"`（1282=`GL_INVALID_OPERATION`）与 `[HSJ_GL_GEOMETRY v3] swap-failed hwnd=0x40112 error=2`，随后进程消失。
   - 第二次 `swap-failed` 在 **run 62**（11-16 `21:53:17.796`，`error=6`=`ERROR_INVALID_HANDLE`），发生在 Alt+笔吸色时，**会话照常运行到 `21:54:31.916` 正常 `程序结束`**。反汇编 `QWindowsGLContext::swapBuffers`（qwindows `0x180074460`）确认：失败只打日志、恢复 `LastError` 后返回，**本身不 abort / ExitProcess**。
   - 其余：`checkGLError=0` 全程恒 0（日志共 0 次 `GL error` 除 run 15 那一条外），0 次 FBO/texture/shader 编译失败、0 次 `out of memory`/`bad_alloc`/`context lost`/GPU reset。长会话 run 13（9.82h）、run 25（15.37h）、run 70（15.48h）均正常退出，run 70 内存全程 994–1053MB 平稳（长“时长”里有数小时闲置空窗）。
10. **两条“OpenGL/画布渲染环境异常”提示与 `showRenderError` 不写日志：** 日志 0 次触发文案，但反汇编证明：
    - `您当前的OpenGL环境异常，请重启画世界再试！`：`HsjPaint::create` 发现 `QOpenGLContext::currentContext()==nullptr` 时报出（未发生）。
    - `画布渲染环境异常，当前画布可能无法继续正常显示。请保存作品并重启软件；...`：由 `HsjPaintView` 信号 **`showRenderError(QString,bool)`（moc 方法 #13，VA `0x14071cac0` 元对象）** 发出；触发源是 `HsjPaintView::updatePaintNode` 的**非窗口关闭释放分支**（`0x1401bd5a3` 起）把 `QOpenGLContext::aboutToBeDestroyed` 连到 lambda `0x1401b9980` → `0x140066090`（`QMetaObject::activate` 发 #13）。**这条回调没有任何日志输出！** 正常关窗分支（`0x1401bd287`）连的是打 `gl.aboutToBeDestroyed` trace 的 lambda `0x1401b97b0` 并发 `renderNodeReleasedForWindowClose`。日志中 61 次 `gl.aboutToBeDestroyed` 全部伴随正常关窗序列（`window.destroyed`+`view.destroy`），未见运行中孤立 context 销毁；但因异常分支静默，**不能仅凭日志无文案断言从未弹过该窗**。
11. **run 59（11-16 `21:17:19–21:33:32`）展示了完整的“笔变鼠标 → 最小化 → 恢复最大化几何风暴 → 关窗后收尾中断”链条：**
    - `21:17:38` 起有 4 次正常 `stylus press`（Brush）；`21:18:06.327–21:18:53.746` stylus 消失，出现 24 次鼠标按下（右键吸色、按住 Space 时笔变左键鼠并伴随 Space `autoRepeat=true` 30ms 洪泛）。
    - `21:18:55.312 [Draw.qml:3275][312]:3` = QWindow Visibility `Minimized(3)`（`2=Windowed` 81 次、`4=Maximized` 86 次、`3=Minimized` 仅 6 次），后台闲置 14m19s。
    - `21:33:14.015` 恢复 `4`（最大化）后触发 **16 秒几何风暴（14–29 秒）**：`DrawWindow` `frame/clientScreen` 在 `y=40` 与 `y=0` 间每 ~1ms 横跳，每秒 1568–2144 行 `HSJ_GL_GEOMETRY`（**全 71 次会话只有这 17 秒超过 12 行/秒，其余时间全部 ≤12 行/秒**），伴随大量 `WM_WINDOWPOSCHANGED(47)`、`0x83`、`WM_SIZE(5,wParam=2)`。风暴中 Space+笔出现同毫秒 press/release（0–1ms）。
    - `21:33:26.568` 关草稿弹保存提示，`21:33:29.764` `autoSaveDraftImpl` HANG 2s（IO/GL 测试 ok，可用内存 10.4GB），`21:33:30.005–30.189` DrawWindow 正常销毁，主窗口 GL 线程继续 swap 到 `21:33:32.533` 后进程消失（console `21:33:33/35` 结束），无 `程序结束`。紧接着 run 60（`21:33:42`）在 1.8s 后 tcache SIGABRT；再下一次 run 62 触控完全恢复（stylus 774 / 鼠 2）。
12. **12-11 前三次短会话纠偏：不能统称“触控异常崩溃”。**
    - S1（run 67 `21:12:35–21:13:24`）：有 `程序结束`，正常退出（Steam `game stopped` `21:13:25`）。2 次 stylus press，均为 `TOOL_ID_Deform_Layer`（液化/变形），0 鼠标。
    - S2（run 68 `21:13:40–21:14:09`）：有 `程序结束`，正常退出（Steam `game stopped` `21:14:09`）。3 次 stylus press，全为 `TOOL_ID_Brush`、0 鼠标，但**每笔前先按 Space**，且每笔仅 ~0.10s。无 `no pressure data`（0.1s 短笔可能达不到 ≥8 样本且位移 ≥24px 的检测门槛，**既不能证明压感好也不能证明坏**）。这两次符合“手感不对，反复用变形/空格试笔后主动关掉重开”的行为，但日志未记录压力曲线。
    - S3（run 69）：3.7s 启动草稿页阶段随 Steam scope 结束而死，未开画布、无笔输入。
    - S4（run 70 `21:14:39` 至次日 `12:43:38`）：15.48h **正常退出**；`PressureTestPad` 实测 `wintab` Stylus `rawPressure` 有 54 个不同值（0–0.999496），而 `core pointer`（`Mouse`）`rawPressure=1` 被标 `phase=ignored-compatibility` 丢弃；全程 stylus press 464、左键鼠 1，0 `swap-failed`、0 `GL error`。**QPA trace 能证明“事件类型/设备/原始压力值/几何与 swap 成败”，但不能证明屏幕上像素合成是否正确（不花屏）。**

---

## 1. 日志格式与 71 次启动会话总表

- 格式：`YYYY/MM/DD HH:MM:SS.mmm[Level][File.cpp:line][TID]:msg`（方括号内是线程 TID，不是 PID）。`[LOG_LEVEL] 4`。
- 切分规则：按包含 `Log.cpp:341` 的分隔线（`====` 行且下一行含 `[Log.cpp:34`）切原始段，不按 `[AppVersion]` 切（否则分隔线会被并入前段导致首尾时间戳相同）。LIVE 7 个日志 + RESC 9 个独有日期日志（RESC 的 11-11/11-12 与 LIVE 重叠段无独有业务行）共 **71 次独立启动**。
- 注意：“末条时间戳”常落在后台 GL swap / OSS 线程行上，比最后一条主线程业务行晚几毫秒到几秒；下表“笔press / 鼠L/R”统计该段内笔按下与左/右键鼠标按下次数，启动报 Fatal1h 为该段 `SettingsHelper.cpp:366` 打印的滑动 1h 崩溃计数。

| # | 源 | 启动时间 | 末条时间戳 | 时长 | 行数 | 笔press | 鼠L/R | `程序结束` | 启动报Fatal1h |
|---:|---|---|---|---:|---:|---:|---:|:--:|:--:|
| 0 | RESC | 10/20 23:02:03.175 | 23:02:03.186 | 0s | 24 | 0 | 0/0 | **否** | 0 |
| 1 | RESC | 10/20 23:04:11.169 | 23:04:11.176 | 0s | 24 | 0 | 0/0 | **否** | 0 |
| 2 | RESC | 10/20 23:05:16.008 | 23:05:17.580 | 2s | 35 | 0 | 0/0 | **否** | 0 |
| 3 | RESC | 10/20 23:06:20.985 | 23:06:58.759 | 38s | 544 | 0 | 6/0 | **否** | 1 |
| 4 | RESC | 10/20 23:08:41.583 | 23:08:41.593 | 0s | 24 | 0 | 0/0 | **否** | 0 |
| 5 | RESC | 10/20 23:08:48.437 | 23:08:48.445 | 0s | 25 | 0 | 0/0 | **否** | 0 |
| 6 | RESC | 10/20 23:11:42.410 | 23:11:42.417 | 0s | 24 | 0 | 0/0 | **否** | 0 |
| 7 | RESC | 10/20 23:12:19.972 | 23:13:59.270 | 99s | 853 | 0 | 42/0 | **否** | 1 |
| 8 | RESC | 10/20 23:14:56.437 | 23:20:36.970 | 5.7m | 1955 | 0 | 77/5 | 是 | 1 |
| 9 | RESC | 10/20 23:21:03.422 | 23:21:05.378 | 2s | 95 | 0 | 0/0 | **否** | 1 |
| 10 | RESC | 10/20 23:22:39.959 | 10/21 00:03:30.270 | 40.8m | 626 | 0 | 0/0 | 是 | 1 |
| 11 | RESC | 10/21 11:45:24.318 | 11:45:26.139 | 2s | 96 | 0 | 0/0 | **否** | 0 |
| 12 | RESC | 10/21 11:46:18.137 | 11:46:34.238 | 16s | 416 | 0 | 0/0 | **否** | 0 |
| 13 | RESC | 10/21 11:46:53.755 | 21:35:53.281 | 9.82h | 13676 | 241 | 3/1 | 是 | 0 |
| 14 | RESC | 10/21 21:36:48.447 | 21:38:13.681 | 85s | 1037 | 8 | 0/0 | **否** | 0 |
| 15 | RESC | 10/21 21:42:17.795 | 21:44:42.689 | 2.4m | 5085 | 30 | 0/0 | **否** | 0 |
| 16 | RESC | 10/21 21:44:51.406 | 21:44:53.007 | 2s | 92 | 0 | 0/0 | **否** | 0 |
| 17 | RESC | 10/21 21:48:40.743 | 22:08:03.150 | 19.4m | 13638 | 302 | 3/0 | 是 | 0 |
| 18 | RESC | 10/23 17:58:19.663 | 18:00:19.246 | 120s | 1496 | 9 | 2/0 | 是 | 0 |
| 19 | RESC | 10/23 18:00:32.987 | 10/24 00:56:53.964 | 6.94h | 34615 | 872 | 3/0 | 是 | 0 |
| 20 | RESC | 10/24 13:05:55.010 | 13:06:24.954 | 30s | 177 | 0 | 0/0 | 是 | 0 |
| 21 | RESC | 10/24 13:11:48.479 | 13:12:11.162 | 23s | 622 | 4 | 0/0 | 是 | 0 |
| 22 | RESC | 10/24 13:12:26.614 | 14:08:12.366 | 55.8m | 2288 | 17 | 0/0 | **否** | 0 |
| 23 | RESC | 10/24 23:41:45.013 | 23:42:35.973 | 51s | 553 | 1 | 0/0 | 是 | 0 |
| 24 | RESC | 10/24 23:42:43.922 | 10/25 00:06:38.762 | 23.9m | 18453 | 508 | 1/0 | **否** | 0 |
| 25 | RESC | 10/25 00:06:50.758 | 15:29:18.020 | 15.37h | 5408 | 0 | 1/0 | 是 | 0 |
| 26 | RESC | 10/27 22:56:34.919 | 23:02:55.017 | 6.3m | 1851 | 1 | 6/0 | 是 | 0 |
| 27 | RESC | 10/27 23:03:05.327 | 23:35:46.172 | 32.7m | 20547 | 604 | 19/0 | 是 | 0 |
| 28 | RESC | 10/27 23:35:56.097 | 10/28 20:18:25.054 | 20.71h | 14490 | 206 | 36/0 | 是 | 1 |
| 29 | RESC | 11/01 12:26:34.456 | 14:37:10.702 | 2.18h | 1598 | 0 | 7/0 | **否** | 0 |
| 30 | RESC | 11/01 19:06:39.327 | 19:07:02.605 | 23s | 685 | 1 | 2/0 | 是 | 0 |
| 31 | RESC | 11/01 19:07:13.183 | 23:38:10.343 | 4.52h | 12205 | 244 | 5/0 | 是 | 0 |
| 32 | RESC | 11/03 16:44:49.967 | 20:36:21.274 | 3.86h | 982 | 0 | 0/0 | 是 | 0 |
| 33 | RESC | 11/03 21:26:45.868 | 23:05:11.512 | 1.64h | 45895 | 1300 | 9/1 | 是 | 0 |
| 34 | RESC | 11/07 09:30:09.785 | 09:30:24.069 | 14s | 643 | 1 | 0/0 | 是 | 0 |
| 35 | RESC | 11/07 09:30:30.569 | 09:30:41.989 | 11s | 710 | 2 | 0/0 | 是 | 0 |
| 36 | RESC | 11/07 09:30:48.136 | 09:31:10.715 | 23s | 1120 | 12 | 0/0 | 是 | 0 |
| 37 | RESC | 11/07 09:31:17.039 | 09:33:33.472 | 2.3m | 5031 | 31 | 3/0 | 是 | 0 |
| 38 | RESC | 11/07 09:33:39.501 | 10:00:31.251 | 26.9m | 4624 | 49 | 1/0 | 是 | 0 |
| 39 | LIVE | 11/11 19:50:42.888 | 21:03:30.566 | 1.21h | 10830 | 198 | 28/0 | 是 | 0 |
| 40 | LIVE | 11/12 12:18:07.587 | 12:18:52.647 | 45s | 601 | 2 | 0/0 | **否** | 0 |
| 41 | LIVE | 11/12 12:19:00.090 | 12:19:13.387 | 13s | 838 | 2 | 0/0 | 是 | 0 |
| 42 | LIVE | 11/12 12:19:19.592 | 12:19:21.219 | 2s | 89 | 0 | 0/0 | **否** | 0 |
| 43 | LIVE | 11/12 12:19:27.823 | 12:19:39.877 | 12s | 855 | 3 | 0/0 | 是 | 0 |
| 44 | LIVE | 11/12 12:19:47.603 | 12:20:07.156 | 20s | 697 | 2 | 0/0 | 是 | 0 |
| 45 | LIVE | 11/12 12:20:23.729 | 13:21:19.269 | 1.02h | 16114 | 482 | 4/0 | **否** | 0 |
| 46 | LIVE | 11/12 17:44:50.025 | 17:44:59.872 | 10s | 642 | 0 | 0/0 | 是 | 0 |
| 47 | LIVE | 11/15 18:35:10.485 | 18:35:24.231 | 14s | 108 | 0 | 0/0 | 是 | 0 |
| 48 | LIVE | 11/15 18:35:34.535 | 18:35:40.625 | 6s | 104 | 0 | 0/0 | 是 | 0 |
| 49 | LIVE | 11/15 18:36:00.110 | 18:36:03.460 | 3s | 100 | 0 | 0/0 | 是 | 1 |
| 50 | LIVE | 11/15 18:36:19.986 | 18:36:41.126 | 21s | 1349 | 5 | 0/0 | 是 | 1 |
| 51 | LIVE | 11/15 20:52:35.349 | 20:52:43.937 | 9s | 124 | 0 | 0/0 | 是 | 0 |
| 52 | LIVE | 11/15 20:52:50.054 | 21:06:15.402 | 13.4m | 13743 | 292 | 18/0 | 是 | 0 |
| 53 | LIVE | 11/15 21:06:27.523 | 21:07:13.655 | 46s | 1272 | 1 | 8/0 | 是 | 0 |
| 54 | LIVE | 11/15 21:07:37.106 | 21:07:38.866 | 2s | 92 | 0 | 0/0 | **否** | 0 |
| 55 | LIVE | 11/15 21:07:45.705 | 21:07:54.535 | 9s | 152 | 0 | 0/0 | 是 | 0 |
| 56 | LIVE | 11/15 21:08:00.364 | 21:36:22.083 | 28.4m | 22021 | 594 | 2/0 | 是 | 0 |
| 57 | LIVE | 11/15 22:16:27.769 | 22:17:01.521 | 34s | 101 | 0 | 0/0 | 是 | 0 |
| 58 | LIVE | 11/16 21:16:57.434 | 21:17:13.490 | 16s | 108 | 0 | 0/0 | 是 | 0 |
| 59 | LIVE | 11/16 21:17:19.168 | 21:33:32.533 | 16.2m | 33915 | 7 | 21/6 | **否** | 0 |
| 60 | LIVE | 11/16 21:33:42.584 | 21:33:44.405 | 2s | 89 | 0 | 0/0 | **否** | 0 |
| 61 | LIVE | 11/16 21:33:50.936 | 21:33:56.860 | 6s | 124 | 0 | 0/0 | 是 | 0 |
| 62 | LIVE | 11/16 21:34:02.466 | 21:54:31.916 | 20.5m | 23126 | 774 | 2/0 | 是 | 0 |
| 63 | LIVE | 11/16 21:54:42.529 | 23:05:31.333 | 1.18h | 15065 | 267 | 8/0 | 是 | 0 |
| 64 | LIVE | 11/18 00:44:24.065 | 00:44:43.667 | 20s | 507 | 0 | 1/0 | 是 | 0 |
| 65 | LIVE | 11/29 23:09:31.647 | 23:33:48.882 | 24.3m | 6579 | 183 | 0/0 | 是 | 0 |
| 66 | LIVE | 11/29 23:35:29.268 | 23:38:20.214 | 2.8m | 100 | 0 | 0/0 | 是 | 0 |
| 67 | LIVE | 12/11 21:12:35.068 | 21:13:24.814 | 50s | 1040 | 2 | 0/0 | 是 | 0 |
| 68 | LIVE | 12/11 21:13:40.153 | 21:14:09.186 | 29s | 882 | 3 | 0/0 | 是 | 0 |
| 69 | LIVE | 12/11 21:14:22.001 | 21:14:25.715 | 4s | 76 | 0 | 0/0 | **否** | 0 |
| 70 | LIVE | 12/11 21:14:39.640 | 12/12 12:43:38.052 | 15.48h | 10737 | 464 | 1/0 | 是 | 0 |

可复用机器可读数据：`work/agent-logs/runs_exact.json`（71 段精确行号/首尾时间/计数/退出标记）、`work/agent-logs/runs_table_final.md`、`work/agent-logs/compact_table.txt`、`work/agent-logs/silent_and_input_report.txt`、`work/agent-logs/long_curves.txt`。

---

## 2. 24 次无 `程序结束` 会话精确清单与归因

“无 `程序结束`”只代表没走到 `HsjEngine::exitEngine true`，具体分为：初始化期动态库兼容崩溃/无屏幕 Fatal、CEF int3 崩溃、tcache SIGABRT、主线程 `autoSaveDraftImpl` 卡死后被杀、Steam scope/外部停止、以及 `applicationDeactivate` 后进程消失（典型外部 SIGKILL/SIGTERM 或 `_exit`，未走 Qt 正常退出槽）。默认 `Fatal=0` 下次启动不代表上次正常退出，只代表未被 CrashMgr 记为 crash。

| run | 源与行范围 | 起止时间 / 存活 | 输入特征 | 最后关键行与退出判据 | 下次启动 Fatal |
|---:|---|---|---|---|---:|
| 0 / 1 / 4 / 6 | RESC `20261020.log`（各约 23–24 行） | 10-20 23:02–23:08，各 7–11ms | 未初始化到笔 | `main.cpp:343 [ImageIO] HEIC/HEIF support: true` 后 `QObject::connect: Cannot connect (nullptr)::destroyed...`；早期缺 ICU/mscms 适配阶段 | 0 |
| 2 | RESC `20261020.log:49–83` | `23:05:16.008–23:05:17.580`（1.57s） | 无画布 `activeApi=0 success=true` | `.16.445 [glCrash] no pending`（全库唯一）→ `.16.876 Stack trace` → `.17.580 [CrashMgr] Dump generated: size=93399`。**唯一 dmp**（见下） | 1（后续连续 5 次报 1） |
| 3 | RESC `20261020.log:84–627` | `23:06:20.985–23:06:58.759`（37.8s） | stylus=0，左键鼠 6（纯鼠标） | 主线程 `.58.756 鼠标释放`、`.58.757 LayerRename`、`.58.759 AppInfo 本进程 1024 MB` 后消失；当时旧 Wine WinTab 无压感 | 1（dmp 1h 窗口内） |
| 5 | RESC `20261020.log:652–676` | `23:08:48.437–23:08:48.445`（8ms） | 无 | 行 674 `[Fatal][312]:Cannot create window: no screens available`（显示环境未就绪） | 0 |
| 7 | RESC `20261020.log:701–1553` | 10-20 末段（99.3s） | stylus=0，左键鼠 42（纯鼠标） | 末 `.59.269 applicationDeactivate` + GL `setShortcutTool 0`（`.59.270`）后全进程静默，无正常退出序列 | 0 |
| 9 | RESC `20261020.log` | `23:21:03.422–23:21:05.378`（2.0s，94 行） | 无画布 | 启动草稿页阶段停在 `engine db open ok` / `getDraftAndFolders` 后消失 | 0 |
| 11 | RESC `20261021.log:1–96` | `10-21 11:45:24.318–26.139`（1.82s） | 无画布 | 启动初始化期 GL 仍正常 swap 后静默消失（处于 XWinTab 侧调试装库窗口，用户同期反馈“加载兼容库后出现了崩溃”）；下次 `11:46:18` 起 | 0 |
| 12 | RESC `20261021.log:97–512` | `11:46:18.1–11:46:34.238`（16.1s） | 开了画布 | 末行 `.34.204 handleJobs-begin jobId="renderCursor-tex"` → `.34.238 handleJobs-end` 后全进程静默 | 0（下次 `11:46:53` 即修复成功的 run 13） |
| 14 | RESC `20261021.log:14189–15225` | `10-21 21:36:48.447–21:38:13.681`（85s） | stylus press 8，其中 3 笔触压感全无效（3 条 `no pressure data`） | 前段压感异常详见 §3；尾段 Ctrl+Z 连发撤销约 80 笔后最近自动保存 `21:37:58.647` 成功（`failCount=0`），两次 `applicationDeactivate`（`.37:55.403`、`.38:13.679`），GL `setShortcutTool 0` 到 `.38:13.681` 后消失 | 0（下次 `21:42:17.795`） |
| 15 | RESC `20261021.log:15226–20310` | 10-21 `21:24` 段至 `21:44:42.689`（stylus 30 / 鼠 0） | 21:44:39 Ctrl+Z 撤销，`21:44:42.652` 最后 `stylus press` | 同毫秒 `.689` GL 线程行 20309 `Shader::bindVbo previous GL error 1282 fsh= "shaders/blit.fsh"` + 行 20310 `swap-failed hwnd=0x40112 error=2` 后全进程消失（唯一致命同框 GL 错误） | 0（下次 `21:44:51.406`） |
| 16 | RESC `20261021.log:20311–20402` | `10-21 21:44:51.406–53.007`（1.60s） | 无画布 | 紧接 run 15 后的重启，1.6s 草稿页初始化期静默消失 | 0（`21:48:40` run 17 恢复并正常画 19m 退出） |
| 22 | RESC `20261024.log:800–3087` | `10-24 13:12:26.614` → `14:08:12.366`（55.8m） | stylus press 17 | 末 `.14:08:12.364 applicationDeactivate` + GL `setShortcutTool 0`（`.14.366`）后消失；隔 ~9.5h 才再启动 | 0 |
| 24 | RESC `20261024.log:3641–22093` | `10-24 23:42:43.922` → `10-25 00:06:38.762` | 末尾正在打开草稿 | 最后时间戳行停在 `openDraft` / `onDraftProgress 1%` / `openDraft newCreate: false`；**12 秒后** `00:06:50.758` 即重启（典型外部强杀/进程猝死） | 0 |
| 29 | RESC `20261101.log:1–1598` | `11-01 12:26:34.456` → `14:37:10.702` | 12:26:54 正常关过画布后后台驻留 | 之后每 10 分钟 `OssManager` 刷凭证，末行 `14:37:10.702 OssManager: using cached credentials for scene 23`；`19:06:39` 才再启动（后台闲置数小时后被结束） | 0 |
| 40 | LIVE `20261112.log:1–601` | `11-12 12:18:07` 段（45.1s） | stylus press 2 | 关草稿弹保存提示、`.50.286` autoSave proto 完成，`.52.645 applicationDeactivate` + GL `setShortcutTool 0`（末 `.52.647`）后消失；7.4s 后重启 | 0 |
| 42 | LIVE `20261112.log:1440–1528` | `11-12 12:19:19.592–21.219`（1.63s） | 无画布 | 主线程末 `BrushManager ... update user brush`（`.21.215`），GL 末 `.21.218 make-current-reused` / `.21.219 swap-before success=true` | 0 |
| 45 | LIVE `20261112.log:3081–19194` | `11-12 12:20:23.729` → `13:21:19.269`（约 61m） | stylus press 482、左键鼠 4（卡死前触控正常！） | `12:42:18` 最后正常自动保存；`13:21:11` 起每 ~1.5s `[HANG DETECTED 2000] id=autoSaveDraftImpl createT=beginT=endT` + `mJobs is empty` + `engine io thread test ok` + `engine GL thread test ok` + `可用物理内存 ~4341 MB / 25841 MB`（本进程一直 950–1024MB）；`13:21:18.268` 最后业务行，末行 **`13:21:19.269 [HANG DETECTED] Main thread frozen for 8367ms`**。主线程在自动保存路径冻结，IO/GL 线程活着，非 OOM/非 GPU 挂死。下次应用日志启动 `17:44:50` | —（隔 4h23m） |
| 48 | LIVE `20261115.log` | `11-15 18:35:34.535–18:35:40.625`（6.1s） | 有 `程序结束` + `exitEngine true` | **有正常退出标志但下次 Fatal=1**（退出收尾阶段异常）。console `L44880–44881` 在 `18:35:40` 只有 `pid 363768 != 363767...` + `game stopped`，无 tcache 文本，具体死因未留文本 | **1**（run 49/50 均报 1） |
| 54 | LIVE `20261115.log:16801–16892` | `11-15 21:07:37.106–21:07:38.866`（1.76s） | 启动草稿页，无画布输入 | 末行业务 `.38.865 getDraftAndFolders`、`.38.866 DraftPage.qml:1182`；GL 到 `.38.831 swap-before success=true`。**Steam console `L45358` `[2026-11-15 21:07:38] tcache_thread_shutdown(): unaligned tcache chunk detected`**，随后 `L45359 skipping destruction`、`L45360 game stopped` → SIGABRT（Linux 线程退出堆检查，不走 Windows CrashMgr） | 0（`21:07:45.705`） |
| 59 | LIVE `20261116.log:109–34023` | `11-16 21:17:19.168–21:33:32.533`（16.2m） | 全段 stylus 7 / 左鼠 21 / 右鼠 6；含 47s“笔变鼠标”窗与 16s 几何风暴（详见 §0.11 / §3） | `21:33:30.189 view.destroy` 主线程关画布完成后，主窗口 GL 线程仍 `make-current-reused/swap-before success=true` 到 `21:33:32.533`；console `L45850–45851` `21:33:33 pid 1914816 != 1914815` / `21:33:35 game stopped` | 0（run 60 `21:33:50` 报 0） |
| 60 | LIVE `20261116.log:34024–34112` | `11-16 21:33:42.584–21:33:44.405`（1.82s） | 启动草稿页，无画布输入 | 主线程末 `.44.405 BrushManager ... update user brush totalBrushCount=0`，GL `.44.403 swap-before frame=10 success=true`。**Steam console `L45925` `[2026-11-16 21:33:44] tcache_thread_shutdown(): unaligned tcache chunk detected`** → SIGABRT | 0（`21:33:50.936`） |
| 69 | LIVE `20261211.log:1923–1998` | `12-11 21:14:22.001–21:14:25.715`（3.71s，即 12-11 S3） | 未开画布、无笔输入 | 末 `.25.708 getDraftAndFolders`（其中 `freeSize:0` 为云空间字段非磁盘满）/ `.25.715 DraftPage.qml:1182`，GL `frame=5 success=true` 至 `.25.707`；console `21:14:26` `pid 1556993 != 1556992` + `game stopped`，Steam scope `21:14:11–21:14:26` 结束 → 外部/scope 终止 | 0 |

### 2.1 唯一 dmp 与 `dmp/` 目录为何变空

- 唯一转储文件（只读留存于救援快照，live `dmp/` 现已为空）：
  `/home/<user>/画世界Pro-卡死救援-20261112-140121/HuashijiePro-AppData/dmp/20261020230516_app3.4.6_code463_eng_vc1_vn2026.10.19_build_20261019150522.dmp`（93,399 字节）。
- 异常码 **`0x80000003`（int3 断点）**，异常地址 `ntdll.dll+0x10e74`；RBP 链首帧及栈上返回地址绝大多数落在 **`livicore.dll`（CEF/Chromium）** 与 `ucrtbase.dll`，**无 `hsjpro_engine.dll` 画布帧**。发生在 run 2 启动后 0.87s、尚未创建画布，属内嵌浏览器模块早期初始化崩溃。`.dmp.stack.txt` 仅 38B 标题，`.dmp.txt` 只有系统/屏幕摘要。
- 程序有 `上传成功,清空dmp目录和缓存的压缩包` 逻辑（exe 字符串偏移 `0x77a140`），且 10-20 `23:06:22` 有 `CrashController.cpp:307/:346 uploadLog` 上传日志记录。RESC（11-12 快照）里该 dmp 仍在；live `dmp/` 目录 mtime 为 **`11-29 23:09`**，恰对应 run 65（`11-29 23:09:31`）启动。11-29 全天日志无 `Dump generated`/`Stack trace`、无崩溃，run 65 正常画到 `23:33:48` 退出。**结论：11-29 没有产生新崩溃转储，live `dmp/` 变空最可能是 11-29 启动时清理/上传清空了 40 天前的旧 dmp**（机制+时间吻合，证据中偏高）。

### 2.2 11-29 双实例真相（run 65 与 run 66）

- **run 65**（`23:09:31.647–23:33:48.882`，LIVE `hsjpro_20261129.log` 末正常 `程序结束` 在行 6578）：用户本人的正常会话，stylus press 183、鼠标 0。
- **run 66**（`23:35:29.268–23:38:20.214`，行 `6580–6679`，PID=212，99 行）：没有 `HsjGLView`、没有笔鼠事件，`initCmykColorSpace` 后停在草稿页直到 `.38:20.214 程序结束`。Kimi `session_18790525` wire 证实：这是 Kimi GUI worker 另开的第二实例，想用 GUI 批量导出三份 `.clip`；用户 `23:36:15` 发问“？干啥呢？干我画世界呢？”，随后手动停止它，助手 `23:37:13` 承认。**run 66 不是崩溃，是自动化另开实例被用户叫停。**

---

## 3. 数位板与触控：日志差异、阈值算法与 QPA 证据

### 3.1 正常 vs 两类异常的确切日志特征对照

| 维度 | 压感正常会话（如 run 13 / 62 / 70） | 异常 A：笔变鼠标（run 8；run 59 的 21:18:06–53） | 异常 B：Stylus 到 Qt 但压力无效（run 14） |
|---|---|---|---|
| 启动 `TabletInputManager` | `savedApi=1 preferredApi=1 activeApi=1 success=true` | **完全相同**（`success=true` 不区分） | **完全相同** |
| `【HsjPaintView】 ... 笔/鼠标` 事件 | 大量 `stylus press` / `stylus release`（`toolId="TOOL_ID_Brush"`） | `stylus press` 消失；大量 `鼠标按下 LeftButton` / `RightButton`（run 59 窗内 21 左 6 右） | `stylus press` 正常出现（run 14 共 8 次，`mouse=0`） |
| 右键行为 | 笔按键/工具行为 | 鼠标右键 → `pickcolor-begin right=true`（右键吸色） | Stylus 事件仍在 |
| 修饰键组合 | Space 切换顺手工具时仍有正常压力笔（部分会话） | Space 按住时 `setShortcutTool 1`，紧接鼠标左键按下 + Space `autoRepeat=true` 每 30ms 连发，抬起 Space 后 `setShortcutTool 0` 才释放鼠标 | 第 5/6/7 笔前均按 Space（`key=32` / `setShortcutTool 1→0`），对应 3 条 `no pressure data` |
| 内置压感检测器 | `PressureTestPad` 或绘画中不再报警（一旦单笔有效即永久停测） | 不会产生 `no pressure data`（因为根本没进 Stylus 分支！）——**所以“日志无 no pressure data”绝不等于压感正常** | `[StylusPressure] no pressure data stroke=1..3 samples=40/44/52 distance=1024.8/1659.03/1859.65 device="wintab"`，第 3 条后发 `stylusPressureUnavailable()` |
| `PressureTestPad` 原始值（若有） | `device="wintab"` `deviceType="Stylus"` `rawPressure` 连续变化（run 70 有 54 个不同值 0–0.999496，`capabilities=15941`） | 会走 `core pointer` `deviceType="Mouse"(1)` `rawPressure=1`，日志明确标 **`phase=ignored-compatibility`** 被丢弃 | 未开测试板，但画笔事件 `device="wintab"` 压力全贴边界 |
| 下次启动 Fatal | 0（除历史窗口残留） | 0（run 8 本身可正常关） | 0（应用不认为压感差是崩溃） |

### 3.2 内置压感检测器 `finishStylusPressureCheck` 精确算法（反汇编铁证）

- 位置：`hsjpro.exe` `0x1401b7500–0x1401b76ee`。收尾通过 `0x140066730`（`xor r9d,r9d; mov r8d,0x30; jmp QMetaObject::activate`）发出 moc 方法 **#48（`0x30`）= `stylusPressureUnavailable()`**（`HsjPaintView::staticMetaObject` VA `0x14071cac0`，stringdata 基址 `0x14074b0bc` 为 `(offset,size)` 对，方法表 metadata `0x14074a420`，`methodCount=78`、`methodData=0x2e`、每项 6 uints，0..49 号为 signals）。
- 触发规则：
  1. 只跟踪 `deviceType==Stylus` 且 `LeftButton` 的笔，且仅在“尚未确认过有效压感（`[this+0xfa]==0`）且尚未告警过”时工作。
  2. 有效压力判据为 **`0.001 < pressure < 0.999`**（浮点常量 VA `0x140780b80` / `0x140780b90`）。贴 0 或贴 1 都算无效。
  3. 当一笔无有效压力且 **`samples >= 8` 且累计 `distance >= 24.0`**（VA `0x140780b98`=24.0），打 `HsjPaintView.cpp:1036 [StylusPressure] no pressure data ...` 并使失败笔数 +1。
  4. 任意一笔一旦出现有效压力，置 `[this+0xfa]=1` 永久停止检测；累计满 **3** 次失败发出 `stylusPressureUnavailable()` 并永久停测。
- **边界解释**：run 14 前 4 笔（`21:37:24.049 / 24.860 / 25.773 / 26.861`，无 Space）未打 `no pressure data`、也未让检测器永久停测（第 5 笔仍在采样可证）——可能是这 4 笔位移/样本不足 24px/8 点，也可能压力贴边；第 5/6/7 笔（`28.284 / 29.117 / 29.829`，均伴随 Space 切换）3 笔均满足门槛且压力全贴 0/1，属**确定压感无效**。这正好对应用户 10-23 回忆：“按住空格然后笔移动上一次启动直接疯狂卡墙”。

### 3.3 为什么日志里看不到 WinTab `WTOpen` / `Opened tablet context`

- `qwindows.dll` 通过 `QSystemLibrary::load(L"wintab32", true)` 加载 WinTab（加载器 `0x18007f6e0`），句柄在全局缓存、运行期不重载；`QWindowsTabletSupport::create`（`0x18007ef50`）失败返回 nullptr。`TabletDummyWindow` 创建失败打 `qCWarning Unable to create window for tablet.`，但 **`WTOpenW` 失败 `Unable to open tablet.` 与成功 `Opened tablet context` 都是 `qCDebug`**（类别 `qt.qpa.input.tablet`，字符串位于 qwindows 偏移 724744/724832）。默认 Qt 日志规则过滤 `qCDebug`，因此现有全部日志中这两条为 **0 条**。这是补开 `QT_LOGGING_RULES=qt.qpa.input.tablet.debug=true` 的直接代码依据。
- setter 切 API 只是改 QWindowsApplication 内部布尔值并立即回读；WinTab 句柄已缓存，因此切换后需要重启才可靠（日志也全部 `restartRequired=false` 但用户实际都是重启验证）。

### 3.4 XWinTab 与用户历史原话完整时间线

- 修复前（10-20）：默认 `savedApi=-1 preferredApi=0 activeApi=0`，run 3 / run 7 `stylus=0`、左键鼠 6 / 42。用户 `10-20 23:07:20`：“可用，但，好像未识别到压感？”
- 只改 `api=1` 无 XWinTab（10-20 `23:14:56` run 8）：日志 `activeApi=1 success=true`，但 `stylus press=0`、左键鼠 77、右键鼠 5。用户 `23:15:53`：“**没有，还是靠识别速度来模拟**”。**证明 `api=1` 单独不能带来压感，`success=true` 极具误导性。**
- 装入 XWinTab v0.5.0（10-21 `11:46:53` run 13 起）：用户 `11:47:16`：“**会，真实压感正常了**”；`11:48` `PressureTestPad` 确认 `wintab` Stylus 压力连续变化。run 13 持续 9.82h 正常退出。
- 10-21 21:15:32 用户问笔侧键是否通了 → 21:23–21:47 试验侧键修改库（期间 run 14 出现 3 次 Space+笔无压感）→ 用户说“你还是改回去吧....，不搞这些了”。当前 `wintab32.dll` 哈希已恢复官方 XWinTab v0.5.0，`[XWinTab]` 注册表节为空，印证已回滚。
- 10-23：“....莫名其妙的，又好了////就是按住空格然后笔移动上一次启动直接疯狂卡墙”；当天 17:59 也问过“为什么画世界又卡了？你是不是没把steam启动选项该对？”，当时只读核实 `mscms=n` 与 `WINE_SIMULATE_WRITECOPY=1` 均已生效（故卡顿不能归因于这两个启动变量漏配）。
- 长期残留问题：在 XWinTab + `api=1` 不变的情况下，后续仍零星出现 run 14（压力贴 0/1）和 run 59（一笔 47 秒笔变鼠标，重开后 run 62 又恢复 stylus 774 次）。说明问题在 **XWayland/XInput → Wine WinTab/XWinTab → Qt QPA 设备路由或窗口焦点/坐标映射层** 的运行期抖动，而非用户切错 API 或 `wintab32=native` 失效（若是 DLL 没加载，不会长期 99% 会话 stylus 正常）。后一点属于基于分布的推断，证据强度中。

### 3.5 QPA trace（`HSJ_GL_GEOMETRY`）能证明什么、不能证明什么

- **能证明**：窗口 HWND/尺寸/clientScreen/frame 几何变化；visibility 变化（配合 `Draw.qml:3275`）；native Windows 消息类型与 `wParam`/`lParam`（如 `WM_SIZE` 的 `wParam=2` 最大化、`WM_WINDOWPOSCHANGED`）；`make-current` / `swap-before` 成败；`swap-failed` 及其 `GetLastError` 码；输入事件时间戳与 Space 自动重复洪泛。
- **不能证明**：
  - 不能证明画布像素是否正确（颜色错乱、脏 tile、纹理未刷新等“花屏”发生时，`swap-before success=true` 和 `checkGLError=0` 照样成立）；
  - `[HSJ_GL_GEOMETRY v3]` 每个 sequence **只打前 10 帧**（主控已核实，无“第 10 帧自毁”）；
  - 日志里的 `native-budget-exhausted`（15 次）与 `render-budget-exhausted`（1 次）是 trace 计数满 `0x3e8`=1000 条的**日志限流提示**（`0x180009e87`），**不是显存/内存耗尽**；
  - 数位板 `WTOpenW`/`WTInfo` 细节默认不打（`qCDebug` 被过滤）。

---

## 4. 渲染、花屏与“软件渲染”证据

### 4.1 画布 GL 参数恒定值与渲染后端

- `main` 调 `QQuickWindow::setGraphicsApi(3)`（exe `0x140167cf6`，OpenGL）。画布控件 `HsjGLView` 是原生 OpenGL 自绘（`PaintEngine`/`HsjPaint`），不走 Qt Quick Scene Graph 的 RHI 软件后端。
- 全部 **103 次** `[PaintEngine.cpp:247]` 画布初始化参数恒定：
  - `renderer = AMD Radeon 780M Graphics (radeonsi, phoenix, LLVM 20.1.2, DRM 3.64, ...)`，`major=4 minor=6 gles=0 glthrd=1`；
  - `loadStore=1 arbLock=0 nvLock=0`、`can_use_interlock_ext=0`、`supportMemoryBarrier 1`、`supportMemoryBarrierByRegion 1`、`drawCallUseGlFinish 0`、`pc_draw_type=0`、`checkGLError=0`、`colorspace=0`、`NORMAL_CANVAS_MAX_SIZE=6000`；
  - `GpuHelper` 恒为 `AMD Radeon 780M Graphics (RADV PHOENIX)`。
- **从未出现**：`llvmpipe`、`Microsoft Basic RenderDriver`、ANGLE、D3D11/Vulkan 画布后端、软件栅格化画布。`main.cpp:400 Web module: QLiteView` 表明 `livicore.dll` 的 Chromium/ANGLE/D3D11/SwiftShader 只服务内嵌网页模块。
- exe `qputenv` 仅有：`QV4_JIT_CALL_THRESHOLD=0`、`QML_DISABLE_DISK_CACHE=1`、`QT_QUICK_FLICKABLE_WHEEL_DECELERATION=10000`、`QT_IMAGEIO_MAXALLOC="0"`、`QT_MAX_IMAGE_SIZE=""`、`QT_FONT_DPI`（均非软件渲染开关）。

### 4.2 `glInfoForDictionary`（只写快照）与 `pc_draw_type`（真开关）反汇编证据

- **`glInfoForDictionary`（不要改）**：在 `hsjpro_engine.dll` `HsjGLView::resizeGL`（`[0x180228810, 0x180229580)`）写出 JSON：`glLoadStore` xref `0x180228d27`、`glArbLock` `0x180228d87`、`glNvLock` `0x180228de7`、`glFinish` `0x180228f67`。GL 初始化（`PaintEngine` `[0x1800a8880,0x1800a928f)`）读取的是实时 GL 扩展探测变量（xref `0x1800a8ec1/0x1800a8fc9/0x1800a9021`），**不读 INI 里的 JSON**。因此改 `hsjpro.ini` 的 `glFinish=true`、`glUseLock=true` 等一律无效。
  - 映射关系：`glUseLock` = `can_use_interlock_ext`（需 `loadStore && (arbLock||nvLock) && GL>=4.6`，radeonsi 无 interlock 故恒 false）；`glFinish` = `drawCallUseGlFinish`（函数 `0x180455c20`：AMD 具备 `loadStore` + `MBBR` 时返回 0，以内存屏障替代每次 drawCall 后 `glFinish`）；`glMB/glMBBR` = `supportMemoryBarrier` / `ByRegion`。
- **`pc_draw_type` 标记文件（官方隐藏回退，重启生效）**：在 `hsjpro_engine.dll` GL 初始化（`0x180068a7d–0x180068d4f`）检查 `QStandardPaths::writableLocation(9)`（即 `.../AppData/Local/HuashijiePro/`）下文件是否存在（不读内容），优先级 `1 > 2 > 3`：
  - 存在 `pc_draw_type_1` 或 `pc_draw_type_1.txt` → `pc_draw_type=1`
  - 存在 `pc_draw_type_2` → `pc_draw_type=2`
  - 存在 `pc_draw_type_3` → `pc_draw_type=3`
  - 都不存在 → `0`（当前所有会话均为 0）。
  - 绘制循环（每 6 顶点一批，`0x180454934–0x180454b84`）按 `pc_draw_type` 分支：
    - `1`：每批后 **`glFinish()`**（最强 CPU-GPU 同步，直接排除“上一批纹理/缓冲未写完就画下一批”类同步花屏）；
    - `2`：每批后 **`glMemoryBarrierByRegion(0x428)` + `glFlush()`**（支持 MBBR 时）；
    - `3`：每批后 **`glMemoryBarrier(0x428)` + `glFlush()`**；
    - `0`：默认 loadStore 路径。
  - 自验证方法：放置标记并重启画世界、打开画布后，看日志 `[PaintEngine.cpp:247]` 的 `pc_draw_type=` 是否变为对应数字。

### 4.3 GL 报错、context 销毁与两条异常提示的真实触发逻辑

- **日志中 GL 错误/异常总账**：
  - `checkGLError` 全程恒 `0`；除 run 15 末行 `previous GL error 1282 (GL_INVALID_OPERATION) fsh="shaders/blit.fsh"` 外，其余 70 次会话 0 条运行期 `GL error`。
  - `swap-failed` 共 2 次：run 15 `error=2`（`ERROR_FILE_NOT_FOUND`，与 `blit.fsh` VBO 绑定错误 1282 同毫秒，随后进程死亡，疑似窗口句柄/HDC 已失效或销毁竞态）；run 62 `error=6`（`ERROR_INVALID_HANDLE`，Alt+笔吸色期间，`hsjpro_20261116.log:56776`），**该会话未死，继续运行 1 分 14 秒后正常 `程序结束`**。
  - 0 条 FBO 不完整、texture 分配失败、shader 编译失败、`out of memory`、`std::bad_alloc`、`context lost`、GPU reset/掉驱动记录。
  - `您当前的显卡驱动不支持打开草稿...`（检测 renderer 含 `"Microsoft Basic RenderDriver"`）：0 次触发。
- **三条提示的精确触发源（二进制证据）**：
  1. `您当前的OpenGL环境异常，请重启画世界再试！`：`HsjPaint::create`（`0x1800ad18d–0x1800ad385`）在 `QOpenGLContext::currentContext()==nullptr` 时返回的错误文案。日志 `HsjPaint.cpp` 仅 83 行常规 `:24 HsjPaint::create`，未发生空 context。
  2. `当前OpenGL环境异常，请检查显卡驱动是否正常或尝试重启画世界Pro！`：`HsjGLView::resizeGL` 检测 `checkGLError`（全局 `0x1834d1908`，来自 `0x1803d2fc9` 的 `glGetError()`）非 0 时触发。全程为 0，未触发。
  3. `画布渲染环境异常，当前画布可能无法继续正常显示。请保存作品并重启软件；若问题反复出现，请升级显卡驱动或联系画世界官方解决。`（exe 消息 VA `0x140780160`，文件偏移 `0x77eb60`）：moc 铁证——`HsjPaintView` 方法 **#13（`0xd`）= `showRenderError`（`argc=2`，flags `0x6`）**，#41 = `renderNodeReleasedForWindowClose`，#12 = `showNewWaiting`。
     - 发送函数 `0x140066090`：`QMetaObject::activate(view, metaObj=0x14071cac0, r8d=0xd, r9=args)`，`args={nullptr, &QString, &bool}`。
     - 调用 lambda **`0x1401b9980`**（`0x1401b9984–0x1401b99c2`）：构造上述文案 `QString`，以 `r8b=0`（false）调 `0x140066090`，**函数体内没有任何日志输出，也没有判断窗口是否正在关闭**。
     - 连接点：`HsjPaintView::updatePaintNode`（`.pdata` `0x1401bd260–0x1401bd70d`）中，**非窗口关闭释放分支**（`0x1401bd4bb` 分支、场景图节点尚未创建时）在 `0x1401bd5a3–0x1401bd612` 将 `QOpenGLContext::currentContext()` 的 `aboutToBeDestroyed` 连接到 `0x1401b9980`。
     - 对照正常关闭分支（`0x1401bd287`）：连接 lambda **`0x1401b97b0`**，打印 `'gl.aboutToBeDestroyed'` trace（经 `0x1401bcf60`）并发 `renderNodeReleasedForWindowClose`。
     - 日志实证：61 次 `[DrawCloseTrace] gl.aboutToBeDestroyed` 后 10 行内全部有 `window.destroyed` + `view.destroy`（随后 `openDraft` 或 `程序结束`），即全部属于正常关画布销毁；没有发现运行中孤立 context 销毁。但由于异常分支不发日志，**严谨结论是“日志未记录到正常关闭之外的 context 销毁，但不能排除静默触发过 `showRenderError` 弹窗”**。
- `canCreatePaintView`/`checkOpenGLSupport`（`0x1800a6120` / `0x1800a6280`）黑名单只针对 Glenfly Arise1020、兆芯 ZX C、Moore Threads，不针对 AMD。
- `framelessMode`（exe `0x1401220e6`，默认 0）是无边框窗口样式键，不是渲染模式键。
- `QT_OPENGL` 确实存在于 `qwindows.dll`（文件偏移 701616，VA `0x1800ac4b0`），紧邻 `Qt::AA_UseOpenGLES is no longer supported in Qt 6` 与 `angle`：它是 WGL 像素格式/旧 ANGLE 兼容环境变量，**不是画布的软件 CPU 渲染开关**。

### 4.4 `QT_WINDOWS_GL_GEOMETRY_TRACE` 关键纠偏：设 `0` 会连 `swap-failed` 一起关掉！

- qwindows `0x180062cb0` 是 `std::once_flag` 缓存的全局布尔 getter（缓存字节 `0x1800ee2f0`）。初始化段 `0x180062d3b–0x180062db7` 读取 `qEnvironmentVariable("QT_WINDOWS_GL_GEOMETRY_TRACE")`（VA `0x1800a4138`）并与 `"0"`（VA `0x1800a4134`）比较：等于 `"0"` → `xor al,al`（false），**未设置或不等于 `"0"` → `mov al,1`（true）**。即 **默认开启，设 `0` 关闭**。
- `QWindowsGLContext::swapBuffers`（`.pdata` `0x180074460–0x180074648`）：
  - `0x1800745bd`：`SwapBuffers` 返回非零（成功）直接返回；
  - 失败时 `0x1800745c1 call 0x180062cb0; test al,al; je 0x180074579` → **若该开关为 false，直接 return，连 `swap-failed` 日志都不打！**
  - 为 true 时才 `GetLastError` 并 `qInfo` 打 `[HSJ_GL_GEOMETRY v3] swap-failed hwnd=... error=...`（字符串 VA `0x1800b0bf8`），随后 `0x180074638` 恢复 `LastError` 正常返回（不崩溃）。
- **实践结论**：排查花屏/异常退出时**保持 `QT_WINDOWS_GL_GEOMETRY_TRACE` 未设置（默认开启）**，切勿为“降噪”设成 `0`（会同时失去唯一能看到 `swap-failed` 的日志通道）。只有明确不需要 `swap-failed` 的纯性能长跑才可临时设 `0`。
- 另一个环境变量 `QT_WINDOWS_GL_REFRESH_CLIENT_AREA`：qwindows 内 `qEnvironmentVariableIntValue` 读取，未设/非 0 默认开启，`0` 关闭（控制 client area 刷新处理）。机制证据高；针对 run 59 恢复最大化时的 `frame y=0 ↔ y=40` 高频振荡，设 `0` 属于**机制合理但未实测疗效**的 A/B 候选。

### 4.5 “用久了花屏”与长会话日志曲线的关系

- 长会话（run 13 9.82h、run 19 6.94h、run 25 15.37h、run 28 表观 20.71h、run 70 15.48h）**全部正常 `程序结束`**。
- 这些长会话的“长”主要包含数小时完全无业务日志的后台闲置/休眠空窗（如 run 70 仅启动 `21:14:57` 有一次 `setColorSpaceReal` HANG 自恢复，随后跨夜闲置到次日中午关窗）；有效绘制段内存稳定在约 950MB–1.12GB（run 70 全程 994–1053MB），`jobRunT` 中位数 0–15ms（p99 多在 2–20ms），无随时间单调膨胀的内存泄漏曲线，无 `GL error`、无 `swap-failed`（除 run 62 单次非致命 error=6）。
- run 59 说明：在 14 分钟最小化闲置后恢复最大化，确实出现了真实、剧烈的几何/呈现层振荡（16 秒、3.4 万条 geometry 行）与 Space 自动重复输入风暴，随后关画布和退出收尾不顺（主窗口 GL 线程继续空转 2.3s 后进程消失，下一次启动 1.8s tcache abort）。这条链支持“**最小化/恢复 + 窗口几何振荡 + 输入自动重复洪泛**”是诱发状态异常的明确场景，但日志未记录像素花屏本身。
- 若用户看到的“用久花屏”是画面局部脏块/撕裂/残影而进程不死、GL error 仍为 0，最大嫌疑区间是：① AMD radeonsi 在 `loadStore=1, interlock=0, glFinish=0` 路径下的纹理/内存同步时序（可用 `pc_draw_type_1` 验证）；② WGL 经 winex11 → XWayland 呈现/client-area 刷新（可用 `QT_WINDOWS_GL_REFRESH_CLIENT_AREA=0` 验证）。两者目前都是**待 A/B 证伪的假设，不是已证实根因**。

---

## 5. 配置文件全量脱敏核查

路径：`pfx/drive_c/users/steamuser/AppData/Local/HuashijiePro/config/`（与 RESC 对比）。

### 5.1 `hsjpro.ini`

- `[General]`：`logLevel=3`、`mainWindowX=279`、`mainWindowY=121`（RESC 为 94）、`mainWindowWidth=1080`、`mainWindowHeight=750`、`user=<redacted base64 credential>`。
- `[General] glInfoForDictionary`（JSON 快照）：`availMem=8472, glArbLock=false, glArmFetch=false, glExtFetch=false, glFinish=false, glLoadStore=true, glMB=true, glMBBR=true, glMajor=4, glMem=6291456, glMinor=6, glNvLock=false, glRender="AMD Radeon 780M Graphics (radeonsi, phoenix, LLVM 20.1.2, DRM 3.64, 7.0.0-44-generic)", glUseLock=false, totalMem=25841`。
- `[tabletInput]`：`api=1`（与 RESC 一致；RESC 仅窗口坐标、凭据和 `glInfoForDictionary` 内核版本快照不同）。

### 5.2 `settings.ini`（9,791B）

- 笔/触控/防抖相关键与实测值：
  - `pressureSensitive=true`
  - `stylusEraserEnabled=false`（笔侧橡皮开关关闭）
  - `singleFingerPaint=false`（**单指触摸画画已关闭**，双指手势与触摸拒斥配置正常）
  - `penDownType=0`、`penUpType=0`
  - `shakeFix=0.09142857142857191`（防抖值；RESC 为 `0.22857142857142856`，说明用户中途调低过防抖）
  - `pressValues`：101 个压感映射点，接近线性；`pressCtrls`：压感曲线控制点存在。
- 其他已核实键（均非渲染引擎键）：`anti=true`、`bucketAnti=true`、`gradientFillAnti=true`、`pixelBucketAnti=false`、`tolerance=16`、`undoRedoCacheSize=2`、`brushCusorType=3`、`eraserCusorType=3`、`mouseCusorType=0`、`isSystemCursorVisible=false`、`canvasCanRotate=true`、`doubleTapUndo=true`、`threeTapRedo=true`、`longPressPickColor=true`、`onionSkin*`、`colorPickerStyle=0`、`isDark=true`、`memoryColor`、`dockLayout` 等。
- Live vs RESC 差异仅：`backgroundColor`、`foreColor`、`memoryColor`、`lastBrushId`、`recentlyBrush`、`recentlySmear`、`shakeFix`、`dictEncryptedSecret=<redacted>`。
- **没有任何 `renderMode` / `renderEngine` / `softwareRender` / `useOpenGL` / `angle` / `msaa` 键。**

### 5.3 `config/` 其余文件

- `FatalCrashHistory.bin`（0B）、`CrashFile.data`（0B）：当前为空，崩溃 1h 计数来自配置/状态时间戳而非这两个文件非空内容。
- `draft/tools.ini` 及 16 份 `draft/HuaShiJiePRO_<hex>.ini`（各约 1031B，内容一致仅键序差异）：段落 `[AbsorbingColor][Animation][Bucket][Common][GradientFill][Leaf][Liquefy][Move][Perspective][Reference][Shape][Symmetry][Word]`，全是笔刷/填充/液化工具参数（如 `tolerance=16`、`anti=true`、`Liquefy strength=0.5`），无 GL/渲染键。
- 27 个 `brush/*.ini`（各 70B）：仅 `leafAlpha=1`、`leafEraserAlpha=1`、`brushWidthList=@Invalid()`。
- `brush_shortcut.json`（2B）、`quick_menu.json`（473B）、`shortcut.json`（5202B）、`shortcut_presets.json`（5326B）、`toolbar.json`（569B）、`colorCard`（8238B）：快捷键、快捷菜单、工具栏与色卡数据，无渲染键。

---

## 6. 推荐清单（严格按证据强度分档，不编造键名）

### 第一档：高证据、低风险诊断与保持现状（建议直接做）

1. **补开 Qt 数位板 debug 日志类别（环境变量）**：
   - 设 `QT_LOGGING_RULES=qt.qpa.input.tablet.debug=true`（若已有规则用分号拼接，别覆盖掉原有规则）。
   - 依据：`WTOpenW` 失败的 `Unable to open tablet.` 与成功的 `Opened tablet context` 均为 `qCDebug`（`qt.qpa.input.tablet`），目前被过滤导致每次启动都只看到误导性的 `success=true`。开启后可直接验证异常启动时 WinTab 是否打开失败或打开错上下文。证据强度：**高（qwindows 代码直接证据）**。
2. **保持 `QT_WINDOWS_GL_GEOMETRY_TRACE` 未设置（默认开启）**：
   - 依据：设 `0` 会在 `swapBuffers` 失败分支提前 return，**把 `swap-failed` 日志一并关闭**。排查期不要设 `0`。证据强度：**高（反汇编直接证据）**。
3. **保持现有 XWinTab v0.5.0 + `wintab32=native` override + `[tabletInput] api=1`，并保留两个 Steam 启动环境变量**：
   - 当前 Steam 启动选项应为 `WINEDLLOVERRIDES=mscms=n WINE_SIMULATE_WRITECOPY=1 %command%`（只读核实已在生效），`wintab32=native` 注册表 override 与 XWinTab v0.5.0 官方哈希均已在位，不要动 `icuuc.dll`、`mscms` 补丁和 `WINE_SIMULATE_WRITECOPY=1`。
   - 不要指望切回 `api=0` 获得压感：10-20 实测 `api=0` 纯鼠标零压感，`api=1` 无 XWinTab 也纯鼠标靠速度模拟。
   - 判断数位板是否真好的判据（按可靠性排序）：① `PressureTestPad` 里 `device="wintab"` `Stylus` `rawPressure` 是否连续变化（而不是 `core pointer` `Mouse rawPressure=1 phase=ignored-compatibility`）；② 画布日志是否有真实 `stylus press` 而非 `鼠标按下`、是否有 `no pressure data`；③ 开启 `QT_LOGGING_RULES` 后的 `Opened tablet context`。证据强度：**高**。

### 第二档：机制证据高、疗效未实测的单变量 A/B 实验（一次只改一项，且先记录基线）

> 适用场景：必须在能看到“画布花屏”的同一台机器、同一驱动下做对照；每次实验前记录改动项与复现时长，验证后立即回滚无效项。

1. **GL 同步回退标记文件 `pc_draw_type_1`（首选验证同步型花屏）**：
   - 操作（仅建议，不由本只读代理执行）：关闭画世界后，在 `pfx/drive_c/users/steamuser/AppData/Local/HuashijiePro/` 创建空文件 `pc_draw_type_1`，启动画世界打开画布，查日志确认 `[PaintEngine.cpp:247] ... pc_draw_type=1`。
   - 机制：每 6 顶点批次后强制执行 `glFinish()`（`hsjpro_engine.dll` `0x180454934` 绘制循环、`0x180068a7d` 初始化读取），消除 radeonsi `loadStore=1, interlock=0, glFinish=0` 路径下的批间同步竞争假设。代价：大画布笔刷吞吐量可能略降。若无效，删除该文件，再单独试 `pc_draw_type_2`（`glMemoryBarrierByRegion(0x428)+glFlush()`）或 `pc_draw_type_3`（`glMemoryBarrier(0x428)+glFlush()`）。**机制证据：高；花屏疗效：未验证。**
2. **`QT_WINDOWS_GL_REFRESH_CLIENT_AREA=0`（验证最小化恢复/几何振荡型呈现异常）**：
   - 适用线索：run 59 在最小化 14 分钟后恢复最大化出现 16 秒 `y=40 ↔ y=0` 几何风暴。若复现花屏总发生在“窗口最小化/切桌面/全屏游戏切回之后”，可单独 A/B 该环境变量（设 `0` 关闭 qwindows 的 client-area 刷新处理）。**机制证据：高；花屏疗效：中低（未实测）。**
3. **复现压感异常时立即抓三段现场，而不是马上重启了事**：
   - 不退出画布，先在画布里开 `PressureTestPad` 画两笔：若显示 `core pointer`/`Mouse`/`rawPressure=1` 为“笔变鼠标”；若显示 `wintab`/`Stylus` 但 `rawPressure` 恒 0 或 1 为“压力包无效”。
   - 观察主日志是否出现 `no pressure data` 或鼠标 LeftButton 合成。两者根因层不同（QPA 设备路由丢失 vs WinTab 压力包为零），后续修复方向完全不同。

### 第三档：明确无效、无关或证据不足，**不要改**

- **`glInfoForDictionary` 内的任何字段（`glFinish`、`glUseLock`、`glArbLock`、`glMB` 等）**：只写快照，改了不会传给 GL 初始化。证据强度：高（代码证实无效）。
- **编造的软件渲染键**：不要写 `softwareRender`、`renderMode`、`renderEngine`、`cpuRender`、`useOpenGL=false` 等——二进制与现有 INI 中全部 0 命中。
- **`QSG_RHI_BACKEND` / `QSG_RHI_PREFER_SOFTWARE_RENDERER`**：画布是 `HsjGLView` 原生 WGL 自绘，不走 QSG RHI 软件渲染路径；设了也不解决画布花屏。
- **`QT_OPENGL=software` / `QT_OPENGL=angle` / `LIBGL_ALWAYS_SOFTWARE=1`**：`QT_OPENGL` 在 Qt6 Windows 下不是画布 CPU 光栅开关；`LIBGL_ALWAYS_SOFTWARE=1` 会强行把驱动切到 llvmpipe（人为制造软件渲染新变量），当前日志从未使用 llvmpipe，无证据支持这样做。
- **`framelessMode`**：无边框窗口开关（默认 0），不是渲染引擎开关。改它无法治花屏（除非特定窗口管理器边框合成 bug 的独立实验，证据弱）。
- **`shakeFix` / `singleFingerPaint` / `pressureSensitive`（改 INI）**：`pressureSensitive` 已为 true、`singleFingerPaint` 已为 false，`shakeFix` 只影响笔迹防抖平滑；它们不能修复 WinTab/QPA 断连或 GL 花屏。
- **低优先级、未读完所有分支的环境变量**：如 `QT_QPA_DISABLE_REDIRECTION_SURFACE`、`QT_WINDOWS_GL_NATIVE_GEOMETRY` 等不作为首选推荐，避免在未做对照时叠加多个窗口变量。

---

## 7. 下次复现时的“一页判据速查”

| 现场现象 | 立刻看哪行日志 / 面板 | 判定结论 | 不要误判成 |
|---|---|---|---|
| 启动几秒死在草稿页，下次 `Fatal=0` | 末行是否 `getDraftAndFolders` + GL `success=true`；同秒 Steam console 是否 `tcache_thread_shutdown` 或 `game stopped` | 有 tcache 文本 = run 54/60 型 SIGABRT；伴随 Steam scope 结束 = run 69 型外部终止 | 不要当成“数位板初始化失败”（数位板日志 `success=true` 正常） |
| 画着画着笔没压感、右键吸色变鼠标右键 | `【HsjPaintView】` 里 `stylus press` 是否消失、变成 `鼠标按下 LeftButton/RightButton` | 笔变鼠标（run 59 中段 / run 8 型 QPA/WinTab 路由问题） | 不要看 `api=1 success=true` 就排除触控故障 |
| 笔还能画但没轻重变化 | 是否出现 `HsjPaintView.cpp:1036 [StylusPressure] no pressure data ... device="wintab"` | 有 ≥1 条且 `device="wintab"` = 压力贴 0/1（run 14 型） | 无此行不能反证压感好（短笔或鼠标模拟都不触发该检测器） |
| 弹“画布渲染环境异常...请保存作品并重启” | 日志里查不到对应行是正常的！看 `[DrawCloseTrace]` 附近是否有非关窗的 context 销毁；查 `glGetError` | 该弹窗走 `showRenderError(QString,bool)` 信号且无日志输出 | 不要因日志 0 次文案就断定用户没遇到弹窗 |
| 画布花屏但软件没退 | 查 `Shader::bindVbo previous GL error` / `swap-failed` / `pc_draw_type=`；看是否在最小化恢复后 | 有 `GL error 1282 + swap-failed` = run 15 型呈现失败；无错误但花屏 = 同步/呈现层候选（试 `pc_draw_type_1` A/B） | `native-budget-exhausted` 不是显存耗尽，只是 trace 打满 1000 条 |
| 卡死不动 | `HANG DETECTED` 的 `id=` 是什么、IO/GL thread test 是否 `ok`、`可用物理内存` | run 45 型为 `autoSaveDraftImpl` 主线程冻结而 IO/GL 活着 | 不要把内存 4GB/25GB 可用时的卡死叫 OOM |
