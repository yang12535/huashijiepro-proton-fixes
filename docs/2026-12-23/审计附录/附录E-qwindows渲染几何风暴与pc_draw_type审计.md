# 画世界 Pro 定制 `qwindows.dll` / WGL 刷新与几何振荡只读逆向审计报告

> **【主控交付补充说明】** 本文是**最终补丁部署前的基线审计快照**，正文中的「当前」「现网」均指**部署前基线时刻**（当时原版 `wintab32.dll` sha256 `80d415cb…`、原版 `XWinTabHelper.dll.so` sha256 `359a26ba…`；Proton 共享目录自带的 `wintab32.dll` sha256 `db35e6fe…` 至今未动）。**最终已部署版本**是 PE `wintab32.dll` v2（sha256 `e9e101405e72974aeb9e63f268a480ba0fb80c7a9383d6b6f4987a852f2264b4`）与原生 `XWinTabHelper.dll.so` v4（sha256 `e8c5382b7bc2c966b6d073f8852d47b92518b20e93e843e71ada77c48e7ad313`），均已写入生产 prefix、`manifest.json` 与 `patched-binaries/`。实时状态请以只读命令 `python3 "/home/<user>/Documents/Codex/2026-12-23/x20-steam-proton-huashijie-pro-gg/outputs/hsj_tool.py" status` 与[主报告](../画世界Pro-Proton问题优化报告.md)为准。
>
> - `pc_draw_type` 哨兵机制、`AllowOverlay=0` 与小写 `mesa_glthread=false` 的解读在最终配置中继续有效：当前 LaunchOptions 已带 `WINE_SIMULATE_WRITECOPY=1 mesa_glthread=false`（小写）、`AllowOverlay=0`、`WINE_SIMULATE_WRITECOPY` 与 `mscms=n` 原有兼容项完好，`pc_draw_type` 保持默认 **0**（无任何哨兵，`status` 显示 `pc_draw_type 哨兵: 0`）。
> - 验证哨兵是否生效：工具/手工改完哨兵后**必须完全退出画世界并重启**，且**打开一个草稿/画布后**才会在 `PaintEngine.cpp:247` 打印 `:"opengl pc_draw_type=N"`（不打开画布时日志没有这行——本次隔离冒烟未开画布，当天日志该字段计数即为 0）。A/B 严格单变量：`QT_WINDOWS_GL_GEOMETRY_TRACE` 保持默认开启（设 0 会连 `swap-failed` 日志一起关掉）；`QT_WINDOWS_GL_REFRESH_CLIENT_AREA` 保持默认不设；不要用 `LIBGL_ALWAYS_SOFTWARE=1`（那会人为强开 llvmpipe 软件渲染）。单变量决策树见主报告问题 2 与本文 §6。

- 审计对象：`$P/drive_c/Program Files/HuashijiePro/plugins/platforms/qwindows.dll`（`P=/home/<user>/.local/share/Steam/steamapps/compatdata/4071422257/pfx`），1,013,304 B，mtime `Oct 19 16:06`，ImageBase `0x180000000`（下文 VA 与 RVA 并列，RVA = VA − `0x180000000`）。引擎侧同步机制审计 `hsjpro_engine.dll`。
- 只读边界：全程未修改 prefix/注册表/INI/应用文件，未启动 `hsjpro.exe`，未在 `:0` 弹窗或移动光标，未用 uinput，未执行 `rm`。
- 证据分级：**【实锤】** = 反汇编指令/导入表/精确日志行号直接证明；**【推断】** = 基于实锤机制与上下文的高/中概率解释（均注明强度）。
- 可复用中间产物（均在 `work/agent-e-qwindows/`）：`qw.py`（加载器与 xref）、`part1_disasm.txt`、`helpers_disasm.txt`、`native_margins_tail.txt`、`native_trace_compact.txt`、`render_trace_compact.txt`、`qtgeom_trace_compact.txt`、`snap_6500.txt`、`log_stats.json`、`deep_log_out.txt`。

---

## 0. 一页结论（部署建议速查）

| 项目 | 结论 | 证据强度与一句话理由 |
|---|---|---|
| `QT_WINDOWS_GL_REFRESH_CLIENT_AREA` | **保持默认（不设环境变量），`=0` 不进默认启动项；仅作特定场景单变量 A/B 备选** | 【实锤】默认开启，但它**在最大化/最小化/全屏下代码级禁用**；71 个去重会话中实际触发 **0 次**（`refreshed=0, failed=0`），对 run 59 风暴（全程 `zoomed=true`）**零参与、设 0 也打断不了**。`=0` **不会关掉 Qt 正常重绘/WGL 交换**，只会关掉这段代码，故不会普遍导致残影。 |
| `QT_WINDOWS_GL_GEOMETRY_TRACE` | **保持默认开启，绝不要设 `0`** | 【实锤】设 `"0"` 会把 `swap-failed` 日志一并关掉（`0x745c1` 先查 trace 开关），丢掉最关键的呈现失败证据。 |
| `QT_WINDOWS_GL_NATIVE_GEOMETRY` | **不要动（保持默认开启）** | 【实锤】改的是 `calculateFullFrameMargins` 的边距来源；71 会话 `fullFrameMargins` 恒为 `QMargins(0,0,0,0)`、`margins hwnd=` 打印 0 次，乱设 `"0"` 无收益且可能引入标题栏/客户区坐标映射偏差。 |
| `inputMapped` | **不是开关，无法也无需改动** | 【实锤】只是 `native-` 日志里 `ClientToScreen` 的 BOOL 返回值（仅左键消息计算）。 |
| `pc_draw_type` 哨兵 | **首选默认保持 `0`（不建哨兵）**；若必须预置一个，**选 `_3` 不选 `_2`**；单步升级 `_3` → `mesa_glthread=false` → `_1`（每次只改一项） | 【实锤】默认 `0` 在本机已走“每 6 顶点 `glDrawArrays` 后 **`glMemoryBarrierByRegion(0x428)` + `glMemoryBarrier(0x428)` 双屏障**”，只缺 `glFlush`。`_2`/`_3` 都不是“额外叠加”，而是**替换掉一种屏障换 `glFlush`**；`_3` 保留全局 `MB(0x428)` 不削弱默认覆盖。 |
| 其它强证据配套 | 保留主控已定的 `AllowOverlay=0`（关 Steam Overlay）；`mesa_glthread=false`（全小写）仅作单独 A/B 项而非一次叠满 | 【实锤】`MESA_GLTHREAD` 大写被忽略；一次叠加多个变更会失去 A/B 可解释性。 |

---

## 1. `QT_WINDOWS_GL_REFRESH_CLIENT_AREA` 与 `[HSJ_WGL_CLIENT_REFRESH v1]` 完整还原

### 1.1 字符串与关键函数地址（VA / RVA）

| 对象 | VA | RVA | 说明 |
|---|---|---|---|
| `QT_WINDOWS_GL_REFRESH_CLIENT_AREA` | `0x1800aef28` | `0xaef28` | 环境变量名，仅在 `0x5f368`/`0x5f380` 读取并静态缓存 |
| `[HSJ_WGL_CLIENT_REFRESH v1] failed hwnd=` | `0x1800aef50` | `0xaef50` | 失败日志前缀（`qWarning`） |
| `[HSJ_WGL_CLIENT_REFRESH v1] refreshed hwnd=` | `0x1800aefc0` | `0xaefc0` | 成功日志前缀（`qInfo`） |
| `resized=` / `sizeChanged=` / `restored=` / `sameFrame=` | `0x1800aef80` / `90` / `a0` / `b0` | `0xaef80`–`0xaefb0` | `failed` 行的 4 个布尔字段（**无 `error=` / `GetLastError`**） |
| `qWindowsWndProc`（宿主窗口过程） | `0x180008610–0x180008bd6` | `0x8610`–`0x8bd6` | 上游 `qwindowscontext.cpp:1348` `qWindowsWndProc` 的厂商定制版；窗口类注册回调 `0x180007c30` 注册，字符串 `"qWindowsWndProc"` 佐证 |
| `windowsProc` 包装调用 | `0x18000aab0` | `0xaab0` | 封装 `QWindowsContext::windowsProc`，平台窗口指针输出到 `[rsp+0x48]` |
| 刷新请求/置 pending 函数 | `0x18005f110–0x18005f392` | `0x5f110`–`0x5f392` | 全库**唯一调用点**在 `qWindowsWndProc` 的 `0x8af5` |
| 刷新执行函数 | `0x180066a80–0x180066e4d` | `0x66a80`–`0x66e4d` | 正常入口调用点 `qWindowsWndProc` 的 `0x8690`（另 `0x866x` 在 `+0x125` 分支内调 `0x66a80` 但进去立即返回） |
| `QWindowsWindow::setFullFrameMargins` | `0x180068070` | `0x68070` | 写 `m_data.fullFrameMargins [this+0x44]`，含 `qCDebug "QWindowsWindow::setFullFrameMargins"` |
| `QWindowsWindow::calculateFullFrameMargins` | `0x18005e9e0` | `0x5e9e0` | 见第 2 节 |

`QWindowsWindow` 成员偏移（实锤）：`m_data` 位于 `this+0x20`（`flags` `+0x20`、`geometry` `+0x24`、`fullFrameMargins` `+0x44`、`hwnd` `+0x68`、`embedded` `+0x78`），`m_flags` 位于 `this+0x90`（`OpenGLSurface = 0x10`）；厂商新增两字节 **`+0x124` = pending refresh 请求**，**`+0x125` = refresh 正在执行中**（构造器 `0x5cb16` 处 `mov word ptr [rsi+0x124], r14w` 一次清零两字节）。主虚表 `0x1800ae298`：`+0x20` `setGeometry(0x681f0)`、`+0x28` `geometry()(0x62a60)`、`+0x180` `fullFrameMargins()(0x62960)`、`+0x188` `handle()(0x62dd0)`、`+0x190` `isTopLevel()(0x65a70)`。

### 1.2 环境变量读取真值表（`0x5f368`–`0x5f392`）【实锤】

- `qEnvironmentVariableIntValue("QT_WINDOWS_GL_REFRESH_CLIENT_AREA")` 得整数值 `v`，再调 `qEnvironmentVariableIsSet`。
- 启用条件精确为：**`v != 0 || !isSet`**，结果缓存到 `[0x1800ef1a4]`（guard `[0x1800ef1a8]`）。
- 因此：
  - **未设置**：默认 **开启（1）**。
  - **`=0` 或非整数字符串（如 `=false`、`=off`、`=foo`，Qt 解析得 0）**：**关闭（0）**。
  - **`=1` 或其它非 0 整数（含负数）**：开启。
- 注意它与 `QT_WINDOWS_GL_GEOMETRY_TRACE` / `QT_WINDOWS_GL_NATIVE_GEOMETRY` 的比较方式不同（后两者是字符串比较 `!= "0"`，见第 2、3 节）。

### 1.3 在 Qt 消息流程中的插入点（`qWindowsWndProc` `0x8610`）【实锤】

它不是独立定时器，也不是 `handleWmPaint`/`handleExposeEvent`/`QWindowsGLContext` 里的钩子，而是**直接插在 Win32 窗口过程 `qWindowsWndProc` 的最前端与 `WM_NCCALCSIZE` 尾部**：

1. **消息预处理拦截（`0x8642–0x8690`）**：拦截 `msg ∈ {0x47 (WM_WINDOWPOSCHANGED), 0x03 (WM_MOVE), 0x05 (WM_SIZE)}`。
   - 通过 `[0x1800ee2e0]` 上下文映射（`call 0x18000a000`）按 `hwnd` 查 `QWindowsWindow*` `qw`。
   - **若 `qw+0x125 != 0`（刷新进行中）**：
     - `msg == 0x47`：调 `0x66a80`（进去后因 `+0x125!=0` 立即返回），随后走正常流程；
     - `msg == 0x03` 或 `msg == 0x05`：在 **`0x867c–0x8683` 执行 `xor eax,eax` 直接返回 0——吞掉 `WM_MOVE` / `WM_SIZE`！** 不交给 `windowsProc`（Qt 完全收不到这次几何事件）、也不调 `DefWindowProcW`。
   - **若 `qw+0x125 == 0` 且 `msg == 0x47`**：在 **`0x8690` 同步调用 `0x180066a80(qw)`**，返回后**继续执行正常的 Qt `windowsProc`**（不阻止 `handleGeometryChange`/`handleWindowStateChange`）。

2. **`WM_NCCALCSIZE`（`0x83`）前后测量与尾部触发（`0x8700`–`0x8b00`，对应上游 `qwindowscontext.cpp:1370` 段）**：
   - 调用 `windowsProc`（或 `DefWindowProcW`）之前：记录 `beforeWinRect`（`GetWindowRect`）、`beforeClientRect`（`GetClientRect`）、`ncCalcSizeFrame_before`（入参 `lParam` 指向的 `NCCALCSIZE_PARAMS.rgrc[0]` 拷贝，`rbp-0x80`），并打 `0x9900("before", ...)`。
   - 执行原 Qt `windowsProc`（`0x18000aab0`）/ `DefWindowProcW`；之后打 `0x9900("after", ...)`。
   - 随后（`0x894f` 起）仅当 **`msg == 0x83`** 时进入厂商边距逻辑，要求：
     - `ncCalcSizeFrame_before` 非空/有效（`0x895b–0x8969`）；
     - `!(GetWindowLongPtrW(hwnd, GWL_STYLE=-16) & WS_CHILD)`（`0x896f` 起）；
     - `GetWindowPlacement` 的 `showCmd != SW_SHOWMINIMIZED(2)`（`0x899b–0x89a7`）；
     - 用前后矩形差计算 `QMargins`：`left = after.left - before.left`，`top = after.top - before.top`，`right = before.right - after.right`，`bottom = before.bottom - after.bottom`（bottom 非负判断 `js` 跳过 `0x89fd`）。
   - 若存在 `platformWindow`（`[rsp+0x48]`），在 **`0x8abe` 调 `0x180068070`（`setFullFrameMargins`）** 更新 `m_data.fullFrameMargins [this+0x44]`；否则写入 creationContext `ctx+0x40`。
   - 若之前 `GetWindowRect` 与 `GetClientRect` 均成功（`r12b`），在 **`0x8af5` 调用 `0x18005f110(qw, beforeWinRect, beforeClientRect, rgrc0_before, rgrc0_after)`**。

   **上游对照**：上游 `qWindowsWndProc`（`work/agent-xwintab/qt/src/qwindowscontext.cpp:1348` 起）只把消息转给 `QWindowsContext::windowsProc`、未处理则 `DefWindowProc`；上游 `handleWmPaint`/`handleGeometryChange`/`handleExposeEvent`/`setWindowState` 中**没有**这段刷新逻辑。厂商额外做两件事：① `WM_NCCALCSIZE` 后自行用矩形差更新 `fullFrameMargins` 并请求一次刷新；② 在下一次 `WM_WINDOWPOSCHANGED` 真正执行刷新。

### 1.4 刷新请求函数 `0x5f110` 门控伪代码【实锤】

```cpp
// void requestClientRefresh(QWindowsWindow* qw, RECT beforeWin, RECT beforeCli, RECT beforeRgrc0, RECT afterRgrc0)
if (qw->inRefresh_0x125) return;                 // 早退
qw->pending_0x124 = 0;                           // 0x5f14d：每次进来先清 pending！
if (!envRefreshEnabled_cached()) return;         // 0x5f368/0x5f380，=0 时在此退出
QWindow* w = qw->window();
if (w->surfaceType() != QSurface::OpenGLSurface) return; // surfaceType==1；虚表 [[w+0x10]+0x18] 已用 Qt6Gui.dll 实锤
if (!w->isTopLevel() || w->type() != Qt::Window /* ==1 */) return;
if (IsIconic(hwnd) || IsZoomed(hwnd)) return;    // 最小化或最大化直接不置 pending！
if (isFullScreen_sys(qw)) return;                // call 0x1800658e0
// 尺寸判定：rgrc0 尺寸 == 外框尺寸，且 != 之前客户区尺寸（且均非 empty）
if (sizeOf(beforeRgrc0) != sizeOf(beforeWin)) return;      // 0x5f23b–0x5f24d
if (sizeOf(afterRgrc0) == sizeOf(beforeCli)) return;       // 0x5f288–0x5f29a
HDC hdc = GetDC(hwnd);
if (hdc) {
    int pf = GetPixelFormat(hdc);                // GDI32!GetPixelFormat（0x5f2ee–0x5f31b）
    ReleaseDC(hwnd, hdc);
    if (pf != 0) qw->pending_0x124 = 1;          // 只有 GetPixelFormat()!=0 才置 pending=1
}
```
（注：`QSize::isEmpty` 检查在两尺寸非空门控内。）

要点：
- **只针对“非最大化、非最小化、非全屏的普通顶层窗口（`Qt::Window` 且 `OpenGLSurface`）”**，捕捉边距/非客户区调整瞬间。
- 这里出现了 `GetDC` / `ReleaseDC` / `GetPixelFormat`，但**仅用于探测像素格式，不做任何绘制或交换**。

### 1.5 刷新执行函数 `0x180066a80` 精确伪代码与早退缺陷【实锤】

```cpp
void doClientRefresh(QWindowsWindow* qw /*rdi*/) {
    if (qw->pending_0x124 == 0 || qw->inRefresh_0x125 != 0) return; // 门控早退
    qw->pending_0x124 = 0;
    HWND hwnd = qw->hwnd;                        // [rdi+0x68]
    if (IsIconic(hwnd) || IsZoomed(hwnd) || isFullScreen_sys(qw)) return;
    RECT orig; GetWindowRect(hwnd, &orig);
    int w = orig.right - orig.left;   // r12d
    int h = orig.bottom - orig.top;   // r14d
    // 对 QWindow 构造 QPointer（getAndRef，rsi=ExternalRefCountData*, rbx=QWindow*）
    qw->inRefresh_0x125 = 1;                     // 0x66b64 置 1

    BOOL r1 = SetWindowPos(hwnd, NULL, 0, 0, w, h + 1, 0x21e); // 0x66b8c：高度 h -> h+1
    bool resized = (r1 != 0);                    // [rbp-0x69]
    if (!qpAlive || qw2->handle() != qw) goto early_exit_66e05; // 0x66b9e/0x66ba9/0x66bb2/0x66bcd

    RECT cur; bool sizeChanged = false;
    if (GetWindowRect(hwnd, &cur)) {              // 0x66be2
        if ((cur.bottom - cur.top) != h) sizeChanged = true;   // r13b (0x66bf7)
    }
    BOOL r2 = SetWindowPos(hwnd, NULL, 0, 0, w, h, 0x23e);     // 0x66c1d：恢复高度 h，加 SWP_FRAMECHANGED
    bool restored = (r2 != 0);                   // [rbp-0x68]
    if (!qpAlive || qw2->handle() != qw) goto early_exit_66e05; // 0x66c31 / 0x66c4c

    qw->inRefresh_0x125 = 0;                     // 0x66c52：正常路径唯一清 0 点！
    RECT now; GetWindowRect(hwnd, &now);
    bool sameFrame = EqualRect(&now, &orig);     // 0x66c7a

    if (resized && sizeChanged && restored && sameFrame) {
        qInfo()  << "[HSJ_WGL_CLIENT_REFRESH v1] refreshed hwnd=" << hwnd ...;
    } else {
        qWarning() << "[HSJ_WGL_CLIENT_REFRESH v1] failed hwnd=" << hwnd
                   << "resized=" << resized << "sizeChanged=" << sizeChanged
                   << "restored=" << restored << "sameFrame=" << sameFrame;
    }
    InvalidateRect(hwnd, NULL, FALSE);           // 0x66dfe：erase=FALSE，仅标记脏区（异步 WM_PAINT）

early_exit_66e05:                                // 0x66e05：只释放 QPointer 引用、检查 stack cookie 后 ret
    // 【严重潜在缺陷】0x66e05 公共出口【不清】qw->inRefresh_0x125，也不打日志、不 InvalidateRect！
    releaseQPointer(rsi);                        // 0x66e0f lock xadd [rsi], -1
    return;
}
```
（说明：`refreshed` 行的具体后缀字段名以 `0x1800aef80–0x1800aefc0` 之间的格式串为准，`failed` 行明确为上述 4 个布尔字段。）

`SetWindowPos` flags 精确拆解：
- `0x21e` = `SWP_NOOWNERZORDER(0x200) | SWP_NOACTIVATE(0x10) | SWP_NOREDRAW(0x8) | SWP_NOZORDER(0x4) | SWP_NOMOVE(0x2)`（**不含 `SWP_NOSIZE`，所以高度真的改成 `h+1`**；同时带 `SWP_NOREDRAW` 不触发重绘）。
- `0x23e` = `0x21e | SWP_FRAMECHANGED(0x20)`（恢复高度 `h` 并请求非客户区重算，**依然带 `SWP_NOREDRAW(0x8)`**）。

它**绝不调用**：**`SwapBuffers`、`wglMakeCurrent`、`DwmFlush`、`UpdateWindow`、`RedrawWindow`、`glFinish`、`glFlush`、`BeginPaint/EndPaint`**（已逐个核对 `0x66a80` 全部 IAT 与内部 call）。

**它会不会触发 `WM_WINDOWPOSCHANGED` / `WM_SIZE` / 几何重入？**
- 【实锤】会。第一次 `SetWindowPos` 改高度 `h+1` 和第二次改回 `h` 且带 `SWP_FRAMECHANGED` 必然产生 `WM_WINDOWPOSCHANGED`、`WM_SIZE` 及非客户区重算：
  - 在 `+0x125==1` 期间同步到达的 `WM_MOVE` / `WM_SIZE` 被 `qWindowsWndProc` 在 `0x867c` **直接返回 0 吞掉**（Qt `handleGeometryChange` 被跳过，`m_data.geometry` 可能与真实 Win32 矩形短暂不同步）；`WM_WINDOWPOSCHANGED` 不吞但 `0x66a80` 立即返回；`WM_NCCALCSIZE` 仍会走 `setFullFrameMargins` 并调 `0x5f110`（被 `+0x125` 挡回）。
- 【推断，强度中】在 Wine `winex11` → XWayland 下，`SetWindowPos` 的 X11 ConfigureNotify 回程可能**异步**：当 `+0x125` 在 `0x66c52` 清回 0 之后迟到的 `WM_SIZE`/`WM_MOVE`/`WM_WINDOWPOSCHANGED` 到达时不再被吞，会再触发 `handleGeometryChange`，存在几何抖动通道。
- **【实锤】`0x66e05` 早退分支卡死 `+0x125` 风险（主控提示点已核实）**：全函数只有 `0x66c52` 一处把 `[rdi+0x125]` 写回 0（另 `0x66b64` 写 1）。若在两次 `SetWindowPos` 同步消息泵中 `QWindow` 被销毁（`[rsi+4]==0`）或 `QWindow::handle() != rdi`（平台窗口指针被替换），会跳 `0x66e05` **漏清 `+0x125`**：若旧 `qw` 未随之销毁且仍绑定该 `hwnd`，此后它的 `WM_SIZE` 与 `WM_MOVE` 将被 `0x867c` **永久吞掉**，导致 Qt 收不到 resize、画布/界面尺寸错乱与残影；且 `h+1` 窗口高在第二次 `SetWindowPos` 之前或中途退出时还可能残留尺寸偏差。这是厂商这段补丁本身的真实代码缺陷，**只是 71 次真实会话里它一次都没跑到这里**。

### 1.6 关键判断：`QT_WINDOWS_GL_REFRESH_CLIENT_AREA=0` 设还是不设？

**明确结论：【保持默认（不设），不要把 `=0` 放进默认启动项；仅在复现“非最大化窗口边框/客户区边距变化后残影”时作为单变量 A/B 备选。】**

1. **它解释不了也打断不了 run 59 的振荡【实锤】**：run 59 全程 `zoomed=true`、`qtState=WindowMaximized`、`IsZoomed(hwnd)==true`。`0x5f110` 和 `0x66a80` 两处都用 `IsZoomed` 直接 return；71 会话 `HSJ_WGL_CLIENT_REFRESH` 日志总数为 **0**。设 `=0` 对 run 59 这类最大化 `y=40↔y=0` 风暴的预期效果为**零**。
2. **`=0` 不会关掉正常重绘，因此不会“导致残影变多”【实锤】**：该环境变量只控制 `0x5f110` 里 `pending_0x124` 的置位（全库仅 `0x5f368/0x5f380` 一处读取该字符串）。Qt 的 `handleWmPaint`（`WM_PAINT` → `BeginPaint`/`EndPaint`/expose）、`handleExposeEvent`、画布自身的 WGL 渲染循环与 `SwapBuffers` 全都不检查它。设 `=0` **不会丢 Qt 正常 expose/paint，也不会停止画布 `SwapBuffers`**；理论上只是在它本来会命中的“非最大化边距调整”场景少一次强制 `InvalidateRect(FALSE)`，而历史 0 次命中，风险极低。
3. **关于 `0x66e05` 早退风险与预防性设 0 的权衡**：
   - `0x66e05` 漏清 `+0x125` 是实锤代码瑕疵，但触发它必须先让 `pending_0x124` 置 1（本机 71 会话从未发生）并在 `SetWindowPos` 期间销毁窗口/换 handle。
   - 如果主控出于“彻底封死 `0x66e05` 卡死 `+0x125` 的零概率但高危害风险”决定全局设 `QT_WINDOWS_GL_REFRESH_CLIENT_AREA=0`，**安全性上是可以的（不会伤正常重绘、不会增加残影）**；但报告必须明确：**这对已观测到的花屏/run 59 风暴预期无效（历史触发率 0），属于纯预防性封堵而非修复，且会占用一次 A/B 变量**。本报告首选仍是不设（少改一个无收益的启动变量），备选可作零风险封堵项。
4. **`failed` 有没有非 0 `GetLastError`？** 没有。代码只打印 `resized/sizeChanged/restored/sameFrame` 四个布尔值，不调用 `GetLastError`，也没有 `error=` 字段。

---

## 2. `QT_WINDOWS_GL_NATIVE_GEOMETRY` 与 `inputMapped`

### 2.1 `QT_WINDOWS_GL_NATIVE_GEOMETRY`（字符串 VA `0x1800af348`，RVA `0xaf348`）【实锤】

- **读取位置唯一**：`QWindowsWindow::calculateFullFrameMargins`（**`0x18005e9e0`**）内 `0x5f0a1`：`qEnvironmentVariable` 取字符串 → 与字面量 `"0"`（VA `0x1800a4134`）比较（`0x5d660`），**`enabled = (envString != "0")`**，缓存于 `[0x1800ef1b4]`。
  - **默认：未设时开启**；**`="0"` 关闭**；**`=false` / `=off` 不会关闭**（与 `REFRESH_CLIENT_AREA` 的 `qEnvironmentVariableIntValue` 规则不同）。
- **调用方**：`calculateFullFrameMargins` 在 `handleGeometryChange`（`0x639b8`）、`handleDpiChanged`（`0x634e6`）、`setParent`（`0x69760`）、屏幕变化路径（`0x5f3a0` 内 `0x5f6ff`）被调用。
- **分支逻辑**：
  1. 先走上游 `shouldOmitFrameAdjustment`：有 `Qt::FramelessWindowHint(0x800)` 且 `!(style & WS_MAXIMIZE(0x01000000))` 则直接返回（`0x5f05e`）。
  2. **native 分支**（`NATIVE_GEOMETRY` 开 且 `m_flags & OpenGLSurface(0x10)` 且 `isTopLevel()` 且 `!(m_data.flags & Qt::ExpandedClientAreaHint 0x00400000)` 且 `!IsIconic`）：直接用 `GetWindowRect(W)` 与 `MapWindowPoints(GetClientRect)` 屏幕矩形 `C_screen` 相减得 `nativeMargins`，**绕过**上游 `frameMargins_sys()`（`AdjustWindowRectExForDpi`）+ `customMargins()`、`ExpandedClientAreaHint` 扣边、`typicalFrame` 修正及 `W.size==C.size` 提前返回，`0x5f059` 调 `setFullFrameMargins`。
  3. **fallback 分支**（`0x5ed7e` 起）：`W.size == C.size` 直接返回不改；否则走上游 `systemMargins + customMargins - extendedClientAreaBorder` 及 `typicalFrame` 修正。
  - **`margins hwnd=`（VA `0x1800af368`）打印条件**：trace 开（`0x62cb0`）**且 `nativeMargins != m_data.fullFrameMargins([r14+0x44])`**（`0x5ec7c–0x5ec9e`）才打，格式 `margins hwnd=... old=... native=...`。
- **本机实况【实锤】**：71 会话 `margins hwnd=` 为 **0 次**，`geometry` 行 `margins=` 100% 为 `QMargins(0,0,0,0)`，`dpi` 恒 96。建议：**不要动**（保持默认开启）。

### 2.2 `inputMapped`【实锤】

- **不是环境变量，也不是分支开关**，只是 `0x180009900`（native trace）的日志字段。
- 仅当 `msg ∈ {0x201 WM_LBUTTONDOWN, 0x202 WM_LBUTTONUP, 0x203 WM_LBUTTONDBLCLK}`（`0x99a1–0x99ad`）时取 `inputLocal=(LOWORD(lParam),HIWORD(lParam))` 有符号坐标，调 `ClientToScreen(hwnd,&pt)`（`0x9b1b`），**`inputMapped` = `ClientToScreen` 的 BOOL 返回值**（`setne r13b`），`inputScreen` = 映射后屏幕点，`qtNativeLocal` = `qw->mapFromGlobal(inputScreen)`（`[vptr+0xd8]` = `0x180065ca0`）。其它消息恒 `inputMapped=false`、坐标 `(0,0)`。

---

## 3. `[HSJ_GL_GEOMETRY v3]` 字段、budget 与 `swap-before` 精确含义

### 3.1 总开关 `QT_WINDOWS_GL_GEOMETRY_TRACE`【实锤】

- 字符串 VA `0x1800a4138`；由 `0x180062cb0` 及 `0x9900` 内联检查 `qEnvironmentVariable(...) != "0"` 并缓存。**默认开启；只有精确 `"0"` 关闭（`=false` 仍开）**。
- **副作用（重要）**：`swapBuffers`（`0x180074460`）失败分支在 `0x745c1` 先 `call 0x62cb0; test al, al; je return`——**设 `=0` 会连同 `swap-failed` 日志一起关掉**。必须保持默认开启。

### 3.2 `frame` / `clientScreen` / `qtNative` / `qtLogical` / `ncRect` 与 `y=40` 来源【实锤】

- 快照构造 `0x180006500(out, hwnd)`：`frame` = `GetWindowRect(hwnd)` 的 `QRect`；`clientScreen` = `GetClientRect` 后 `MapWindowPoints(hwnd, NULL, ..., 2)` 映射到屏幕的 `QRect`；另含 `style`/`exStyle`、`dpi`（`GetDpiForWindow`）、`iconic`（`IsIconic`）、`zoomed`（`IsZoomed`）、`visible`（`IsWindowVisible`）；`nativeValid` = 查询均成功（`0x656f–0x65cb`）。
- **`y=40` 是实时 Win32 `GetWindowRect` 的真实位置，不是 Qt 算出的假值**：`y=40` = GNOME 顶栏工作区上沿（`32` 逻辑 px × `dpr 1.25` = `40` 物理 px，屏幕物理 `2048x1280`）；`height=1174` = `1280 − 40 − 66`（底部还扣了 66px 工作区/Dock）。`frame == clientScreen` 在全部 32,532 条 `native-` 中 **100% 成立**（margins 全 0）。`qtNative` 为 Qt 侧 `geometry_sys()`（`frameGeometry(0x61ea0).marginsRemoved(fullFrameMargins)`）或旧 `m_data.geometry`；`qtLogical` 为逻辑坐标（`y=32`）。`ncRect` 仅 `msg==0x83` 时从 `lParam` RECT 构造。
- **进制陷阱（实锤）**：`native-` 的 **`message=` 用 `Qt::hex` 十六进制打印**（`0x9c69` 设 `Qt::hex`，`0x9ca5` 才切回 `Qt::dec` 打 `wParam`）：
  - `message= 47` = **`0x47` = `WM_WINDOWPOSCHANGED`**；
  - `message= 83` = **`0x83` = `WM_NCCALCSIZE`**（B 报告写的 `0x83` 即此字段）；
  - `message= 5` = `0x05` = `WM_SIZE`（`wParam` 是十进制：`0`=SIZE_RESTORED、`1`=SIZE_MINIMIZED、`2`=SIZE_MAXIMIZED）；
  - `message= 201/202/203` = **`0x201/0x202/0x203`** = 左键 Down/Up/DblClk。

### 3.3 `native-` 与 `native-budget-exhausted`（`0x180009900`）【实锤】

- 只记录 `msg ∈ {0x05, 0x47, 0x83, 0x2e0(WM_DPICHANGED), 0x201, 0x202, 0x203}`（**不含 `WM_MOVE 0x03`**，见 `0x99ad–0x99ce`），且要求找到 `QWindowsWindow` 且 `surfaceType()==OpenGLSurface(1)`。`msg==0x82 (WM_NCDESTROY)` 时删除该 `hwnd` 的预算计数项后返回（自身不打日志）。
- **budget 真实含义**：全局 map `[0x1800ee2d0]` 按 `hwnd` 计 `native-` 行数（节点 `+8`）。`0x9a74` 若 `count >= 1000 (0x3e8)` 直接 return；每打一条 `native-` 自增（`0x9e87`），**恰好到 1000** 时额外打一条 `native-budget-exhausted hwnd=`（`0x9eb1`）。
- **它是“每 HWND 累计 1000 条 `native-` 日志”的自限流，不是显存/资源耗尽；不按时间/sequence 重置，仅 `WM_NCDESTROY` 清零。** 满 1000 后该 HWND 的 `native-` 永久静默（17 次打满后实测后续 `native-` 均为 0）。

### 3.4 `geometry-before` / `geometry`（`0x18006bc80`）——不受 budget 限制【实锤】

- 由 `handleGeometryChange`（**`0x180063970`**）调用，只检查 trace 开关与 `surfaceType==1`，**无 budget、无 sequence 限流**。
- 顺序（`0x63970`）：`0x63996` 打 `geometry-before` → `GetMenu`/`0x639b8 call 0x5e9e0` → `0x63a22` 写入新 `m_data.geometry` → `0x63a30` 打 `geometry`（`margins=` 为 `fullFrameMargins`）→ `0x63a38–0x63a53` 比较新旧 `m_data.geometry`，**相等则 `je 0x180063c65` 跳过 `QWindowSystemInterface::handleGeometryChange`**（`0x63a69`，thunk `0x180095ac8`）。
- 因此每次进入至少产 2 行，即使 Qt 判重丢弃也照打；分析真实几何上报次数要比较配对两行的 `qtNative`（run 59 中 14,942 条 `geometry` 里真变更 **7,586** 次，no-op **7,356** 次）。

### 3.5 `render` trace：`driver` / `sequence` / `frame` / `budget` / `render-budget-exhausted`（`0x180074650`）【实锤】

- 签名：`0x180074650(QWindowsGLContext* this, const char* stage, WinInfo* wi /*hglrc+0, hwnd+8, hdc+0x10*/, bool success)`。
- **调用点**：`makeCurrent`（`0x180073bf0`：`make-current-reused/bound/new`）与 `swapBuffers`（`0x180074460` 在 `0x74596` 以 `stage="swap-before"`、`r9b=1` 调用，随后 `0x745b7` 才 `call GDI32!SwapBuffers(hdc)`）。
- **【重要】`swap-before` 行的 `success=true` 恒为真（交换前硬编码传 true），不代表 `SwapBuffers` 成功！** 真实结果只看有没有 `swap-failed`。
- entry 布局（map 在 `this+0x18`，按 hwnd 经 `0x6f7c0` 查）：快照 `+8..+0x3f`、`sequence` `+0x40`、帧预算 `budget` `+0x44`、累计 render 行数 `total` `+0x48`、`driverLogged` `+0x4c`。
- **总预算 1200 行 / 每 (GLContext, hwnd)**：`0x746f3` 若 `total >= 0x4b0(1200)` 返回；打一条后 `total++`（`0x74da7`），**恰好 1200** 时打 `render-budget-exhausted hwnd=`（`0x74dd7`）。
- **sequence / 10 帧规则**：快照（frame、clientScreen、style、dpi、iconic/zoomed/visible 等）变化或 `sequence==0` → `sequence++` 且 `budget=10`（`0x7480c–0x74830`）。若 `budget<=0` 且 `success==true` 则跳过（`0x74837–0x74840`）；`success==false` 不受此限（但 `swapBuffers` 只传 true）。打印的 `frame` = `11 - budget`（`0x74bc2`，所以是 `1..10` 的帧序号，不是矩形）。**`budget` 只在 `stage=="swap-before"` 时减 1**（`0x74d9f` `qstrcmp(stage,"swap-before")`），`make-current-*` 不减 budget（只耗 1200 总额）。
- **`driver hwnd=`（`0x74943`）条件**：trace 开 + 当前 `wglGetCurrentContext/DC` 与目标相等（`0x74846–0x7487f`）+ `stage=="swap-before"`（`0x748b5`）+ 该 `(context, hwnd)` 的 `driverLogged` `+0x4c` 尚为 0（检查后立即置 1）→ **每对 (GLContext, hwnd) 只打一次**，含 `glGetString(VENDOR/RENDERER/VERSION)`、pixelFormat、QSurfaceFormat、module。
- `glStateValid = current && stage=="swap-before"`；只有它为 true 才查 `GL_VIEWPORT(0xba2)`、`GL_SCISSOR_BOX(0xc10)`、`GL_SCISSOR_TEST(0xc11)`、`GL_DRAW_BUFFER(0xc01)`（`0x748ba–0x7490e`）。
- **`swap-failed`**：`SwapBuffers` 返回 0 且 trace 开 → `GetLastError` 存 `edi` → `qInfo` 直接打 `swap-failed hwnd=... error=...`（**不经 `0x74650`，不受 1200/10 限流**）→ `SetLastError(edi)` 返回。无 abort/throw/ExitProcess。

---

## 4. 全量真实日志统计与相关性（71 个去重会话）

统计口径：`work/agent-logs/runs_exact.json` 切分的 71 个唯一会话（`LIVE` = `$P/drive_c/users/steamuser/AppData/Local/HuashijiePro/log/`；`RESC` = `/home/<user>/画世界Pro-卡死救援-20261112-140121/HuashijiePro-AppData/log/`）。RESC 的 11-11/11-12 与 LIVE 有重叠，已按 71 run 去重（直接 `grep -R` 原始目录会双算）。

### 4.1 `HSJ_WGL_CLIENT_REFRESH` 全量统计【实锤】

| 指标 | 结果 |
|---|---|
| `refreshed` 次数 | **0** |
| `failed` 次数 | **0** |
| `failed` 非 0 GetLastError | **0**（代码本就不打 GetLastError） |
| 出现日期/会话 | **无任何会话出现**（全 AppData、救援目录、Steam `console-linux.txt` grep 也全为 0） |
| run 59 风暴 16 秒内触发次数 | **0** |
| 与 `swap-failed` 的时间相关性 | **零相关**（run 15 `error=2`、run 62 `error=6` 两次会话全程 refresh 均为 0） |
| 与 `showRenderError` / `aboutToBeDestroyed`（非关窗）相关性 | `showRenderError`、`画布渲染环境异常`、`OpenGL环境异常`、`渲染环境` 在 LIVE 全部日志中均为 **0**；`gl.aboutToBeDestroyed` 共 61 次，全部伴随正常关窗序列（如 run 59 行 `34015` 在 `21:33:30.168`）。refresh 全程 0 次，无时间相关。 |
| 为什么 0 次（机制解释） | `margins=QMargins(0,0,0,0)` 在全部 71 会话 `geometry` 行中 **100% 恒为 0**；`frame==clientScreen` 在 32,532 条 `native-` 中 **100% 相等**——Wine 此处非客户区边距为 0，`0x5f110` 要求的特定尺寸/margin 条件在普通状态切换下不成立，`pending_0x124` 从未有效走到执行打日志阶段。 |

### 4.2 `swap-failed` 与 `GL error` 全量统计【实锤】

- **`swap-failed` 全 71 会话共 2 次**，error 码只有两种、各 1 次：

| error 码 | 含义 | 会话 / 文件与行号 | 时间 | hwnd / TID | 后续 |
|---|---|---|---|---|---|
| `2` | `ERROR_FILE_NOT_FOUND` | run 15：RESC `hsjpro_20261021.log:20310` | `2026/10/21 21:44:42.689` | `hwnd= 0x40112`，TID `1028`（GL 线程） | 前一行 `20309`（同毫秒）`Shader::bindVbo previous GL error 1282 fsh= "shaders/blit.fsh"`，随后**进程消失** |
| `6` | `ERROR_INVALID_HANDLE` | run 62：LIVE `hsjpro_20261116.log:56776` | `2026/11/16 21:53:17.796` | `hwnd= 0x30130`，TID `648`（GL 线程） | 会话**照常继续并正常退出** |

  - run 62 上下文（`56751`–`56776`）：`21:53:16.135` 空格切工具，`16.151`–`16.592` 按 Alt，`16.728` 再按 Alt 切工具，`17.052` `stylus press TOOL_ID_Brush` + `HsjGLView_pick_color.cpp:145 pickcolor-begin right= false short= true tool= false`（Alt+笔吸色），随后报 `error=6`（吸色 `DrawWindow` 路径与 `hglrc` 跨线程 make-current 交接附近）。
- **`GL error` 全 71 会话仅 1 条**：run 15 行 `20309` 的 `1282`（`GL_INVALID_OPERATION`），`fsh="shaders/blit.fsh"`；`1282`+`blit.fsh` 组合无第二处。
- **是否存在长时运行后纹理/FBO/VBO 状态损坏的日志证据？**
  - **【实锤】没有直接日志证据**：长会话 run 13 / 25 / 70（约 9.8–15.5 小时）均正常退出；`checkGLError=0`；无 OOM / context-lost 风暴。
  - **【可观测性边界】**：`checkGLError=0` 意味着绝大多数 GL 调用后**不主动查错**；`bindVbo previous GL error 1282` 的 `previous` 语义说明 1282 是**更早的某个 GL 调用积压下来的错误**、在 `bindVbo` 时才被读到，真正肇事点在之前某个绘制/blit 步骤。因此“日志只 1 条”不能证明运行期从无 GL 错误，只能说未触发局部自检。
  - run 15 致命前 **105 秒**发生了明显几何风暴（见 4.4），`1282 (GL_INVALID_OPERATION)` 出现在屏幕 blit shader（`blit.fsh`）上，典型诱因包括 FBO 附件/draw buffer 状态不匹配、纹理采样反馈环、或跨 context 对象状态冲突——**更符合窗口/交换链/FBO 状态瞬时冲突，而非缓慢纹理腐蚀【推断，强度中】**。

### 4.3 run 59 几何风暴逐秒统计与 `y=40↔y=0` 触发链

文件：LIVE `hsjpro_20261116.log`（run 59 行 `109–34023`；窗口 `hwnd=0x30148`，`DrawWindow`）。

**精确起始序列【实锤】**（Win32 恢复比 QML `:4` 日志早 7ms 开始）：
- `21:18:55.311`（行 `2654–2656`）：`message=47`、`message=5 wParam=1 (SIZE_MINIMIZED)`，`frame` 变 `(-32000,-32000 160x31)`，`iconic=true`，`applicationDeactivate`；行 `2664`（`21:18:55.312`）QML 打 `3`（Minimized）。
- 最小化期间 GL 在 `21:18:55–21:19:00` 又 swap 完 `sequence=3` 的 `frame=1..10`（行 `2667–2686`），非几何行全程仅 1 条（行 `2687` OssManager）。
- **恢复第 1 行 = 行 `2688`（`21:33:14.008`）**：`message=83`（WM_NCCALCSIZE），`frame` 仍 `-32000`，`iconic=false`。`14.009`（行 `2690–2695`）`47` 与 `5(wParam=2)` 把 `frame` 恢复到 `(0,40 2048x1174)`。
- 行 `2696`（`21:33:14.015`）QML 才打 `4`（Maximized）；GL 线程在 `14.017–14.030` 正常 `make-current`/`swap-before`（`sequence=4, frame=1..4`）。
- **决定性分叉（行 `2707–2719`，`21:33:14.031–14.033`）【实锤】**：
  - `2707`（`14.031`）`message=83` `frame=(0,40 2048x1174)`（正常）；
  - **`2709`（`14.032`）`message=47` `frame=(0,40 2048x1240)`**——高度突变为 `1240`（`40+1240=1280` 贴满屏幕底，**漏扣底部 66px Dock 工作区**）；`2710–2712` 的 `5(wParam=2)` 与 `83` 都是 `2048x1240`；
  - **`2713`（`14.032`）`message=47` 首次出现 `frame=(0,0 2048x1174)`**；
  - `2719`（`14.033`）回到 `(0,40 2048x1174)`；此后每 ~1ms 在两者间无限交替至结束。

**逐秒计数表（`21:33:14`–`21:33:30`）【实锤】**：

| 秒 | `geometry` | `geometry-before` | 合计 | `native-` | `swap-before` | `make-current-*` | 备注/代表行号 |
|---|---|---|---|---|---|---|---|
| `14` | 798 | 798 | 1596 | 858（430 before/428 after；其中 msg47=367、msg83=246、msg5=245） | 73 | 68 | `native-budget-exhausted` 在行 **4057**（`14.432`） |
| `15` | 988 | 988 | 1976 | **0（预算耗尽静默）** | 0 | 0 | `native-` 归零≠WM 消息停止！ |
| `16` | 982 | 982 | 1964 | 0 | 0 | 0 | |
| `17` | 1057 | 1057 | 2114 | 0 | 0 | 0 | |
| `18` | 1016 | 1016 | 2032 | 0 | 0 | 0 | |
| `19` | 915 | 915 | 1830 | 0 | 0 | 0 | |
| `20` | 850 | 850 | 1700 | 0 | 11 | 10 | GL 线程零星 swap |
| `21` | 1072 | 1072 | 2144（峰值） | 0 | 0 | 0 | |
| `22` | 1004 | 1004 | 2008 | 0 | 18 | 16 | |
| `23` | 964 | 964 | 1928 | 0 | 14 | 12 | |
| `24` | 798 | 798 | 1596 | 0 | 15 | 14 | |
| `25` | 858 | 858 | 1716 | 0 | 0 | 0 | |
| `26` | 836 | 836 | 1672 | 0 | 0 | 0 | |
| `27` | 784 | 784 | 1568（最低） | 0 | 22 | 20 | |
| `28` | 1036 | 1036 | 2072 | 0 | 0 | 0 | |
| `29` | 943 | 943 | 1886 | 0 | 0 | 0 | 行 `33390–33395`（`29.764`）`HANG DETECTED 2000 autoSaveDraftImpl`（IO ok、GL test ok） |
| `30` 尾段 | 41 | 41 | 82 | 0 | 尾段有 | 尾段有 | 行 `34015`（`30.168`）`gl.aboutToBeDestroyed`；行 `34017`（`30.189`）`view.destroy`；主窗口 GL 线程（TID 1036）在 `view.destroy` 后仍继续 `make-current-reused`/`swap-before` 至 `21:33:32.533` 进程消失 |

补充【实锤】：`0x30148` 在 `21:33:14` 前已有 **142 条** `native-`（首条行 `839`，`21:17:37.205`），`21:33:14` 当秒 858 条，相加恰好 **1000**，交叉验证 1000 阈值。风暴 14,942 条 `geometry` 中真上报 Qt 变更 **7,586 次**（约 460 次/秒），no-op **7,356 次**；`frame` 在 `(0,40 2048x1174)` 与 `(0,0 2048x1174)` 约 50/50 翻转（早期 244 次 `2048x1240`、2 次 `-32000` 残迹），`zoomed=true`、`qtState=WindowMaximized`、`style=0x970b0000`、`margins=(0,0,0,0)` 全程不变。

### 4.4 其它会话恢复最大化有没有风暴？为什么只有 run 59 这么猛？【实锤 + 推断】

**A. “只有 run 59 超 12 行/s”的口径修正**
- 按单类 `geometry` 行/s（不含 `geometry-before`）统计，71 会话中有 **3 个 run** 超 12 行/s（其余 68 个 ≤12/s）：
  - run 10：2 秒 `15/s`（`2026/10/20 23:22:53`、`:54`，轻微）；
  - **run 15：9 秒超 12/s**（`21:42:48`=13、`:49`=**92**、`:50`=13、`:51`=60、`:53`=79、`:54`=15、`:56`=14、`:57`=86、`:58`=22）；
  - run 59：**17 秒超 12/s**，峰值 **1072/s**（比 run 15 高一个数量级且持续 16 秒）。
- 若按 `geometry-before + geometry` 合计 >12/s，则 run 10（2 秒 30/s）、run 15（11 秒，峰值 184/s）、run 59 都入选。故严谨结论：**run 15 也发生过真实几何风暴（且是唯一致命 run），只是强度与持续时间远小于 run 59**。

**B. 最小化恢复对比：推翻“最小化 14m19s 是独特诱因”**
全 71 会话 `:3`（Minimized）紧接 `:4`（Maximized）的最小化→最大化恢复一共只有 **4 次**，四次最小化前 `zoomed` 全为 `true`：

| run | 最小化时刻（行号） | 恢复 `:4` 时刻（行号） | 最小化时长 | 最小化前状态 | 恢复表现 |
|---|---|---|---|---|---|
| 29 | `11-01 12:58:38.581`（行 1488） | `13:38:31.343`（行 1523） | **2392.8s（39.9 分钟）** | `zoomed=true` | `13:38:31.318` `83`→`47`→`5` 直接落 `(0,40 2048x1174)`，`geometry` 仅 2 条，`native-` 共 16 条，**完全平稳**（行 1515–1530） |
| 31 | `11-01 21:53:15.895`（行 14147） | `22:13:27.506`（行 14174） | **1211.6s（20.2 分钟）** | `zoomed=true` | `22:13:27.432` 仅 2 条 `geometry-before`+2 条 `geometry`，直接稳定 `(0,40)`，`native-` 共 12 条，**完全平稳**（行 14170–14180） |
| 39 | `11-11 20:21:10.552`（行 10671） | `21:03:28.055`（行 10712） | **2537.5s（42.3 分钟）** | `zoomed=true` | `21:03:28.044–.045` 直接 `(0,40)`，`geometry` 仅 2 条，`native-` 共 18 条，**完全平稳**（行 10704–10718） |
| 59 | `11-16 21:18:55.312`（行 2664） | `21:33:14.015`（行 2696） | **858.7s（14.3 分钟）** | `zoomed=true` | `14.032` 插进 `2048x1240` 过渡帧 → 同毫秒 `y=0` → 16 秒每秒 ~2000 行几何日志 |

- **结论【实锤 + 推断】**：最小化时长**既不是必要条件也不是充分条件**（run 39 闲置 42.3 分钟恢复完全正常，比 run 59 长近 3 倍；四次最小化前都是最大化、dpi 都是 96、均无 `WM_DPICHANGED`）。
- **run 59 独特触发点**【实锤】：只有 run 59 在恢复后第 24ms 多收到了一轮 **`2048x1240`（只扣顶栏 40、不扣底部 66 工作区）** 的 `WM_WINDOWPOSCHANGED`/`WM_SIZE`/`WM_NCCALCSIZE`，随后 1ms 内 `frame` 跳到 `(0,0 2048x1174)` 再跳回 `(0,40 2048x1174)`，形成自维持闭环。
- **自激机制**【推断，强度中-高】：一侧（Wine `winex11` 最大化 `WM_NCCALCSIZE` 矩形或 Mutter 对 maximized 窗口的 `_NET_WORKAREA` 约束）把窗口拉回 `(0,40 2048x1174)`；另一侧（Qt/QML 在几何上报后对 `x/y` 或 `geometry` 的回写）又推向 `(0,0 2048x1174)`。每次 `SetWindowPos` 改变真实 Win32 外框都产生 `WM_WINDOWPOSCHANGED` → `handleGeometryChange`（其中约 460 次/秒 `qtNative` 真变化并调用 `QWindowSystemInterface::handleGeometryChange` 上报 QML）→ QML 布局/`x,y` 绑定再写回 native 几何 → 闭环乒乓。整个过程 `margins` 恒 0，**不是 margin 值在抖，而是真实 Win32 窗口 y 坐标在 40 与 0 之间被来回 SetWindowPos**。至于 Mutter/XWayland 为什么在 `21:33:14.032` 发出那轮 1240 配置（候选：Dock/工作区更新与恢复最大化竞争、焦点激活时序竞争），应用日志无屏幕热插拔/DPI 变化记录，历史 `journalctl` 该时段查询为空，标注为**中等强度外部合成器时序竞争推断**。

**C. run 15 风暴对照（新发现：致命 run 前 105 秒就有窗口位置漂移风暴）**
- run 15（`2026/10/21`）在 `21:42:20.24` 打开草稿、`21:42:21.332` `:4` 最大化后，用户于 `21:42:47.53` 按 `Ctrl+'='`（`key=61`+`ControlModifier` 放大画布，行 `16283–16290` “放大画布结束”），`21:42:48.930` 出现中间尺寸 `frame=(0,40 1831x1049)`（`wParam=2` 但宽 1831），`21:42:48.931` 出现 **`frame=(0,0 2048x1174)`（y=0）**，`21:42:48.936` 回 `(0,40)`，行 `16320`（`21:42:48.942`）QML 打 **`2`（`Windowed` 还原，注意 Qt `QWindow::Windowed=2, Minimized=3, Maximized=4`）**。
- 随后 `21:42:48.944` 起 `frame` 出现持续线性漂移：**`(-47,-18)` → `(-51,-23)` → `(-55,-28)` → `(-58,-33)` → `(-62,-37)` … → `(-164,-61)`**（行 `16325` 至 `18729`，宽度恒 2048，x 每 ~7ms 减 3–4、y 减 4–5），`sequence` 从 3 涨到 **285**。在 `21:42:57.096`（行 **18728**）打出全库唯一一条 **`render-budget-exhausted hwnd=0x40112`**（前一行 `18727` 为 `sequence=285, frame=1` 的 `swap-before`）。`native-budget-exhausted` 在 `21:43:55.644`（行 `19859`）打满。期间用户继续来回切 `:2`/`:4`（该窗口内 `native-` 的 `zoomed` 统计 false 882 / true 202（`WindowNoState` 890 / `WindowMaximized` 194）、行 `18528` `21:42:54.985` 为 `4`、行 `18581` `21:42:56.906` 为 `2`、行 `19138` `21:42:59.552` 为 `4`），并两次按 **Meta/Super 键**（`key=16777250`，`MetaModifier`，`nativeScanCode=57435`：`21:42:51.650` 行 `17727`、`21:42:58.482` 行 `19121`——GNOME 下 Super 呼出 Activities 概览改变窗口焦点/激活态）。
- 105 秒后（`21:44:42.689`）run 15 以 `bindVbo 1282 (blit.fsh)` + `swap-failed error=2` 消失。
- **跨会话共性【推断，强度中-高】**：run 15 与 run 59 的灾难前都发生了 **Wine `winex11` 与 XWayland/Mutter 之间的几何/窗口状态同步风暴**（run 59 是最大化 `y=40↔y=0` 乒乓；run 15 是最大化/还原切换叠加持续负坐标漂移与 Meta 焦点切换）。这类风暴期间 swapchain/backbuffer 几何与逻辑 viewport/scissor/FBO 状态极易脱节，能统一解释用户看到的“花屏/画面错乱”、run 15 的 `blit.fsh 1282` 以及 run 62 吸色时的 `error=6`，比“`REFRESH_CLIENT_AREA` 引起”或“默认缺 GL barrier”更贴合证据。

---

## 5. `pc_draw_type` 同步机制与综合渲染侧建议分级

### 5.1 `hsjpro_engine.dll` 全局变量与函数精确映射（VA / 证据）

执行核心在 `hsjpro_engine.dll` **`0x180451e2f–0x180454ffe`** 绘制循环尾部（`0x180454934–0x180454b84`）；哨兵文件检测在 `0x1800682e0–0x180068ed5`；GL 能力初始化在 `0x1803d2d80–0x1803d35f8`。`0x180442c90` 内部于 `0x180442d06` 调 `QOpenGLFunctions::glDrawArrays(mode=edx, first=r8d, count=r9d)`，此处传 `edx=4`（`GL_TRIANGLE_STRIP`）、`count=6`（每批 6 顶点）、`first=r14d`（每轮 `r14 += 6`），循环次数 `r13`（批组内 quad 批数）。

| 全局地址 | 含义 | 设置位置与依据 | 本机值 |
|---|---|---|---|
| `0x1834d18d6` | **`loadStore`**（支持 `GL_ARB_shader_image_load_store`） | `0x1803d3132` 字符串，`0x1803d31d3` 置 1；日志 `loadStore` 在 `0x1800a8eae` 读它 | `1` |
| `0x1834d18d7` | `can_use_interlock_ext`（`GL_ARB_fragment_shader_interlock`） | `0x1803d31e2` 字符串，`0x1803d325c` 置 1 | `0` |
| `0x1834d18ec` | NV interlock（`GL_NV_fragment_shader_interlock`） | `0x1803d326b` 字符串，`0x1803d32de` 置 1 | `0`（`nvLock=0`） |
| `0x1834d18f1` | `GL_EXT_shader_framebuffer_fetch` 支持标志 | `0x1803d32ed` 字符串，`0x1803d3360` 置 1 | `0` |
| `0x1834d18f2` | `GL_ARM_shader_framebuffer_fetch` 支持标志 | `0x1803d336f` 字符串，`0x1803d33e2` 置 1 | `0` |
| `0x1834d18ed` | **interlock 合并大批路径标志**：`loadStore!=0` 且（ARB 或 NV interlock）且 `GL major*10+minor >= 46 (0x2e)` | `0x1803d3481` 先置 0；`0x1803d3488–0x1803d34ba` 判断后 `0x1803d34ba` 置 1 | **`0`**（无 interlock，保持 0） |
| `0x1834d18ee` | **`glMB`**（`glMemoryBarrier` 函数指针非空） | `0x1803d34d1 call 0x18046c480`（查函数表 `+0x980` 指针，`0x18046c48a`）存于 `0x1834d18ee`（`0x1803d34d6`）；日志 `glMB` 在 `0x180228e94` 读它 | `1` |
| `0x1834d18ef` | **`glMBBR`**（`glMemoryBarrierByRegion` 函数指针非空） | `0x1803d34e0 call 0x18046c4a0`（查 `+0x988` 指针，`0x18046c4aa`）存于 `0x1834d18ef`（`0x1803d34e5`）；日志 `glMBBR` 在 `0x180228ef4` 读它 | `1` |
| `0x1834d18f0` | **`glFinish`**（日志字段 `glFinish` = `0x180455c20` 返回值） | `0x1803d34ef call 0x180455c20` → `0x1803d34f4` 存入 `0x1834d18f0`；日志 `glFinish` 在 `0x180228f54` 读它 | `0` |
| `0x1834d1908` | `checkGLError`（dword） | `0x1803d2fe0` | `0` |
| `0x1834d190c` | **`pc_draw_type`**（dword） | `0x180068a9b/adc` `pc_draw_type_1` 或 `pc_draw_type_1.txt` → 置 1（`0x180068b79`）；`pc_draw_type_2(.txt)` → 置 2（`0x180068c61`）；`pc_draw_type_3(.txt)` → 置 3（`0x180068d4f`）。**`.txt` 后缀同名文件也能触发！** | `0`（默认） |

**`0x180455c20`（计算 `glFinish` 全局标志）精确逻辑**：
```c
if (ARM_fbfetch_18f2 != 0) return 0;        // 0x455c24
if (EXT_fbfetch_18f1 != 0) return 0;        // 0x455c2d
if (loadStore_18d6 == 0) return 1;          // 0x455c36 -> 0x455c61 (al=1)
if (interlockBatch_18ed != 0) return 0;     // 0x455c3f -> 0x455c68 (al=0)
bool ok = [0x1834956c3] ? glMBBR_ptr_ok(ctx) : glMB_ptr_ok(ctx); // 0x455c48-5b（0x1834956c3 来自 0x1803d2f33 "AMD" 字符串判断）
return ok ? 0 : 1;
```
本机 `loadStore=1, 18f1=0, 18f2=0, 18ed=0` 下，无论 `0x1834956c3` 取值如何，`glMBBR` 与 `glMB` 函数指针都非空（`glMB=1 glMBBR=1`）→ **必返回 `0`，日志 `glFinish=0`**【实锤】。

### 5.2 本机 `pc_draw_type=0` 实际执行的循环（逐指令核实）【实锤】

`0x180454934` 读 `pc_draw_type` 分派：
- **`1` → `0x180454942` 循环**（`r13` 次）：`glDrawArrays`（`0x454953`）→ **无条件 `glFinish()`**（`0x45495b`）。
- **`2`（`_2`）→ `0x180454981` 循环**（`r13` 次）：`glDrawArrays`（`0x454992`）→ `call 0x46c4a0(rsi)`（**只检查 `glMemoryBarrierByRegion` 函数指针非空**，不是独立配置开关；本机恒真）→ 为真才执行 **`glMemoryBarrierByRegion(0x428)`（`0x4549ab`）+ `glFlush()`（`0x4549b4`）**；若为空则 `je 0x1804549ba` **连 `glFlush` 一起跳过**。
- **`3`（`_3`）→ `0x1804549e0` 循环**（`r13` 次）：`glDrawArrays`（`0x4549f1`）→ **无条件 `glMemoryBarrier(0x428)`（`0x4549fe`）** → **无条件 `glFlush()`（`0x454a07`）**。
- **`0`（默认）→ `0x180454a25` 分派**：
  - 若 `r12b==0` 或 `18f1!=0` 或 `18f2!=0` 或 `loadStore==0` → 跳 `0x180454b66`：**只做一次合并 `glDrawArrays(4, 0, r13*6)`，无 barrier/flush/finish**（靠外层 pass 边界同步）。
  - 满足 loadStore 批条件后再看 `18ed`：`18ed!=0`（本机不是）走 `0x454a62`（`glColorMask(0,0,0,0)` 合并成一次大 draw 后末尾各一次 barrier，无 flush）。
  - **`18ed==0`（本机走这条，`0x454a5c je 0x180454b00`）→ `0x180454b10` 循环（`r13` 次）**：
    ```asm
    0x180454b21  call 0x180442c90                    ; glDrawArrays(GL_TRIANGLE_STRIP, r14, 6)
    0x180454b29  call 0x18046c4a0                    ; glMemoryBarrierByRegion 指针存在？(本机真)
    0x180454b2e  test al, al / je 0x454b40
    0x180454b3a  call glMemoryBarrierByRegion(0x428) ; 每批都调
    0x180454b43  call 0x18046c480                    ; glMemoryBarrier 指针存在？(本机真)
    0x180454b48  test al, al / je 0x454b5a
    0x180454b54  call glMemoryBarrier(0x428)         ; 每批也都调
    0x180454b5a  add r14d, 6 / sub rbx, 1 / jne 0x454b10
    ```
  - **【实锤】本机默认 `pc_draw_type=0` 在 loadStore 批路径已经每批执行 `ByRegion(0x428)` + 全局 `MB(0x428)` 双屏障，唯一缺的是 `glFlush()`（和 `glFinish()`）！**

### 5.3 `_2` / `_3` / `_1` 与默认的真实差异、机制关联强度与代价

- **`0x428` 位含义**：`0x400 (GL_FRAMEBUFFER_BARRIER_BIT) | 0x20 (GL_SHADER_IMAGE_ACCESS_BARRIER_BIT) | 0x08 (GL_TEXTURE_FETCH_BARRIER_BIT)`。同步 `imageStore` 写与后续 `imageLoad`、纹理采样、FBO 读写。
  - **注意 `0x428` 不含 `GL_SHADER_STORAGE_BARRIER_BIT (0x2000)`、也不含 `GL_TEXTURE_UPDATE_BARRIER_BIT (0x100)` / `GL_BUFFER_UPDATE_BARRIER_BIT (0x200)`**【实锤】。若部分笔刷走 SSBO 而非 image load/store，`0x428` 在规范上不覆盖 SSBO 可见性。
- **差异对照表【实锤】**：

| 模式 | 每 6 顶点批 draw 后的 GL 调用 | 相对默认 `0`（双 barrier）的真实变化 | 代价 |
|---|---|---|---|
| 默认 `0` | `ByRegion(0x428)` + `MB(0x428)` | 基线 | 无 CPU-GPU 阻塞；驱动可合并/延迟提交命令缓冲 |
| `_2` | `ByRegion(0x428)` + `glFlush()` | **删掉默认的全局 `MB(0x428)`**，新增每批 `glFlush` | 每批一次提交（ioctl/winsys flush），小批密集时增加 CPU 开销与命令碎片，可能掉帧；不阻塞等 GPU |
| `_3` | 全局 `MB(0x428)` + `glFlush()` | **删掉默认的 `ByRegion`**（保留全局 `MB`），新增每批 `glFlush` | 与 `_2` 同量级；全局 `MB` 的 cache 维护语义覆盖不比 `ByRegion` 窄 |
| `_1` | **`glFinish()`** | 用每批 `glFinish` 替代 barrier（完全串行化） | **最大**：每 6 顶点一次 CPU 等 GPU 排空，叠加 Wine/X11 同步开销，极易引起笔画卡顿与帧率下降 |

- **机制关联强度评估**：
  - 【实锤】默认 `0` 已经有 `0x428` 双屏障，**“默认缺 image/FBO barrier 导致同 context 内不可见”不成立**。`_2`/`_3` 补的不是“补一条默认没有的内存屏障”，而是 **① 用 `glFlush()` 强制每批把用户态命令缓冲推给内核 DRM/驱动队列（防命令积压与延迟批量提交）；② 顺带改变了双 barrier 为单 barrier**。在 `mesa_glthread` 默认开启（有 `gl0` 线程）时，默认路径 draw+barrier 先进 Mesa 命令队列异步转发，`glFlush` 能缩短转发/提交延迟。
  - 【推断，强度中】若花屏根因在 **Win32/X11 几何振荡、swapchain/FBO/context 状态失步**（run 59、run 15、run 62 的证据都指向这层），改 `pc_draw_type` 预期收益有限；若花屏根因是 **Mesa `gl0` 异步提交与 `loadStore` 批间可见性**的交互，则 **`glFlush` / `mesa_glthread=false` 才可能有效**。
  - **为什么若预置必须选 `_3` 不选 `_2`**：`_2` 在加 `Flush` 的同时**删掉了默认已有的全局 `MB(0x428)`**（只留 `ByRegion`），一旦结果变化无法区分是 `Flush` 起效还是全局 `MB` 被削弱所致（若 radeonsi 对 region/global barrier 的 cache flush 范围不同，`_2` 还可能往覆盖不足方向退化）；`_3` 保留全局 `MB(0x428)`，相对默认净增量集中在 `glFlush`，变量更干净。主控 pbuffer 实测两者 `glGetError()=0` 只证明合法无错误，不证明真实负载疗效。
  - 另外哨兵同时认 `pc_draw_type_2` 与 `pc_draw_type_2.txt`（`0x180068b88/0x180068bc6`），**测试后清理时要确认两种文件名都不存在**，否则会意外残留生效。

### 5.4 综合建议三档分级与最优 A/B 顺序

#### 第一档：强证据直接做（默认组合）
1. **保持 `pc_draw_type` 默认 `0`（不建任何 `pc_draw_type_*` / `.txt` 哨兵）**：默认已有 `ByRegion(0x428)+MB(0x428)` 双屏障，历史基线干净（71 会话 `pc_draw_type=0`），先做单变量实验。若主控基于风险偏好想**立即预置一个预防哨兵**，则**明确选 `_3` 不选 `_2`**（标注属“机制合理的预防项，疗效未实测”）。
2. **`QT_WINDOWS_GL_GEOMETRY_TRACE` 保持默认开启（绝不设 `0`）**：保住 `swap-failed` 和不受限的 `geometry` 行。
3. **Steam Overlay 关闭（`AllowOverlay=0`）**：保留主控相关性规避项。
4. **`QT_WINDOWS_GL_REFRESH_CLIENT_AREA` 不设（保持默认）**、**`QT_WINDOWS_GL_NATIVE_GEOMETRY` 不设**：基线少加无效变量（若团队一致决定用 `REFRESH_CLIENT_AREA=0` 封堵 `0x66e05` 潜在 `+0x125` 卡死，也可安全设置，但须注明它对历史 0 次触发的机制属预防封堵而非花屏修复）。
5. **使用侧规避（零成本）**：最小化长时间恢复后若察觉窗口跳动/画面撕裂残影，先停手 1–2 秒确认草稿自动保存，避免立即连续落笔或强行杀进程；避免在最大化/还原动画中狂按 Super(Meta) 或连点最大化/还原（run 15 风暴伴随 Meta 键与 `:2`/`:4` 连切）。

#### 第二档：机制合理低风险可做（单步升级顺序，严格一次只改一项）
- **推荐默认组合**：`pc_draw_type` 保持 `0` + `QT_WINDOWS_GL_GEOMETRY_TRACE` 默认开 + 关 Steam Overlay（`AllowOverlay=0`）+ 两个 `QT_WINDOWS_GL_*` 厂商开关均不设。
- **若默认组合下仍复现花屏，按以下顺序单步 A/B（每步确认无效后撤回再试下一项）**：
  1. **先看日志分类型**：
     - 若花屏时 `geometry`（不受 budget 限流）再次 >200 行/s（伴随 `frame` 在 `y=40`/`y=0` 或负坐标横跳）：这是 **wine `winex11` 几何/呈现重入风暴**，**不要加 `pc_draw_type`**（治不了），直接做呈现/驱动提交侧实验：单独设小写 **`mesa_glthread=false`**（主控已验证能关 radeonsi `gl0` 线程）作第 1 步；若几何风暴本身仍频发，结合主控其他分支评估 Proton/呈现层规避。
     - 若是画笔叠加错乱/色块类花屏且几何平稳：第 1 步单独建 **`pc_draw_type_3`**（全局 `MB(0x428)`+`glFlush`）。若有效但嫌开销，可单独换 `_2` 对比；若无效，删掉 `_3`（含 `.txt`）进入下一步。
  2. **第 2 步**：撤掉 `_3`，单独设小写 **`mesa_glthread=false`**（若第 1 步已测过且无效则跳过），排除 `gl0` 线程异步提交重排。不要与 `_3` 同时开启（否则无法归因）。
  3. **第 3 步（诊断性上限验证，不做长期默认）**：前两步都无效时，短期单独建 **`pc_draw_type_1`**（每批 `glFinish`）测一次：若 `_1` 能彻底消除画笔花屏，坐实批间 GPU 完成时序问题；若 `_1` 也无效，即可有力排除 `loadStore` draw 级同步，把资源集中到 FBO/blit/context 呈现状态机（重点查 `blit.fsh 1282` 与 `swap-failed`）。

#### 第三档：不要动 / 有害 / 易误判
1. **不要设 `QT_WINDOWS_GL_GEOMETRY_TRACE=0`**（连 `swap-failed` 一起关，`0x745c1`）。
2. **不要动 `QT_WINDOWS_GL_NATIVE_GEOMETRY`**（改 `fullFrameMargins` 来源，无收益且可能引坐标偏移）；不要设 `=false` 以为能关 `TRACE` 或 `NATIVE_GEOMETRY`（它俩只认精确字符串 `"0"`）。
3. **不要把 `inputMapped` 当开关**（纯 `ClientToScreen` 返回值日志字段）。
4. **不要把 `native-budget-exhausted`（1000 行/HWND）/ `render-budget-exhausted`（1200 行/(context,hwnd)，外加每 sequence 10 次成功 `swap-before`）当成显存/资源耗尽**：纯日志限流。run 59 `21:33:15` 后 `native-` 为 0 是日志被静默，风暴仍在继续（看 `geometry` 的 `frame`）。
5. **不要把 `swap-before ... success=true` 当成 `SwapBuffers` 成功**（交换前硬编码 true），也不要拿 `swap-before` 行数直接当帧率（sequence 变化重置配额，`make-current` 不减帧预算）。
6. **不要长期默认用 `_1`（`glFinish`）**（每批 CPU 等 GPU，性能代价大）。
7. **不要一次叠加多个开关变更**（如同时设 `REFRESH_CLIENT_AREA=0` + `_3` + `mesa_glthread=false`），否则 A/B 不可解释。
8. **不要把 `QT_WINDOWS_GL_REFRESH_CLIENT_AREA=0` 当成最大化几何振荡/花屏的修复手段默认开启**（最大化禁用、71 会话 0 触发）。

---

## 附录：上游对照与辅助文件索引

- 上游 Qt 6.12：`work/agent-xwintab/qt/src/qwindowscontext.cpp`（`qWindowsWndProc` 约 1348 行、`WM_NCCALCSIZE` 约 1370 行）；`work/agent-xwintab/qt/src/qwindowswindow.cpp`（`isFullScreen_sys` 约 2766 行、`isTopLevel` 约 3903 行、`setFullFrameMargins`、`calculateFullFrameMargins`、`handleGeometryChange`）。
- `isFullScreen_sys` 等价函数 **`0x1800658e0`**（RVA `0x658e0`）：`isTopLevel()` + `frameGeometry(0x61ea0).marginsRemoved(fullFrameMargins())`（若 `m_flags & HasBorderInFullScreen(0x200000)` 则 `+= QMargins(1,1,1,1)`），与 `screenForGeometry()->geometry()` 比较，与上游一致。
- 完整反汇编与统计中间文件：`work/agent-e-qwindows/` 下 `part1_disasm.txt`、`helpers_disasm.txt`、`native_margins_tail.txt`、`native_trace_compact.txt`、`render_trace_compact.txt`、`qtgeom_trace_compact.txt`、`snap_6500.txt`、`log_stats.json`、`deep_log_out.txt`；71 会话切分 `work/agent-logs/runs_exact.json`。
