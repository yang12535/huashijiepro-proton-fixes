# 画世界 Pro 三项兼容补丁与 Proton / 图形 / 输入环境审计报告（子代理 C）

> **【主控交付补充说明】** 本文是**最终补丁部署前的基线审计快照**，正文中的「当前」「现网」均指**部署前基线时刻**（当时原版 `wintab32.dll` sha256 `80d415cb…`、原版 `XWinTabHelper.dll.so` sha256 `359a26ba…`；Proton 共享目录自带的 `wintab32.dll` sha256 `db35e6fe…` 至今未动）。**最终已部署版本**是 PE `wintab32.dll` v2（sha256 `e9e101405e72974aeb9e63f268a480ba0fb80c7a9383d6b6f4987a852f2264b4`）与原生 `XWinTabHelper.dll.so` v4（sha256 `e8c5382b7bc2c966b6d073f8852d47b92518b20e93e843e71ada77c48e7ad313`），均已写入生产 prefix、`manifest.json` 与 `patched-binaries/`。实时状态请以只读命令 `python3 "/home/<user>/Documents/Codex/2026-12-23/x20-steam-proton-huashijie-pro-gg/outputs/hsj_tool.py" status` 与[主报告](../画世界Pro-Proton问题优化报告.md)为准。
>
> - **附录 C 曾建议「复制 Proton runner 到 `compatibilitytools.d` 锁版本」——主控明确未采纳**：① 实测 `Proton - Experimental` 目录占 **1.5 GB**，而 `/home` 分区只剩 **2.7 GB** 可用（`df -h` 100% 边缘），复制一份会吃掉过半剩余空间；② 同一 prefix 降级 Proton `major.minor` 会触发 `upgrade_pfx` 调用 `remove_tracked_files()`，删除 `tracked_files` 中的 `user.reg`（第 1 行）、`mscms.dll`、`wintab32.dll`，并删除 `creation_sync_guard` 触发 `copy_pfx()` 重建——反而洗掉补丁与 `user.reg` 里的 `wintab32=native` override。
> - **普通升级与同版本（`11.0-100`）更新不会洗掉普通文件补丁**：`file_is_wine_builtin_dll`（`proton:82`）对普通文件补丁返回 False，`upgrade_pfx` 在 `old_ver == CURRENT_PREFIX_VERSION` 时于 `proton:681–682` 直接返回，`update_builtin_libs` 在目标非 builtin 普通文件时于 `proton:926–928` `continue`（`smoke_v2` 与最终冒烟实测 `proton run` 全程后两补丁、`mscms.dll`、`icuuc.dll` 哈希全不变）。**严禁在 Steam「属性 → 兼容性」里强制切到旧版 Proton / 旧 GE-Proton 做降级**。
> - `reapply` **只恢复两个补丁二进制，不恢复 `mscms.dll`**。已额外把现有兼容补丁 `mscms.dll` 备份到 `outputs/backup-20261223-153226/compat-patches-backup/mscms.dll`（附原子恢复说明 `README.txt`）。下一次 Proton 计划更新时间（`appmanifest_1493710.acf` 的 `ScheduledAutoUpdate=1798146312`）为 **2026-12-25 05:05:12 CST**（同 11.0 普通更新安全，但仍建议更新后用 `status` 看一眼）。

- **审计时间**：2026-12-23（Asia/Shanghai）
- **审计范围**：当前 Steam Proton Experimental、机器上其他 Proton/GE/Wine、prefix `4071422257` 中三项兼容补丁（`mscms.dll` native 替换 + `mscms=n`、`icuuc.dll` 转发、`WINE_SIMULATE_WRITECOPY=1`）及 XWinTab v0.5.0、Steam Overlay、Mesa glthread、画世界自研引擎 OpenGL 同步参数。
- **合规声明**：全程**未修改** prefix `4071422257`、Steam 配置（`shortcuts.vdf` / `config.vdf` / `appmanifest_*.acf`）或共享 Proton 目录；**未启动 Steam 或 hsjpro 正式界面**。所有下载的源码/issue JSON、反汇编脚本与独立 glthread 测试脚本均放在 `work/agent-proton/`。结束时 prefix 关键文件 sha256 已复核与任务描述完全一致：
  - `system32/wintab32.dll` = `80d415cbde608f528a5b5976074d49d40272e047c8282278ebeb0c1715d560ca`
  - `system32/XWinTabHelper.dll.so` = `359a26ba6a3ef02bc13513b60919c73495c0adf6f1aaea829586367e258736fd`
  - `system32/mscms.dll` = `68c9e587468c3e82f072ece3869fe6a50f1f215a3c8c0be1c9181eb8c3c50083`
  - `HuashijiePro/icuuc.dll` = `3cbf90e9370ee8a010e6181931a4d2110573f480e28c88b0914a6a02cd63111c`
- **证据标签**：**【已证实】** 有本机文件哈希/反汇编/源码/日志/独立测试直接支撑；**【推断】** 由证据推导但未在正式界面做对照运行；**【未验证】** 需后续受控 A/B 或用户操作确认。

---

## 0. 执行摘要与三项补丁处置总表

### 0.1 三个补丁的结论：**三项都必须保留，全部不是“花屏/久用异常”的根因，也不是 Proton 更新后已经原生修好的功能**

| 项目 | 处置 | 核心理由（证据见对应章节） |
|---|---|---|
| `WINEDLLOVERRIDES=mscms=n` + 替换的 `system32/mscms.dll`（`68c9e587…`） | **保留**（可选做非紧急收纳：把 `mscms=n` 移入 `hsjpro.exe` AppDefaults 注册表，非必需） | **【已证实】** 当前 Proton `experimental-11.0-20261209` 自带 `mscms.dll`（`ddd8db00…`）与 10 月原版相比 `.text` 100% 相同，`WcsCreateIccProfile`（RVA `0x12e8`）仍是会 `RaiseException(0x80000100)` 崩溃的 `__wine_spec_unimplemented_stub`。上游修复提交 `6bf850b5`（改为 C 代码 `return NULL`）尚未进入当前 Proton。prefix 补丁 DLL 与当前 Proton 的 `.text` 完全一致（只差 14 字节标记与 stub 指令），仅导入系统 DLL，**不存在 10 月旧 PE 与 12 月 Wine 内部 CRT/ABI 不匹配问题**。移除会立即恢复 ICC 颜色配置崩溃路径。 |
| 程序目录 `icuuc.dll` 转发 DLL（`3cbf90e9…`） | **保留** | **【已证实】** 转发的全部 **20 个符号**在当前 Proton `icu.dll` 导出表中全部存在，`UCNV_*_CALLBACK_*` 在 `.text` 内为真实函数；`Qt6Core.dll` 确实导入这 20 个符号，且 Proton 不自带 `icuuc.dll`。ICU 主版本链（`icu.dll` → `icuuc68.dll` `_68` 后缀）仍匹配。删除会导致 Qt6Core 启动即缺导出失败。 |
| `WINE_SIMULATE_WRITECOPY=1` | **保留**（严禁因“怀疑写保护语义”而直接删除） | **【已证实】** 该环境变量只在 `ntdll.so` 的 `NtProtectVirtualMemory` 中改变 **已完成的 `mprotect`** 之后记录在 `pages_vprot` 里的“旧保护返回码”（把 `PAGE_WRITECOPY(0x08)` 报成 `PAGE_READWRITE(0x04)`，或 `0x80`→`0x40`），**不会把页额外设为可写、不破坏 W^X、不作用于匿名堆/JIT 页**，且下一次 `VirtualProtect` 即清除。它绕过的是 `livicore.dll`（V8 嵌入）启动早期对自身 `.data` 镜像页做 `VirtualProtect(..., PAGE_READONLY, &old_protection)` 的 release 断言 `Check failed: 0x04 == old_protection`（已在 10-20 minidump 调用栈中坐实）。Wine `bleeding-edge` 与 `experimental_11.0` HEAD 均未修。与数小时后画布花屏无内存机制关联。 |

### 0.2 两个症状当前最可能的机制与优先动作

- **症状 1（启动看脸、数位板/触控异常）**：
  - **【已证实】** 当前 Proton 原生 `wintab32` 无法在 Qt 使用的消息窗口（`HWND_MESSAGE`）上 attach，Wine 上游 `wintab.c` 自 10 月后无相关修复；Windows Ink（`api=0`）在 Proton 11 与两个 GE 版本中仍是未实现 stub → **`tabletInput/api=1` + XWinTab 目前仍不可直接撤掉，也不要切 `api=0`**。
  - **【已证实】XWinTab v0.5.0 官方二进制存在确定性的上下文句柄锁死状态机缺陷**：`WTOpenW` 在设备初始化/队列/线程成功之前就把全局 `handle` 写成 `128`；无设备 dummy 路径甚至返回 `HCTX=128` 并发送 `WT_CTXOPEN`，使应用日志显示 `TabletInputManager ... success=true`（**`success=true` 不代表数位板真的工作**）；而 `WTClose` 在 `id==-1` 路径清了 `g_isLoaded=0` 却**不清 `handle`**，导致本进程后续每次 `WTOpenW` 都在 `handle!=0` 处直接失败返回 NULL，**直到整个进程退出才恢复**。这精准解释“启动看脸、坏一次本进程内反复重开都好不了、杀掉重启又有概率好”。
  - **【已证实】双路输入并发真实存在**：替换为 native XWinTab 后，Wine `winex11.drv` 的核心鼠标事件通路完全未被禁用，仍向窗口投递 `WM_MOUSEMOVE`/`WM_LBUTTON*`。应用日志 `PressureTestPad` 实测同时收到 `wintab` 压感事件与 `core pointer` 鼠标事件（`rawPressure=1`），其中鼠标按下/移动被应用标为 `phase=ignored-compatibility`，但鼠标释放事件标为 `phase=release`。同时 XWinTab 不发系统光标吸附（无 `XWarpPointer`/`xcb_warp_pointer` 调用），叠加非 valuator 包发出 `(0,0,0)` 坐标与 XCB 出错即永久退出读线程，均可能造成落笔跳点/模式误判。
  - **【已证实】** 两次 `tcache_thread_shutdown(): unaligned tcache chunk detected` 都发生在**几秒内连续杀掉/重启画世界**的爆发窗口，同一秒日志伴随 `gameoverlayui` breakpad/minidump 初始化，1 秒后 Steam 判定 gameid `17486625442055061504` 游戏停止并批量清理进程。它代表**进程退出前更早时刻已发生堆元数据破坏**；日志未标明进程名（`hsjpro.exe` 还是 `gameoverlayui` 均有可能）。
  - **优先动作**：① 12 月 25 日 05:05 CST 前把当前 Proton 实体复制为 `compatibilitytools.d` 自定义 runner 锁版本（防止自动更新改变基线）；② 单独关闭 Steam Overlay（`AllowOverlay=0`）做单变量 A/B；③ 若数位板坏，**完整退出进程再启动**（不要在应用内反复开关或连续强杀）；④ 中期用**最小改动补丁版 XWinTab**（修 `handle`/`g_isLoaded` 锁死 + 非 valuator 包沿用上次坐标/压感 + 释放 `xcb_event`）替换官方 v0.5.0，**不要**恢复 10-21 已被用户回滚的复杂 `middle-pan` 侧键桥接版（`5dbbbd7e…`）。

- **症状 2（时间久了“软件渲染花屏”）**：
  - **【已证实】** 当前画布走 **Wine GLX → 宿主 radeonsi（`AMD Radeon 780M`）硬件 OpenGL 4.6 Compatibility Profile**，经过 **X11/XWayland（`winex11.drv`）**，不是 `winewayland.drv`、不是 DXVK/Vulkan、也不是 llvmpipe 软件渲染。用户说的“软件渲染”指应用内画笔/画布软件管线，不是 Mesa llvmpipe。
  - **【已证实】Mesa glthread 在 radeonsi 上默认开启，且上层变量名陷阱已实测**：`hsjpro.exe` 不在 `drirc` 禁用名单里；`MESA_GLTHREAD=0`（大写）**在本机 Mesa 25.2.8 完全无效（被忽略）**，只有小写 `mesa_glthread=false` 才真正关闭 `python3:gl0` 分发线程。Mesa 上游有 glthread 导致 **Wine 渲染颜色错误**（#8026，open）与 **`XLockDisplay` 下 `glXSwapBuffers` 死锁且明确点名 radeonsi**（#11558，open）的案例；另有 Compatibility Profile 状态查询错误（#17270）。
  - **【已证实】** 应用日志存在真实长跑异常：11-16 会话在开启约 **36 分钟**后（`21:53:17.796`）出现 `[HSJ_GL_GEOMETRY v3] swap-failed hwnd=0x30130 error=6`（`ERROR_INVALID_HANDLE`，发生在 Alt+数位板吸色特殊渲染路径的 `DrawWindow` 上）；日志还显示同一 `hglrc` 在多线程间频繁交接 `wglMakeCurrent`。这与 Mesa glthread 异步命令队列 + Steam Overlay hook `glXSwapBuffers` 在特定 drawable/context 状态下交互不良高度吻合（**【推断】**，需单变量 A/B 证实）。
  - **【已证实】引擎自带隐藏的绘制同步模式开关 `pc_draw_type`**（不是环境变量/注册表/INI，也不是显卡黑名单）：它在 `AppLocalDataLocation`（即 prefix 内 `.../AppData/Local/HuashijiePro/`）检测哨兵文件是否存在（**只看存在、从不读内容**）。模式 `1` = 每批次强制 `glFinish()`（最强同步、重性能开销），模式 `2` = 条件 `glMemoryBarrierByRegion(0x428)+glFlush()`，模式 `3` = 无条件 `glMemoryBarrier(0x428)+glFlush()`，默认 `0` = 按能力位走 masked dummy draw + `glMemoryBarrier*`。INI 里的 `glInfoForDictionary` **不是覆盖开关**（已反汇编证实只是读出来再写回 QSettings JSON），改它无效。

---

## 1. 当前 runner 与图形/窗口系统基线

### 1.1 Runner 精确版本与待更新状态

- **当前选中 runner**：Steam 内置 `Proton - Experimental`（AppID `1493710`），路径 `/home/<user>/.local/share/Steam/steamapps/common/Proton - Experimental`。
- `version` 文件内容：`1796831738 experimental-11.0-20261209-x86_64`。
- prefix `version` 文件为 `11.0-100`（major.minor 未跨大版本），因此正常启动时 Proton `upgrade_pfx` 跳过 prefix 升级；但 `appmanifest_1493710.acf` 显示：
  - `StateFlags="6"`（`FullyInstalled` + `Update Required`）
  - `buildid="27263902"`，`TargetBuildID="27566432"`（**有已下载待生效的更新**：`BytesToDownload="71152"`，已完成 prefetch）
  - `ScheduledAutoUpdate="1798146312"` = **`2026-12-25 05:05:12 CST`**
  - `AutoUpdateBehavior="0"`（默认自动更新）
- **【已证实】** `logs/content_log.txt:25365-25374` 记录 2026-12-23 05:05:12 `Update Required`，预下载 71,152 B 后 `Update delayed for 172800 secs`（48 小时 → **12-25 05:05:12 CST 自动生效**）。上次真实安装更新是 12-13 20:26（buildid `27263902`，但 Wine 版本字符串仍标 `20261209`）。审计时 Steam 未运行。
- 另外 Steam Linux Runtime 4.0（soldier，AppID `4183110`）会**独立**自动更新，当前 prefix 配置使用 SLR 4.0（`version` 记录如 `4.0.20261110`）。

### 1.2 是 X11/XWayland 还是 Wayland？**【已证实】winex11.drv + XWayland + GLX**

依据：
1. 宿主会话：`XDG_SESSION_TYPE=wayland`，GNOME Shell Wayland，rootless `/usr/bin/Xwayland :0` 提供 `DISPLAY=:0`。
2. Wine 驱动日志：`/home/<user>/Documents/Codex/2026-10-20/h/work/hsjpro-diagnosis/steam-17486625442055061504.log` 第 `178, 228, 230, 261, 405` 行均显示 `winex11.drv` 被加载；全日志及近期应用日志无 `winewayland.drv` 加载记录。
3. 默认配置：Proton `proton` 启动脚本未开启 `WAYLANDDRV` / 强制 `winewayland.drv`；Wine 在 `DISPLAY` 可用时默认选 `winex11.drv`（XWayland 下同样走 X11 协议）。
4. 渲染链路：`HsjGLView`（Compatibility Profile 4.6, DoubleBuffer, swapInterval 1）通过 `wglCreateContext`/`wglMakeCurrent`/`wglSwapBuffers` → `winex11.drv` GLX → 宿主 `libGL`（Mesa radeonsi）。`glRender` 日志明确打印 `AMD Radeon 780M (radeonsi)`，非 llvmpipe。

---

## 2. 任务 1：mscms 与 icuuc 兼容性深度核查

### 2.1 `mscms.dll`：当前 Proton 并未修复 `WcsCreateIccProfile`

- **【已证实】二进制对比**：
  - 当前共享 Proton：`/home/<user>/.local/share/Steam/steamapps/common/Proton - Experimental/files/lib/wine/x86_64-windows/mscms.dll`
    - sha256 `ddd8db00b3becaa5313e4266d16b49744444999c25fcc94810a378c993f08fb0`，大小 649,121 B。
  - 10 月诊断留存的原版：`/home/<user>/Documents/Codex/2026-10-20/h/work/hsjpro-diagnosis/original-mscms.dll`
    - sha256 `3793ea74…`，大小同为 649,121 B。
  - 二者逐字节 diff **仅 41 字节**，全部位于 PE 时间戳/校验和、`.buildid`、`.idata` 导入表 hint/name 变化区域；**`.text` 代码节 100% 一致**。
  - `WcsCreateIccProfile` 导出 RVA = `0x12e8`（文件偏移同 `0x12e8`），开头字节仍为 Wine `__wine_spec_unimplemented_stub` 桩序列（调用 `RaiseException` 抛出 Wine unimplemented exception，参数 `0x80000100…`，进程级致命），**不是返回 NULL 的安全回退，也没有生成有效 ICC profile**。
  - 导出表确认 `WcsCreateIccProfile` 存在（所以 `objdump -p` 能看到符号，但函数体是崩溃桩——**只看导出表存在与否会误判“已修复”**）。
- **【已证实】上游修复未进入当前 Proton**：
  - ValveSoftware/wine 上游提交 `6bf850b5815f3339ee306e8550aa2427f80e5849`（2026-06-12，`mscms: Replace stub for WcsCreateIccProfile`）把 stub 改为 C 函数，内部仅 `FIXME(...)` 后 `return NULL`。
  - 补丁全文已存 `work/agent-proton/wine-6bf850b.patch`；当前 `experimental-11.0-20261209` 二进制不含此修改（推测 Proton Experimental 11.0 分支冻结/滞后于该提交合并或尚未 pick，具体合并分支未逐 commit 追溯）。
- **【已证实】prefix 里的补丁 DLL 与 12 月 Wine 无 ABI/CRT 漂移**：
  - prefix `system32/mscms.dll`（`68c9e587…`，649,121 B）与 10 月原版 diff 共 **14 字节**：
    1. 文件偏移 `0x40` 处字符串 `"Wine builtin DLL"` → `"Local repair DLL"`（16 字节字符串区域内修改；这是 Wine loader 识别内建 PE 的魔数标记，改掉后 Wine 把它当普通 native PE 加载，因此需要 `mscms=n` 或直接 native override）。
    2. 文件偏移 `0x12e8` 起 3 字节改为 `31 c0 c3`（`xor eax,eax; ret`），使 `WcsCreateIccProfile` 干净地返回 `NULL`。
  - 导入表仅 `advapi32.dll`、`kernel32.dll`、`ntdll.dll`、`shlwapi.dll`、`ucrtbase.dll` 的标准导出函数（逐一核对在当前 Proton 中均可解析）；没有对应的 `x86_64-unix/mscms.so` 私有 Unix 桥接依赖，不调用 Wine 内部未导出符号。
  - 因为当前 Proton 原版 `mscms.dll` 的 `.text` 与 10 月原版完全相同，这个补丁 DLL 除了目标函数提前返回 NULL 外，其余代码与当前 Proton 自带 mscms **逐字节一致**。所谓“10 月 native DLL 与 12 月 Wine 内部 CRT/版本不匹配”的风险在此例中**经实证不存在**。
- **【已证实】为什么它不会被普通 prefix 升级覆盖、但降级会丢**：
  - Proton `proton` 脚本中 `upgrade_pfx`：当 prefix `version`（`11.0-100`）>= runner 版本时跳过；`copy_pfx` 对已存在的非符号链接普通文件默认跳过，故升级到 12-09 后补丁文件仍保留（哈希实测未变）。
  - 但若**降级** Proton（prefix version 高于 runner），Proton 会执行 `remove_tracked_files()` 删除 `tracked_files` 中记录的 `wintab32.dll`、`mscms.dll` 等普通文件——**给修复方向的一个重要提示：不要用同 prefix 直接降级 Proton，否则会洗掉补丁 DLL**。

**mscms 补充结论**：
- `mscms=n` + 补丁 `mscms.dll` 现在仍是**唯一让 `WcsCreateIccProfile` 安全返回 NULL 的机制**（另一路是等 Proton 吸收 `6bf850b5`，但该提交本身也只是返回 NULL，与当前补丁行为等价）。
- 唯一可挑的小瑕疵是 `WINEDLLOVERRIDES=mscms=n` 是**整个会话全局环境变量**，会影响从该快捷方式启动的所有子进程（画世界引擎内部如启动外部工具也会继承）。风险很低（其他 Windows 程序也只是拿到 NULL profile）。
- 可选整洁化（**非必要、未在运行中验证，不建议现在动**）：在 `HKCU\Software\Wine\AppDefaults\hsjpro.exe\DllOverrides` 设 `"mscms"="native"`，同时从启动项去掉 `mscms=n`。这样限定在 `hsjpro.exe` 生效。由于 prefix 补丁 DLL 的 `0x40` 魔数已改（Wine 不把它当内建），`native` override 即可加载它。**在没实测前保持现状最稳**。

### 2.2 `icuuc.dll`：20 个转发符号全部匹配，仍需保留

- **【已证实】** 依据 `/home/<user>/Documents/Codex/2026-10-20/h/outputs/huashijiepro-proton-fixes/scripts/build.sh` 与 `src/icuuc-forwarder.def` 的 20 个符号列表：
  - 程序目录 `icuuc.dll`（`3cbf90e9…`）的 `.edata` 导出全部 20 个符号，转发字符串形如 `icu.<Symbol>`（即转发给 `icu.dll` 的同名导出）。
  - 用 `objdump -p` 导出表与当前 Proton `files/lib/wine/x86_64-windows/icu.dll` 对比，**20/20 全部存在**（导出清单存 `work/agent-proton/icu_exports.txt`）。
  - 其中最容易出问题的数据/回调符号 `UCNV_FROM_U_CALLBACK_*` / `UCNV_TO_U_CALLBACK_*`（`SUBSTITUTION`、`SKIP`、`STOP`、`ESCAPE`、`REPLACE` 等回调地址常量）已在 `icu.dll` 的 `.text` 段内核实为真实函数代码（如 `0x61920`、`0x62240`），不是无效零页或绝对地址常量错位。
  - 当前 Proton `icu.dll` 内部继续转发/链接到 `icuuc68.dll` 的 `<symbol>_68`（ICU 68 ABI 与 10 月编译时一致，未发生 ICU 大版本跳变）。
  - `Qt6Core.dll` 导入表中确实引用这 20 个符号；Proton `x86_64-windows` 目录下没有自带 `icuuc.dll`。
- **长期运行影响**：它只是标准 PE export forwarder，无自有状态、无 hook、无额外内存分配，长时间运行无副作用。**保留**。

---

## 3. 任务 3：`WINE_SIMULATE_WRITECOPY=1` 的机制、断言根因与长期影响

### 3.1 它到底改了什么（源码 + 二进制证据）——**【已证实】**

- 字符串 `WINE_SIMULATE_WRITECOPY` 在当前 Proton 的 ELF 中**只出现在 `ntdll.so`**（`wineserver` 内没有），对应内部全局变量 `simulate_writecopy`。
- 在 ValveSoftware/wine `experimental_11.0`（HEAD `99e19772`）与 `bleeding-edge` 源码 `dlls/ntdll/unix/virtual.c`（本地副本 `work/agent-proton/exp11-virtual.c`）中：
  - `simulate_writecopy` 只在 `NtProtectVirtualMemory`（约源码 5893 行附近）被读取一次。
  - 执行顺序是：先真正调用 `set_vprot` / `mprotect` 把目标页改成调用者请求的新保护属性（真实内存页权限完全按请求生效）；随后检查 `old_prot` 是否为 `PAGE_WRITECOPY (0x08)` 或 `PAGE_EXECUTE_WRITECOPY (0x80)`：若是，则只在 Wine 记账结构 `pages_vprot` 中清除 `VPROT_COPIED` 标志，使得 `get_win32_prot()` 返回给调用者的 `*old_protection` 变成 `PAGE_READWRITE (0x04)` 或 `PAGE_EXECUTE_READWRITE (0x40)`。
- **它不做的事**（明确消除疑虑）：
  1. **不额外修改任何 `mprotect` 权限**——目标页新权限是正常生效的（例如调用者要把页改成只读 `0x02`，它照样变只读）。
  2. **不关闭 W^X、不让代码段永久可写、不改写匿名页/JIT 堆的权限语义**——它唯一改动的“记账偏差”是“本次调用返回的 old_protection 少报了一个 WRITECOPY 位”。
  3. 在 `pages_vprot` 里清掉 `VPROT_COPIED` 只影响这一页**下一次** `VirtualProtect` 返回的 `old_protection`；一旦页被改成普通 `READWRITE`/`READONLY`（非 WRITECOPY），该标志本来就不会再生效。副作用范围是“该静态镜像页在再次改保护前，若再次被 VirtualProtect，返回的旧保护码不再是 `0x08` 而是 `0x04`”。
  4. 进程级环境变量会被子进程继承（如果画世界 spawn 的子进程也跑 V8 或做 VirtualProtect 检查，同样被豁免 `old_protection` 检查——对兼容性反而是期望行为）。
- Wine `dlls/ntdll/loader.c`（本地 `work/agent-proton/exp11-loader.c`，约 2333 行）有内建 `simulate_writecopy` 默认开启的应用名单，但名单里没有 `hsjpro.exe` 也没有 Steam AppID `4071422257` 的路径匹配，所以必须靠环境变量传入。

### 3.2 为什么 `livicore.dll` 会触发断言（minidump 铁证）——**【已证实】**

- **断言位置**：程序目录 `livicore.dll`（内嵌 V8）：
  - RVA `0x9a53d0` 处函数调用 `VirtualProtect`（`0x9a53ee` 指令处，参数 `r8d=2` = `PAGE_READONLY`），随后 `cmp dword ptr [rsp+0x2c], 4`（期望 `old_protection == PAGE_READWRITE (0x04)`）；不等则走 CheckFail（`0x9a5439` 调用断言处理，返回点 `0x9a543e`）。
  - 相关字符串（PE 内实测偏移/RVA）：`"Check failed: %s."`、`"0x04 == old_protection"`、`"VirtualProtect(address, size, PAGE_READONLY, &old_protection)"`。
  - 包装函数 `0x9ca780`（`jmp 0x9a53d0`）传入页对齐地址（如 `0x1864f0000` 段内地址）、大小 `0x1000`——**这是 V8 在修改自身模块（`livicore.dll`，属于 `SEC_IMAGE` 内存映射映像）`.data` 页保护**。
- **Wine 为什么返回 `0x08`（WRITECOPY）而非 `0x04`**：Wine 在映射 Windows PE 映像（`SEC_IMAGE`）的 `.data` 可写节时使用写时复制语义（`VPROT_WRITECOPY` → Win32 `PAGE_WRITECOPY`），但没有像原生 NT 那样把私有 COW 页的 `old_protection` 转为 `PAGE_READWRITE`；真实 Windows 对映像私有 COW 页解除写保护时报告 `PAGE_READWRITE`，V8 按原生 NT 行为写了 `CHECK(old_protection == PAGE_READWRITE)`。
- **minidump 实证（不是理论推演）**：
  - 文件：`/home/<user>/画世界Pro-卡死救援-20261112-140121/HuashijiePro-AppData/dmp/20261020230516_app3.4.6_code463_eng_vc1_vn2026.10.19_build_20261019150522.dmp`（93,399 B，保留在原处未动）。
  - 异常线程 tid `388`，异常码 `0x80000003`（`STATUS_BREAKPOINT`）位于 `ntdll.dll+0x10e74`（`int3; ret`）。
  - 栈内存（栈 VA `0x300ee20` 附近）恢复出的返回地址链：`livicore+0x9a543e` → `livicore+0x9cfc0a`（函数 `0x9cf410..0x9cfcbf` 在 `0x9cfc05` `call 0x9ca780`）→ `livicore+0x26b898`，栈上同时存在断言字符串引用与 `livicore+0x9a8830` 指针。
  - 对应应用日志 `HuashijiePro/log/hsjpro_20261020.log:79-83`：崩溃发生在 `2026-10-20 23:05:16.876–23:05:17.580`（**启动后约 0.7 秒、画布尚未创建时**，该次启动 INI 为 `api=0`）。
  - 该 dump 生成于 10-20 深夜，**早于**后来加上的 `WINE_SIMULATE_WRITECOPY=1` 绕过方案，证明这个环境变量绕过的是**真实、可复现的启动致命崩溃**，不是无意义的遗留参数。

### 3.3 能否去掉或用更窄的替代？与“久用花屏”的关系

- **Windows 版本设置（`Version` / `winver`）无法避开断言**——**【已证实】** 断言是 `livicore.dll` 内 release 构建保留的 `CHECK`（不是 `DCHECK`），判断条件是 V8 固定要求的 `old_protection == 0x04`，而 Wine 对 `SEC_IMAGE` 可写节使用 `VPROT_WRITECOPY` 是**与 Windows 版本号无关的映像映射实现细节**。把 Wine `Version` 改成 win10/win7/win11 都不会让 Wine 映射器把该页报告为 `0x04`（除非专门加 `PAGE_WRITECOPY` 兼容开关）。
- **是否存在“只对 livicore.dll 设置”的 Wine 开关**：**【已证实】没有**。`WINE_SIMULATE_WRITECOPY` 是 ntdll 进程级布尔环境变量，Wine 没有按 DLL 作用域的参数。但由于它的内部副作用面积极窄（只影响显式 `VirtualProtect` 写保护转换时返回值里的 `WRITECOPY` 标志位），**“没有按 DLL 收窄的开关”在实际风险上几乎无差别**。
- **Wine 新版是否已原生修复**：**【已证实】** 检查 ValveSoftware/wine `experimental_11.0` HEAD（`99e19772`）与 `bleeding-edge` 最新源码，`simulate_writecopy` 逻辑依旧存在，`loader.c` 默认列表仍未包含画世界。换 Proton/GE 都不能去掉它（GE-Proton11-12 同样基于 Wine 11，行为一致）。
- **是否会导致久用软件渲染花屏/内存破坏**：**【推断：基本排除】** 机制上它既不放宽任何内存页的新权限，也不修改像素缓冲区、DIB section、共享内存或 GPU 映射页的内容；唯一“长期存在”的状态是被 `VirtualProtect` 过的那几页 `pages_vprot` 少了 `VPROT_COPIED` 记账位，而它绕过的恰恰是会 0.7 秒杀死进程的启动断言。**结论：保留 `WINE_SIMULATE_WRITECOPY=1`，不要移除。**

---

## 4. 数位板/输入架构与 XWinTab 审计（含主控补充架构问题）

### 4.1 架构问题 1：跑在 `winex11.drv`（XWayland）还是 `winewayland.drv`？

**【已证实】是 `winex11.drv`（X11 协议，经宿主 rootless XWayland `:0` 转到 GNOME Wayland）**，不是 `winewayland.drv`。依据见 §1.2：
- 应用日志多次加载 `winex11.drv`（`steam-17486625442055061504.log:178,228,230,261,405`），无 `winewayland.drv`。
- Proton 脚本默认不禁用 X11 驱动、不强制 `winewayland.drv`；宿主 `DISPLAY=:0` 存在时 Wine 默认选 `winex11.drv`。
- 直接后果：数位板在 XWayland 层面表现为 XInput 设备（`wintab-compare.log:50-59` 实测设备名 `xwayland-tablet stylus:14`，id `10`，`device_use=4`（`IsXExtensionPointer`/attached slave 类型）、2 个 class（ButtonClass + ValuatorClass，**没有 ProximityClass**）、6 条 axes（X `0..262143`、Y `0..262143`、pressure `0..65535`、tilt `-64..63` 等）），**Wayland 原生 `wl_tablet` 协议（proximity、tool serial、hardware id）在穿过 XWayland → X11 → Wine 时被压扁成了传统 XInput 语义**。

### 4.2 架构问题 2：换掉 `wintab32` 后，`winex11.drv` 内建 WinTab 桥接是否绕过？笔是否同时作为普通鼠标投递（双路并发）？

#### (a) 内建 WinTab 桥接路径（XWinTab 替换后**完全不再走**）——【已证实】

源码位置（均对应 commit `99e19772` / `experimental_11.0`，本地文件在 `work/agent-proton/`）：
1. 内建 `wintab32`：`dlls/wintab32/wintab32.c:111`、`:125` 调用
   `NtUserMessageCall(hwnd, NtUserWintabPacket, 0, 0, &packet, NtUserWintabDriverCall, FALSE)`。
2. `user32` 分派：`dlls/user32/message.c:4858-4859`（`valve-message.c`）：
   ```c
   case NtUserWintabDriverCall:
       return user_driver->pWintabProc( hwnd, msg, wparam, lparam, result_info );
   ```
3. 图形驱动实现：`dlls/winex11.drv/wintab.c:1541-1556` `X11DRV_WintabProc`：
   - `NtUserWintabAttach` → `tablet_attach_queue(hwnd)`（`:1018`）
   - `NtUserWintabInfo` → `get_tablet_info(...)`
   - `NtUserWintabInit` → `load_tablet_info(hwnd)`
   - `NtUserWintabPacket` → `*(WTPACKET *)buffer = gMsgPacket`（从 `winex11.drv` 全局静态包缓冲拷贝）
4. `tablet_attach_queue`（`wintab.c:1018-1116`）使用 **XInput 1（libXi）**：`pXListInputDevices`（`:1032`）、`pXOpenDevice`（`:1072`）、`DeviceMotionNotify`/`DeviceButtonPress`/`ProximityIn` 等宏生成 `event_list`（`:1085-1086` 段），调用 `X11DRV_register_event_handler(motion_type, motion_event, ...)`（`:1089-1103`，注册进 `winex11.drv` 的 XI1 扩展事件类型分发表，`event.c:269`）并 `pXSelectExtensionEvent(data->display, win, ...)`（`:1107`）挂在 `X11DRV_get_whole_window(owner)`（`:1027`）对应的 X11 窗口上。

**结论**：当 `system32/wintab32.dll` 被替换成官方 XWinTab（且注册表 `wintab32=native`）时，应用调用的是 XWinTab PE，**不会调用 `NtUserWintabDriverCall`**，因此 `user32` 的 `pWintabProc` → `winex11.drv` `X11DRV_WintabProc` → `tablet_attach_queue` 整条链**根本不会启动**，`winex11.drv` 不会为 WinTab 打开 `libXi` 设备或注册 XI1 回调（但 `winex11.drv` 进程级 `xinput2_init` 仍照常初始化）。XWinTab 自己通过 `XWinTabHelper.dll.so` 新建一条**独立的 libxcb 连接**，直接在 **root window** 上 select XI1 事件（`XWinTabHelper.c:239-243`），绕过了 Wine 的整个 wintab 驱动桥。

#### (b) 普通鼠标事件通路是否同时开启？——**【已证实】会双路并发，有代码与运行日志双重证据**

`winex11.drv` 并没有因为“窗口打开了 WinTab HCTX”而屏蔽鼠标消息（XWinTab 模式下 Wine 甚至不知道窗口开了 HCTX）。代码证据：
1. **窗口核心事件掩码**：`dlls/winex11.drv/window.c:578-582`：
   每个非 `WS_EX_TRANSPARENT` 窗口 `attr->event_mask` 都包含 `PointerMotionMask | ButtonPressMask | ButtonReleaseMask | EnterWindowMask`。
2. **核心鼠标事件处理函数无设备类型过滤**：
   - `X11DRV_ButtonPress`（`mouse.c:1593`）→ `send_mouse_input(...)`（`:1618`）
   - `X11DRV_ButtonRelease`（`mouse.c:1626`）→ `send_mouse_input(...)`（`:1644`）
   - `X11DRV_MotionNotify`（`mouse.c:1652`）→ `send_mouse_input(...)`（`:1673`）
   - `send_mouse_input`（`mouse.c:629-663`）构造 `input.type = INPUT_MOUSE`，调用 `NtUserSendHardwareInput(hwnd, SEND_HWMSG_NO_RAW, input, 0)` → 进入系统鼠标硬件输入流 → 窗口收到 `WM_MOUSEMOVE` / `WM_LBUTTONDOWN` / `WM_LBUTTONUP`（**无压感**）。核心 `XMotionEvent`/`XButtonEvent` 结构里没有设备来源 id 可供 Wine 过滤（且代码也未检查来源设备类型）。`MotionNotify` 里仅有 `is_old_motion_event(event->serial)` 去重（`:1664`）。
3. **XI2 `GenericEvent` 路径对非 Raw stylus 事件基本不投递**（`mouse.c:2004-2035` `X11DRV_GenericEvent`）：
   - 只处理 `XI_DeviceChanged`、`XI_RawMotion`、`XI_RawButtonPress/Release`（仅当 `xinput2_rawinput` 开启，`mouse.c:362-367`）、`XI_RawTouch*`。
   - 非 Raw 的 `XI_Motion` / `XI_ButtonPress` 落入 `default: TRACE("Unhandled event %#x\n", ...)`（`:2033`）——**`winex11.drv` 根本不处理普通 XI2 Motion/Button**。
   - `XI_RawMotion`（`mouse.c:1832`）在 `map_raw_event_coords` 里有 `if (event->deviceid != thread_data->xinput2_pointer) return FALSE;`（`mouse.c:1744`），即非 master pointer 的 raw 事件被过滤（若 XWayland 上报的 `deviceid` 为从设备 stylus id 则不进入鼠标移动；这也解释了为什么实测双路主要来自**核心指针仿真事件**而非 XI2 RawMotion）。
4. **XWayland 侧行为与运行日志实证**：
   - XWayland 把来自 Wayland compositor（Mutter）的数位板工具事件同时映射为：① XI2 从设备（`xwayland-tablet stylus:14`）事件；② **master pointer（虚拟核心鼠标）仿真事件**（核心 `MotionNotify`/`ButtonPress`/`ButtonRelease`），以保证不支持 XInput 的传统客户端能用笔移动光标和点击。由于 XWinTab 只 select 了从设备/XI1 扩展事件，并不阻止 X 服务器向窗口 core event_mask 发送核心鼠标事件，**第②路核心鼠标事件照样进入 `winex11.drv` 鼠标通路**。
   - **运行日志铁证**（prefix `HuashijiePro/log/hsjpro_20261211.log:5090-5148`）：
     同一时刻 `PressureTestPad` 同时收到：
     - `deviceName="wintab" deviceType="Stylus"`（压感笔 WinTab 流）
     - `deviceName=""core pointer"" deviceType="Mouse"(1) ... rawPressure=1 ... internalDeviceType="Stylus"`（核心鼠标流）
     - 关键细节：鼠标流的按下/移动事件（`eventType=2`/`5`）被应用标记为 `phase=ignored-compatibility`（说明**应用自己识别并尝试屏蔽了“兼容性鼠标事件”**），但紧随其后的**鼠标抬起事件（`eventType=3`，`button=0 buttons=0`）在 `:5098,5109,5122,...` 被标为 `phase=release`**，并未带 `ignored-compatibility` 标签！
   - **【推断】影响**：画世界在测试面板里已经有针对双路鼠标流的去重/过滤逻辑，主画布大概率也有类似兼容过滤（所以用户平时大部分时间是能正常画的）；但一旦时序错位、焦点切换或笔/鼠标模式判定抖动（例如 XWinTab 发出 `(0,0,0)` 包把光标/笔位置拉到左上角，而核心鼠标流的位置又是真实屏幕位置），两路流位置不一致就可能导致**落笔瞬移、误触发鼠标拖动画布/框选、触控异常感**。这是“看脸异常”的合理放大因素之一，但相比 4.4 的确定性句柄锁死，它是第二位机制。

### 4.3 为什么不直接切回 Wine 原生 `wintab32` 或切 `api=0`（Windows Ink）？

#### 原生 `wintab32` + `winex11.drv`（`api=1` 且不替换 DLL）——**当前 Qt 窗口结构下不可用**

- 当前 Proton 自带 `files/lib/wine/x86_64-windows/wintab32.dll`（113,413 B）与 `$DIAG/original-wintab32.dll` 相比仅差 34 字节 PE 元数据，**`.text` 100% 相同**，10 月以来的逻辑未变。
- `wintab.c:1027` `tablet_attach_queue` 开头：
  `Window win = X11DRV_get_whole_window(owner); if (!win || !xinput_handle) return FALSE;`
  对 Qt 用于打开 WinTab 上下文的消息窗口（`HWND_MESSAGE` 类型，Qt `QWindowsTabletSupport` 创建 message-only window 接收 `WT_PACKET`），`X11DRV_get_whole_window` 返回 `0`，直接 `return FALSE`。
- Wine 内建 `wintab32` 的 `WTOpenW` 对 attach 失败不返回硬错误（`exp11-wintab.c` / `wintab32` 代码），导致上层拿到 HCTX 但收不到/收不全 `WT_PACKET`；10 月诊断记录（`$DIAG/xwintab-repair-manifest.json`、`final-pressure-acceptance.json`）实测原生 wintab 在 message-only owner 上失败，换 XWinTab v0.5.0 后两个测试 owner 压感均达 `65502`，且用户在画布上确认压感正常。
- 在线核对 ValveSoftware/wine `wintab.c` 自 2026-10-01 后无修复 `HWND_MESSAGE` attach 的提交。**原生 WinTab 目前仍不能脱离 XWinTab 独立工作**（除非改 Wine/Proton 或给 Qt 换非 message-only 窗口，均不现实）。

#### `tabletInput/api=0`（Windows Ink）——**Proton 11 与现有 GE 下均不可行，保持 `api=1`**

- **【已证实】** 程序字符串顺序 `TabletInputManager` 为 `WindowsInk`、`WinTab`，`api=1` = WinTab（当前 `hsjpro.ini` 正是 `api=1`），`api=0` = Windows Ink。
- 对当前 Proton `user32.dll` / `win32u` 实测/反汇编：
  - `GetPointerPenInfo`、`GetPointerTouchInfo` 返回 `FALSE` 并 `SetLastError(0x78)` = `ERROR_CALL_NOT_IMPLEMENTED`。
  - `GetPointerInfo` 返回 `FALSE`，`SetLastError(0x57)` = `ERROR_INVALID_PARAMETER`。
  - `GetPointerDevices` 返回设备数 `0`。
  - `win32u` 内 `NtUserGetPointerInfoList` 是 FIXME 桩；`enable_mouse_in_pointer` 仅把鼠标模拟成 pointer（鼠标压力恒为无感）。
- 也检查了机器上两个 GE 版本（`GE-Proton11-12-x86_64`、`GE-Proton10-34`）的对应 DLL：同样只有 `GetPointerPenInfo` 等 stub，WinTab 实现也是同一套经典 `wintab.c` 逻辑。**因此换 GE-Proton 不能带来 Windows Ink 压感，也不能摆脱 WinTab 问题。**
- 10-20 那次带 dump 的崩溃日志中应用 `api=0` 启动仍发生 V8 断言崩溃（且当时同样没有正常 Windows Ink 压感路径）。**结论：保持 `api=1`（WinTab）。**

### 4.4 XWinTab v0.5.0 官方二进制审计（当前 prefix 安装的 `80d415cb…` 原版）

**版本事实**：上游 `Graham--M/XWinTab` HEAD == tag `v0.5.0`（commit `ce23c85b`，2026-04-28），此后**没有新 commit 或新 tag/release**。当天提交 `ed23b542`（`Allow the context to be closed and recreated`）已经在 `v0.5.0` 标签之内，但它只部分处理了 `id != -1` 的正常关闭路径，**没有修好 `id == -1` 的 dummy/无设备路径**。

当前 prefix 的 `wintab32.dll` 与 `$DIAG/xwintab-release/` 官方发布文件、`$DIAG/middle-pan/wintab32-before-pan.dll` 三者 sha256 完全相同（`80d415cb…`），`XWinTabHelper.dll.so`（`359a26ba…`）也是官方原版。以下 PE 地址均在 ImageBase `0x23d800000` 基础上给出 **RVA**（capstone + 字节核对），并与上游干净源码 `src/WinTab.c`、`src/XWinTabHelper.c` 对照一致。

#### (A) 最核心缺陷：`WTOpenW` / `WTClose` / `load_xwintab` 的 `handle` 与 `g_isLoaded` 锁死（解释“启动看脸”）

全局变量精确地址（RVA，均由 `[rip+disp]` 指令目标直接算出并复核）：
- `g_context` 基址 `0xe100`（`hwnd` 在 `0xe118`，**`handle` 在 `0xe120`**，`enabled` `0xe128`，`inProximity` `0xe12c`）
- `g_deviceInfo.id` = **`0xe0c0`**；`g_didInit` = **`0xe208`**；`g_isLoaded` = **`0xe20c`**；`lcMsgBase` = `0xe18c`（`LOGCONTEXTW` 内，`lcStatus` `0xe184`）。

1. **`load_xwintab`（RVA `0x1940`）**：入口 `0x1945` 读 `g_didInit`（`0xe208`）到 `eax`，`0x194b` 立即把 `g_isLoaded`（`0xe20c`）写成 `1`，`0x1955` 把 `g_deviceInfo.id`（`0xe0c0`）重置为 `-1`。若 `g_didInit==0`（`0x195f test eax,eax; je 0x19f0`）走首次加载分支（`0x19f7` 置 `g_didInit=1`、加载 helper 函数表）；后续进入则走 `0x1967` 起的重载/设备枚举分支。设备未识别到时 `id` 停在 `-1`，但 `g_isLoaded` 已是 `1`。
2. **`WTOpenW`（RVA `0x1fa0`）完整控制流**（指令地址均已核对）：
   - `0x1fd4` 检查 `g_isLoaded`（`0xe20c`）：若为 `0` 跳 `0x2230` 调 `load_xwintab`（`call 0x1940`）后回 `0x1fe2`。
   - `0x1fe2 xor r12d,r12d`；`0x1fe5 cmp qword ptr [0xe120], 0`（检查 `handle`），**非零跳 `0x2222` 直接返回 `r12=0`（NULL）**（`0x1fed jne 0x2222`）。
   - 检查 `pLContext`（`rbx`）非空、`lcInExtX`（`+0x88`）/`lcInExtY`（`+0x8c`）非零（否则同样返回 NULL）。
   - `0x2028 cmp dword ptr [0xe0c0], -1` 比较 `id == -1` 并设置标志位；`0x202f mov qword ptr [0xe120], 0x80` 把 `g_context.handle` **无条件写成 `128`**（后续 `0x203a..0x20ed` 全是 `mov` 拷贝 `LOGCONTEXTW` 字段，不改 EFLAGS，故 `0x20f3 je 0x2278` 用的正是 `0x2028` 的 `id==-1` 判断）。
   - **Dummy（无匹配设备 `id==-1`）路径**（`0x20f3 je 0x2278`）：`0x2278 mov r8d,0x80` → 跳 `0x21bd`，在 `hwnd`（`0xe118`）上 `PostMessageW`（IAT `0x10394` 已核）发送 `WT_CTXOPEN`（`lcMsgBase+1`）和 `lcMsgBase+4` 消息；随后 `0x2205 cmp id,-1; je 0x221b` 跳过临界区释放，在 `0x221b mov r12,[0xe120]` 后返回 **`HCTX = 128`（非 NULL）**。它**不分配环形队列（`0x2115` 被跳过）、不调 `BeginEvents`（`0x215d`）、不创建事件线程（`0x218a`）**。
     - **后果**：Qt `QWindowsTabletSupport` 看到非空 `HCTX=128` 就认为 WinTab 打开成功 → 画世界日志打印 `TabletInputManager ... success= true`。**所以历史日志里的 `success=true` 完全可能是 dummy 假上下文，不能据此判定启动时数位板真的初始化成功！**
   - **真实初始化路径的失败分支全部在 `handle=128` 之后，且都不清 `handle`**：
     - `queue_init`（`0x2115 call 0x8800`）失败（`0x2124 test rax,rax; je 0x223a`）：`0x223a` 把 `id=-1` 后跳 `0x2222` 返回 `r12=0`（`0x2121 mov r12,rax` 已把 `r12` 置成失败返回的 NULL），`handle` 保持 `128`。此时 `WTOpenW` 返回 NULL，Qt 不会调 `WTClose` 清理。
     - `BeginEvents` 回调（`0x215d call [0xe040]`）失败（`0x2165 je 0x22c0`）：`0x22c0` 清 `r12d=0`、置 `enabled=0`（`0xe128`）、`id=-1`、释放临界区并清理，返回 NULL，`handle` 仍为 `128`。
     - `CreateThread`（`0x218a` 调 `KERNEL32!CreateThread`）失败（`0x219d je 0x2288`）：`r12` 在 `0x2197` 已等于 `rax=0`，`0x2288` 清理后返回 NULL，`handle` 仍为 `128`。
     - 正常成功路径最终也在 `0x221b` 返回 `handle`（`128`）。
3. **`WTClose`（RVA `0x2300`）与锁死闭环**：
   - 若 `!ctx || handle != ctx` 直接返回 `FALSE`（所以 `WTClose(NULL)` 或 Qt 没拿到 HCTX 时根本清不了 `handle`）。
   - 正常 `id != -1` 路径：从 `0x233a jne 0x2390` 跳到 `0x2390` 块（停止/等待线程、释放队列、**在 `0x2412` 把 `handle=0`**）。
   - **Dummy（`id == -1`）路径**：`0x2330 cmp [0xe0c0], -1` 命中后 fall-through 到 `0x233c`（不跳 `0x2390`）：发送 `WT_CTXCLOSE`（`lcMsgBase+2`）、`0x2349 mov dword ptr [0xe20c], 0` 把 **`g_isLoaded=0`** 并返回 `TRUE`，但**跳过了 `0x2412` 的 `handle=0`**——`handle` 留在 `128`！
   - **闭环结果**：
     - 情况一（启动走到 dummy）：`handle=128` 已卡住；就算 Qt 之后调 `WTClose(128)`，`handle` 依然不清零。下次 `WTOpenW` 无论 `g_isLoaded` 是不是 0、重不重扫设备，走到 `0x1fe5` 都因 `handle!=0` 直接返回 NULL → **本进程后续永远开不出真上下文**。
     - 情况二（`queue_init`/`BeginEvents`/`CreateThread` 失败后）：`WTOpenW` 返回 NULL 但 `handle=128` 残留；Qt 不知道有 HCTX 不会调 `WTClose`，残留 `handle` 没有任何代码去清 → **同样直到进程退出才能恢复**。
   - 这就是“启动看脸（赶上 XWayland 设备枚举延迟或初始化竞争）→ 本进程内怎么切设置/重开画布都没压感 → 彻底杀掉进程重开又有概率好”的**确定性代码级根因**。（**【已证实】**锁死状态机本身；**【推断】**首次落入失败/dummy 的外部触发点是启动期设备就绪时序或过滤条件，具体分布比例需带日志复测确认。）

#### (B) `0,0,0` 假包与非 valuator 事件处理缺陷（解释跳点/光标瞬移）

源码 `XWinTabHelper.c:49-136` `handle_event`（与安装 ELF `CheckEvents` 反汇编一致）：
- 对非 `DeviceValuator` 事件（`:111-115`）把 `x, y, pressure, xTilt, yTilt` **全部清零**。
- 若 `device_id & 0x80`（`MoreEventsMask`）：在 `:130` 返回，等紧随的 `DeviceValuator` 事件在 `:84` 检查 `device_id` 与 `g_eventInfo.type` 匹配后填入 `valuators[0,1,2]`（X,Y,压力）及 tilt `[3],[4]` 再触发回调——**正常顺序下坐标是齐的**。
- **若 `0x80` 未设置**（某些设备/事件边界，例如 `DeviceButtonPress`/`DeviceMotionNotify` 顺序差异、单包到达）：在 `:134` **立即用全零坐标和零压感触发回调**。
- `WinTab.c` `on_event`（官方 PE RVA `0x1b80`）把该包缩放成 `pkX/pkY/pkNormalPressure`；当 `lcOptions & CXO_MESSAGES`（Qt 设 `CXO_MESSAGES|CXO_CSRMESSAGES = 0xc`）时投递 `WT_PACKET`（`msgBase + 0`）消息。
- 主控统计 `XWinTabLog.txt` 中有 **52 次 `(0,0,0)` 包，其中 46 次夹在笔压 > 0 的包中间** → 落笔过程中突然出现压感 0 且坐标在 `(0,0)` 的包，笔迹会瞬间往左上角拉或断笔。
- **日志出处澄清（重要诚实性说明）**：
  - `XWinTabLog.txt` 内含 `"HSJ pan: enabled by per-app registry"`，文件以 `wb` 覆盖模式写入；结合 `middle-pan/deployment.json`（10-21 21:38 侧键桥接实验构建 `5dbbbd7e…`，`"user cancelled; rolled back without saving test canvas"`，回滚 sha256 正是 `80d415cb…`）与当前官方二进制内无 `HSJ pan` 字符串，可确认这份日志是 **10-21 侧键实验那次运行留下的历史日志**（之后没再开 `XWINTAB_LOG=1`，当前启动项也未设）。
  - 不过已逐行 diff `pan-build/WinTab.c` 与干净 `src/WinTab.c`：差异**只涉及侧键 pan 桥接与 `WTPacketsGet`**，**不涉及 `on_event` / `packet_copy`**；`XWinTabHelper.c` 该逻辑也与官方 `XWinTabHelper.dll.so` 反汇编一致。因此 **`(0,0,0)` 缺陷机制同样存在于当前官方二进制中**，只是这 52 次计数属于历史实验运行的采样，不代表当前二进制每次启动都会产生同样次数。

#### (C) 线程与事件内存泄漏（长期运行相关，但不直接等同于 tcache 指针写坏）

1. **`xcb_event` 内存泄漏**（`XWinTabHelper.c:148-155`）：
   - `while ((xcb_event = xcb_poll_for_event(...)))` 循环里，无论走 `response_type < xiEventBase` 的 `continue` 分支，还是正常处理完事件的路径，**都没有 `free(xcb_event)`**。
   - 已在安装的 `XWinTabHelper.dll.so` 反汇编核实：`CheckEvents` 函数体（`0x13c30..0x13f6b`）内**没有任何 `call free@plt`**（虽然 ELF 其他函数导入了 `free`）。
   - 它在 **root window** 上 select 事件（`:239-243`），因此屏幕上所有笔事件（包括不属于目标窗口/不匹配 valuator 的事件）都会进队列并泄漏。libxcb 每个通用事件分配 32 字节或更大缓冲，加上 glibc chunk header/对齐开销，粗估每事件约 48 字节或更多：重度画几小时、上万次事件可累积数十 MB 的匿名堆增长与碎片化。**这会推高 RSS、增加内存管理压力，但泄漏本身不写坏已有指针**（属慢性负担，非 tcache unaligned 的直接原因）。
   - 次要错误路径泄漏：`:188-190` 的 `error`、`:387` 的 `xcb_err` 也未释放（量级很小）。
2. **`thread_func` 遇 XCB 错误永久退出**（`WinTab.c:444-449`）：事件读取循环一旦 `xcb_wait_for_event` 返回错误即 `break` 退出线程，但 `handle` 仍为 `128`、没有通知上层上下文失效——进程表面正常、数位板却从此“死寂”，且 `WTOpenW` 因 `handle!=0` 拒绝重开。
3. **设备过滤条件苛刻**（`XWinTabHelper.c:276-334`）：
   - 要求 `device_use` ∈ {2,3,4}；名字匹配 `match_token` `"stylus"` / `"pen"`（允许空格、`:` 分隔或精确等于环境变量 `XWINTAB_DEVICE`）。
   - 要求 `num_buttons > 0`（**直接拒绝无按键笔**！若用户换无侧键笔或某些 XWayland 设备按钮 class 显示 0 键，会被过滤掉落入 dummy）和 `axes_len >= 3`；假设 axes `0,1,2` 依次为 X、Y、压力（`axes_len > 4` 时取 tilt）。若 Mutter/XWayland 某次枚举顺序变化导致 axes 0..2 不是 X/Y/压感，压感就会错乱（**【未验证】**当前 Mutter 节点 dump `wintab-compare.log:50-59` 显示 axes 0..2 确为 X/Y/pressure，属当前成立、驱动变化敏感的假设）。
4. **不做系统光标吸附（与主控线索 2 完全吻合）**：对安装 `XWinTabHelper.dll.so` 做动态符号表检查，**没有任何 `xcb_warp_pointer` / `XWarpPointer` / `XMove` 导入**（只有 `free` 等其他符号）。而 Qt 的 WinTab `MouseMode`/`PenMode` 判定逻辑依赖驱动在 proximity/落笔时把系统光标位置同步吸附到笔尖坐标（内建 `wintab.c` / Windows 驱动行为）。XWinTab 既不移动系统光标，又会发 `(0,0,0)` 包，二者叠加很容易让 Qt 或应用的 `MouseMode` 状态机在启动/落笔边界误判为鼠标模式或产生偏移光标位置。

#### (D) 澄清两个“不影响本应用”的上游问题（避免误修或误判风险）

1. **`input_itr` 迭代器错位——这是此前分析中的误报，正式撤回**：
   - 重新核对 `XWinTabHelper.c:350` 与 `:360`：`:350` 先执行 `dev = dev_itr.data`，`:360` 才推进 `dev_itr`；而 `check_device` 按值接收迭代器副本，`:365` 的 `class_count = dev->num_class_info` 用的就是当前旧 `dev` 的 class 数。外层 `input_itr` 步进正常，不存在错位跳设备。
2. **导出序号偏移与 `WTPacketsPeek` 崩溃桩——上游确实存在，但画世界的 Qt 路径根本不会触达**：
   - 官方 PE 导出序号为 **1..11**（`WTClose`=1, `WTEnable`=2, `WTGetW`=3, `WTInfoW`=4, `WTOpenW`=5, `WTOverlap`=6, `WTPacketsGet`=7, `WTPacketsPeek`=8, `WTQueueSizeGet`=9, `WTQueueSizeSet`=10, `err_dlg`=11），只有 10 个标准 WinTab 函数，`WTPacketsPeek`  ordinal 与真实 Wintab 规范错位。
   - 官方 `WTPacketsPeek`（RVA `0x2a50`）在 `0x2ac2 xor ebx,ebx` 后于 `0x2ac8 mov rdx,[rbx+8]` 解引用地址 `0x8`（且无空指针目标保护），若被调用会立即崩溃。
   - **但已核实全安装目录只有 `plugins/platforms/qwindows.dll` 引用 `wintab32`**；在 `qwindows.dll` 函数 `0x7f6e0..0x7fa7a` 中，它用 `GetProcAddress` **按名字字符串**（不是按序号）解析 `WTOpenW, WTClose, WTInfoW, WTEnable, WTOverlap, WTPacketsGet, WTGetW(可选), WTQueueSizeGet, WTQueueSizeSet`（`0x7fa19–0x7fa4c` 校验除 `WTGetW` 外全部非空）。`WTPacketsPeek` 字符串在整个安装目录出现次数为 **0**。
   - 所以这两个问题**对当前画世界 Pro 不是风险点**，不需要为此优先改序号或补 Peek（做了也无害，但优先级最低）。

#### (E) Y 轴映射说明（避免盲目改符号）

- `scale_axis`（PE `0x13e0`）在输入/输出量程同号与异号时分支不同；`on_event`（`0x1cfb–0x1d22`）传入 `in = lcInExtY - ev->y`。Qt 在 `qwindows.dll`（`0x7f157–0x7f15c`）把 `lcOutExtY` 设为 `-lcInExtY`（负值）、`lcOutOrgX=lcOutOrgY=0`、而 `lcOutExtX = lcInExtX`。异号分支两次取负相消，得到 **`pkY = lcOutOrgY + ev->y`，落在 `[0, +abs(lcOutExtY)]`**（日志实证 `event y 87850` → `packet y 87850`）。
- Qt `translateTabletPacketEvent`（`0x7fc80..0x80c1d`，包步长 `0x2c`=44 B，`pkX` 在 `[r15+0xc]`、`pkY` 在 `[r15+0x10]`）用屏幕矩形和区间端点做映射。由于用户平时绝大多数时间能正常作画，**说明常用坐标映射是成立的**；区间符号方向的极端情况（如 `r13` 区间端点结构精确类型未 100% 锁定）只列为**【未验证】假设**，**不建议去 patch Y 符号**。若用户报告的是坐标上下颠倒/固定偏移而非“有时完全没压感/乱跳”，再用一次 5 分钟画布四角点按测试确认即可。

### 4.5 `XWinTabHelper.dll.so` ELF 依赖、Steam Runtime 容器与 glibc/malloc 混用评估

**【已证实】“混用宿主 libX11 / 跨 glibc 堆 free 导致 tcache unaligned”的假设不成立**：
- `XWinTabHelper.dll.so` 是 `winegcc` 编译的 ELF，ELF `DT_NEEDED` 仅有：
  - `libxcb.so.1`、`libxcb-xinput.so.0`、`libc.so.6`
  - **没有 `libX11.so`、没有 `libXi.so`**（它纯用 XCB/XCB-XInput 协议，不碰 Xlib 的线程锁/缓冲区）。
- 最高符号版本需求仅 `GLIBC_2.4`，带 `DT_FLAGS` 的 `SYMBOLIC`，无 `RPATH`/`RUNPATH`；由 Wine loader 通过 `dlopen` 在 Proton 进程内加载。
- Proton 在 Steam Linux Runtime 4.0（soldier）单一容器里运行，容器内只有一套 glibc；Proton 目录也不捆绑私有 `libxcb`/`libX11`。因此它链接的就是容器内同一份 glibc/libxcb，**不存在跨 glibc/malloc 分配器的问题**。
- 跨 PE/ELF 边界内存管理：XWinTab PE 侧（`wintab32.dll`）用自己的 Windows `malloc` 管理环形队列，`XWinTabHelper` 回调把 `EventInfo` **按值传递**（结构体值拷贝）给 PE 侧，不存在“ELF 在容器 glibc malloc 分配、PE 用 Wine `ucrtbase` free 释放”或反向跨堆 free 的路径。
- 唯一 ELF 内真实存在的内存问题是 4.4(C) 的 **`xcb_event` 只分配不释放（泄漏）**，以及 XCB 连接断开/出错时缺少健壮恢复。

### 4.6 `tcache_thread_shutdown(): unaligned tcache chunk detected` 崩溃溯源

- **任务指定日志核查**：`/home/<user>/Documents/Codex/2026-10-20/h/work/hsjpro-diagnosis/steam-17486625442055061504.log` 共 624 行，**里面没有 `tcache` 字样**。这是一段健康会话日志：`winex11.drv` 正常加载（`:178,228,230,261,405`），native `wintab32` 与 `XWinTabHelper.dll.so` 正常加载，未发生进程崩溃。
- **真正命中 `tcache` 的位置**：`~/.local/share/Steam/logs/console-linux.txt`：
  - `:45358` — `[2026-11-15 21:07:38] tcache_thread_shutdown(): unaligned tcache chunk detected`
  - `:45925` — `[2026-11-16 21:33:44] tcache_thread_shutdown(): unaligned tcache chunk detected`
- **上下文（前后 100 行与跨日志交叉比对）**：
  - 两次都发生在用户**几秒内连续快速重启画世界**的时间窗：
    - 11-15 应用日志 `hsjpro_20261115.log` 启动时间密集出现 `21:06:27`、`21:07:37`、`21:07:45`、`21:08:00`（崩溃时间点 `21:07:38` 正好夹在 `21:07:37` 启动后 1 秒、`21:07:45` 重启前 7 秒之间）。
    - 11-16 在 `21:33:42`、`21:33:51`、`21:34:02` 连续启动（崩溃时间点 `21:33:44` 在 `21:33:42` 启动后 2 秒）；这几次应用自身日志都写了 `success=true`（再次印证 `success=true` 可能伴随 dummy HCTX，或进程起来后在非画布阶段/退出阶段崩掉）。
  - 同一秒 Steam 控制台日志打印 `minidumps folder is set to /tmp/dumps` 以及 `gameoverlayui` 的 breakpad 异常处理安装（pid/tid `550545` 与 `1933008`）；约 1 秒后 Steam 打印 `Game Recording - game stopped` 并针对 gameid `17486625442055061504` 批量 `Removing process ...`。
- **这条报错的真实含义**（glibc 分配器语义）：`tcache_thread_shutdown` 在某个线程退出遍历 per-thread tcache 链表释放 chunk 时，发现链表节点的 `next` 指针不满足 16 字节对齐。**触发它的时刻几乎总是线程退出清理时刻，而不是堆被破坏的时刻**——说明在更早之前已经发生了堆元数据覆盖（如越界写、use-after-free 后二次写、double free 写回 tcache `next` 指针，或异步信号/多线程未加锁写堆）。
- **诚实边界（【未验证】归因）**：
  - Steam 合并控制台日志的这行**没有打印进程名或 tid**，无法从原文断定崩溃线程属于 `hsjpro.exe`、`gameoverlayui` 还是 `steamwebhelper`/游戏录制相关进程。
  - 事后检查 `/tmp/dumps` 与应用 `AppData/Local/HuashijiePro/dmp/` 当前均无对应 `.dmp`；Steam 的 `assert_*.dmp` 也已清理/上传。因此**无法恢复崩溃线程调用栈**，这里明确标注“无崩溃栈可复原”。
  - **【推断】综合判断**：它与“快速连续强杀/重启 + Steam Overlay 注入与 `gameoverlayui` 反复拉起回收”的时序高度重合（两次都精确落在这个模式里），而 XWinTab 的慢性泄漏与 Wine/XWayland 多线程退出竞争也可能是堆压力背景因素之一。这也解释了为什么它**与数位板启动看脸相关（同一轮反复重启）**，但与“画了几小时画布花屏”不是同一个机制。

### 4.7 Steam Overlay（`AllowOverlay=1`）评估——建议优先 A/B 关闭

- **【已证实】现状**：快捷方式 `AllowOverlay=1`；日志确认 `gameoverlayrenderer.so` 注入及 `gameoverlayui` 多次快速启动/reap。
- **【已证实】hook 机制（对 `gameoverlayrenderer.so` 符号/strings 检查）**：
  - `LD_PRELOAD` 注入，hook **`glXSwapBuffers`、`glXMakeCurrent`、`glXCreateContext`、`XNextEvent`、`XQueryPointer`**，二进制内含字符串 `"GLX window tracking overflow!"`。
  - 画布 `HsjGLView` 的 `wglSwapBuffers` 经 `winex11.drv` 最终调用宿主的 **`glXSwapBuffers`** → **每一帧画布交换都经过 Steam Overlay 的 hook**（Overlay 会跟踪 GLX window/context、在帧边界做截图/录制/FPS 统计/OpenGL 状态保存恢复）。
  - 对 X11 输入：`XNextEvent` hook 作用于 `winex11.drv` 的 X11 事件循环（影响核心鼠标事件流），但**不直接拦截 XWinTab 的独立 `libxcb` 连接**（XWinTab 用 `xcb_poll_for_event`，不走 libX11 `XNextEvent`）。
  - `SteamNoOverlayUIDrawing=1` 这类环境变量**只是不画 UI，仍然注入 `gameoverlayrenderer.so` 并 hook GL/X11**；只有 `AllowOverlay=0`（快捷方式属性里取消勾选“在游戏中启用 Steam 叠加界面”）才真正不注入。
- **【推断】为什么它是低风险高收益项**：
  1. 它与已知的 `swap-failed`（drawable/hdc 句柄状态异常，`error=6`）在机制上直接相关：Overlay 在 `glXMakeCurrent`/`glXSwapBuffers` 前后插入自己的上下文切换与 FBO/纹理操作，在多线程频繁交接同一个 `hglrc` 的应用上可能留下 context/drawable 状态扰动（**【推断】未证实因果，适合 A/B**）。
  2. 它与两次 `tcache_thread_shutdown` 时同秒的 `gameoverlayui` 创建/回收高度相关。
  3. 关闭它**不动任何数位板补丁、不改内存权限、不影响压感链路**，用户代价只是画世界内不能用 Shift+Tab Steam 界面（画布软件本身功能完全不受影响）。
  - **优先级：P1 第一个行为类 A/B 实验**（在锁好 Proton runner 基线之后单独做，每次只改一个变量）。

---

## 5. 渲染后端与“久用花屏”专项审计

### 5.1 渲染链路与 `swap-failed` 日志证据

- **【已证实】** 画世界是 Qt6 Widgets + QML UI（`FluentUI` 的 `FluWindow_QMLTYPE_44`）+ 自研画布引擎（`hsjpro_engine.dll`、`livicore.dll`），画布控件 `HsjGLView` 使用 Qt `QOpenGLWidget`/原生 `wgl`（日志上下文 Compatibility Profile 4.6、DoubleBuffer、`swapInterval 1`）。
- `INI` 中 `glRender` = `AMD Radeon 780M (radeonsi, phoenix, LLVM 20.1.2, DRM 3.64, 7.0.0-44-generic)`，Mesa `25.2.8-0ubuntu0.24.04.5` → 走 **Wine OpenGL（GLX）直通宿主 radeonsi**，**不经过 WineD3D / DXVK / Vulkan**。
- 应用日志中的 GL 上下文与交换统计：
  - **12-11 日志**：`make-current-new` 20、`make-current-reused` 128、`swap-before` 138、`success=false` 0（当次未记录 swap 失败）。
  - **11-16 日志**：`make-current-new` 22、`make-current-reused` 300、`swap-before` 324、**`swap-failed` 1**。
  - 多次看到**同一个 `hglrc` 在不同 tid 之间交替执行 `wglMakeCurrent`**（日志只打印 make-current 前后，未打印配对 `wglMakeCurrent(NULL)` 释放点——严谨表述为“跨线程切换交接频繁”，**不能据此断言同一时刻两个线程并发持有同一 GL context**）。
- **真实长跑异常原文**：`hsjpro_20261116.log:56776`：
  ```
  2026/11/16 21:53:17.796[Info][648]:[HSJ_GL_GEOMETRY v3] swap-failed hwnd= 0x30130 error= 6
  ```
  - `error=6` = Win32 `ERROR_INVALID_HANDLE`。
  - `hwnd=0x30130` 是 `DrawWindow`（`Draw_QMLTYPE_1125` 窗口），于 `21:34:05` 创建，到这里已运行约 **36 分钟**，当时尺寸最大化 `2048x1240`。
  - 触发场景是在 `handlePickColorUntilRenderedWithoutBrushCursorOnUIThread`（按住 Alt + 笔吸色路径，渲染/调用线程 tid `648`）执行中，介于日志 `pick color init true true true` 与约 0.76 秒后的 `stylus release` 之间。应用随后没有崩溃退出，但这是**一次确凿的画布 GL swap/drawable 句柄异常**，与“用着用着出现显示异常/花屏”的时间尺度与窗口对象吻合。
- **“软件渲染花屏”的含义澄清**：
  - 当前 `glRender` 明确是 radeonsi 硬件 GL，**不是 llvmpipe**。因此用户的“软件渲染会花屏”应理解为**画世界内部画笔/画布软件算法或渲染合成阶段画出来花屏/错色/残影**（区别于 UI 控件装饰），而非 Mesa `LIBGL_ALWAYS_SOFTWARE` 的 llvmpipe 软件光栅化。
  - 它可能对应：① GPU 绘制管线的资源/屏障/同步竞争（引擎专门内置了 `pc_draw_type`、`drawCallUseGlFinish`、`loadStore`、`supportMemoryBarrier` 等开关，正说明开发者在这类问题上踩过坑）；② Qt QML UI 场景图或 `HsjGLView` 合成/交换异常；③ Steam Overlay hook 干扰；④ Mesa glthread 命令重排。下面逐项给出证据边界。

### 5.2 Mesa glthread（重点：`MESA_GLTHREAD=0` 实测无效！）

#### 适用性机制：Wine GLX 同样受 Mesa glthread 影响

Wine 的 `opengl32` 通过 `winex11.drv` 在**同一个 Linux 进程内直接调用宿主 `libGL.so.1`**。Mesa 的 `libGL` 默认 glthread（`mesa_glthread`）是在 `libGL` 入口拦截命令、塞进异步 `gl0` 线程执行（部分同步命令/交换再强制 flush/wait）。因此无论是原生 Linux GL 程序还是 Wine 的 GLX 路径，**都会进入 Mesa `libGL` 的 glthread 分发层**（这点与 DXVK/Vulkan 不同，OpenGL 直接命中）。

#### 【已证实】本机独立实测结果（脚本 `work/agent-proton/test_glthread.py`）

测试方法：纯 Python `ctypes` 调系统 `libX11`/`libGL`（完整声明 `argtypes`/`restype`），`glXChooseFBConfig`（含 `GLX_PBUFFER_BIT`）+ `glXCreatePbuffer`（64×64）+ `glXCreateNewContext`（`GLX_RGBA_TYPE`），make current 后执行 20 次 `glClear`+`glFinish`，读取 `/proc/self/task/*/comm` 判断 `gl0` 线程是否存在。**与画世界无关的独立进程，不触碰 Steam/prefix**。
（透明说明：测试脚本调试过程中曾修过两处脚本自身的 ctypes 问题——早期漏设 `argtypes` 导致指针截断段错误，以及首次传 `GLXFBConfig**` 数组而非首元素 `GLXFBConfig*` 触发 `GLXBadFBConfig`；修正后下表所有行均干净退出 `exit code 0`。）

测试环境：`DISPLAY=:0`（XWayland），`GL_RENDERER = AMD Radeon 780M Graphics (radeonsi, phoenix, LLVM 20.1.2, DRM 3.64, 7.0.0-44-generic)`，GL 版本 `4.6 (Compatibility Profile) Mesa 25.2.8-0ubuntu0.24.04.5`：

| 环境变量设置 | stderr 输出 | 是否出现 glthread 分发线程（进程名 `python3:gl0`） | 结论 |
|---|---|---|---|
| **不设置（默认）** | 无 | **有（glthread 默认开启）** | 当前画世界默认即跑在 glthread ON 下 |
| `MESA_GLTHREAD=0`（大写） | 无 | **有（完全无效！）** | **大写变量名被 Mesa 忽略** |
| `MESA_GLTHREAD=1`（大写） | 无 | 有 | — |
| `MESA_GLTHREAD=false`（大写名） | 无 | **有（完全无效！）** | 大写名不解析 |
| **`mesa_glthread=false`（全小写）** | `ATTENTION: default value of option mesa_glthread overridden by environment.` | **没有（确认关闭！）** | **唯一实测生效的关闭写法**（其余 radeonsi 辅助线程 `cs0`、`disk$0`、`sh0`、`sh_opt0`、`traceq0`、`gdrv0` 仍在） |
| `mesa_glthread=true`（全小写） | 无 | 有 | — |

- **为什么 `hsjpro.exe` 默认没被禁用**：`/usr/share/drirc.d/00-mesa-defaults.conf` 里 Mesa 默认配置只对具名游戏/应用黑名单关闭 glthread，检索后**没有任何条目匹配 `hsjpro.exe` 或画世界**，所以用户机器上画世界一直开着 glthread。
- **对 `MESA_GLTHREAD` 的明确结论**：
  1. 网上流传的 `MESA_GLTHREAD=0` **在本机 Mesa 25.2.8 上是无效的安慰剂**，绝对不能把它加进启动项后宣称“测过了 glthread 开关没效果”！必须用 **`mesa_glthread=false`**（小写 `mesa_glthread`，值 `false`；Mesa 选项解析器按 `drirc` 布尔字符串 `true/false/yes/no/0/1` 解析，建议用 `false` 确保无歧义）。
  2. 预期收益：消除异步 `gl0` 分发队列与调用线程之间在 `glXSwapBuffers`、`glFinish`、多线程上下文切换（`make-current-reused` 频繁）时的时序错位，降低异步命令乱序执行到错误上下文/FBO 的风险。
  3. 副作用：失去驱动 GL 命令的 CPU 并行分发，可能略微改变 CPU 占用或极端高 draw-call 场景的帧率；仅影响 OpenGL 不影响其他东西；对其他 radeonsi shader/compiler 工作线程无影响；**完全可逆（删掉环境变量即恢复默认）**。
  4. **【未验证】**能否直接治好画世界久用花屏尚未做画世界 A/B（遵守不启动正式界面的约束），属于**机制明确、低风险、强烈建议优先单变量测试**的项。

#### Mesa 上游 issue 证据（JSON 已存 `work/agent-proton/mesa-issue-*.json` 等）

- **#8026（open，`mesa_glthread` breaks wine tests）**：Mesa 把 glthread 默认打开后，Wine 的 `d3d`/`ddraw` 测试出现**渲染颜色错误（wrong rendered colors）**——直接证明 glthread 可以在 Wine 场景下造成**真实的像素/画面输出错误**，而不仅仅是崩溃或性能问题。
- **#11558（open，`glXSwapBuffers` deadlock under `XLockDisplay`）**：报告 `XLockDisplay()` 持锁期间调用 `glXSwapBuffers` 在 glthread 开启时死锁，报告者明确点名影响 **radeonsi**（以及 Iris、Zink）。对本例的意义：Wine `winex11.drv` 的 X11/GLX 锁与 glthread 交换路径存在已知交互缺陷模式（本例未观察到死锁卡死，但说明 glthread 与 GLX/X11 锁边界确实脆弱）。
- **#17270（closed）**：glthread 下 `glGetIntegerv(GL_MATRIX_MODE)` 在首次调用 `glMatrixMode` 前返回 `0`（状态同步错误），属于 **OpenGL Compatibility Profile 状态错误**。画世界用的正是 **GL 4.6 Compatibility Profile**（二进制中标记 `DeprecatedFunctions`），存在使用兼容配置旧式矩阵/固定管线状态的可能，进一步支持“glthread 兼容配置状态同步在 radeonsi 上并非零风险”的判断。

### 5.3 `pc_draw_type`、`drawCallUseGlFinish`、`loadStore` 与 INI `glInfoForDictionary`（反汇编精确定位）

以下全部来自对 `hsjpro_engine.dll`（`pc_draw_type` 等全局所在）与 `hsjpro.exe`（QSettings 读取所在）的静态反汇编与导入表交叉引用分析（只读，未改程序文件）：

#### (A) `pc_draw_type` —— 文件存在性哨兵开关（**不是环境变量/注册表/INI/显卡名单**）

- 全局 int 变量 RVA = **`0x34d190c`**。唯一写入函数为 **`PaintEngine::recordOpenglDeviceInfo`**（RVA `0x682e0..0x68ed5`），每次画布启动打印 `pc_draw_type` 日志的地方就是它。
- 判定流程（`0x68a9b..0x68d4f`）：
  - 先调用辅助函数 `sub_17da70`（RVA `0x17da70`）得到目录路径：若全局缓存 `QString`（RVA `0x34d1058`）为空，赋值为 `QStandardPaths::writableLocation(9)`（枚举 9 = `AppLocalDataLocation`），然后执行 `QDir(cache).mkpath(cache)` 确保目录存在并返回该目录字符串（已用 `?isEmpty@QString@@`、`?writableLocation@QStandardPaths@@`、`??0QDir@@`、`?mkpath@QDir@@` 导入符号逐一核对）。在 Wine prefix 中该目录就是：
    `C:\users\steamuser\AppData\Local\HuashijiePro\`
    （Linux 路径 `/home/<user>/.local/share/Steam/steamapps/compatdata/4071422257/pfx/drive_c/users/steamuser/AppData/Local/HuashijiePro/`，目录已真实存在且里面有 `log`、`drafts`、`config` 等目录）。
  - 在该目录下用 `QDir::absoluteFilePath` 拼出以下 ASCII 文件名（字符串常量位于 `0xce1498` 等 RVA），调用 **`QFile::exists` 只判断文件是否存在（从不打开、从不读取内容）**，优先级 **1 > 2 > 3**，都不存在则为 **0**：
    - 存在 `pc_draw_type_1` **或** `pc_draw_type_1.txt` → `pc_draw_type = 1`（`0x68b79` 写 `1`）
    - 否则存在 `pc_draw_type_2` **或** `pc_draw_type_2.txt` → `pc_draw_type = 2`（`0x68c61` 写 `2`）
    - 否则存在 `pc_draw_type_3` **或** `pc_draw_type_3.txt` → `pc_draw_type = 3`（`0x68d4f` 写 `3`）
    - 否则 → `0`
- 当前 prefix 中没有任何 `pc_draw_type_*` 文件（全盘查找也未找到），所以每次打印 `pc_draw_type=0`。
- **绘制循环里 4 个模式的实际行为**（绘制循环读取全局处 RVA `0x454934` 附近反汇编）：
  - **模式 `1`**（`0x45495b`）：每批次调用 **`glFinish()`** —— 强制 CPU 等 GPU 把已提交命令全部执行完（最严格的同步，能彻底消除任何 draw-call 间异步执行/读写竞争，代价是管线排空、帧率/功耗开销明显）。
  - **模式 `2`**：若条件函数 `sub_46c4a0` 返回真，调用 **`glMemoryBarrierByRegion(0x428)` + `glFlush()`**（带 region 版本，开销比全 barrier 小）。
  - **模式 `3`**：无条件调用 **`glMemoryBarrier(0x428)` + `glFlush()`**。掩码 `0x428` = `GL_FRAMEBUFFER_BARRIER_BIT (0x400) | GL_SHADER_IMAGE_ACCESS_BARRIER_BIT (0x20) | GL_TEXTURE_FETCH_BARRIER_BIT (0x08)`（精确覆盖 FBO 渲染结果、shader image load/store、纹理采样三类可见性屏障）。
  - **模式 `0`（当前）**：走能力位/`loadStore` 门控的分支，包含 `glColorMask(0,0,0,0)` 屏蔽颜色的 dummy draw + `glMemoryBarrier*` 系列路径（**注意：默认 `0` 并不是完全不做任何同步**，只是不走强制 `glFinish` / 强制全量 `0x428` barrier 的保守路径）。
- **价值评估**：引擎作者内置这 4 档模式，明显就是为了现场诊断/规避不同 GPU 驱动上的异步绘制竞争或 image load/store 一致性 bug。**【推断】**如果用户的“花屏”源于 radeonsi 上自研引擎 draw 之间资源同步不足，模式 `1`（`glFinish`）或模式 `3`（强制 `0x428` barrier+`glFlush`）应该有直接改善；如果是 Mesa glthread 或 Steam Overlay 层面在 context/swap 阶段出错，单靠 `pc_draw_type` 可能无效或只部分减轻。
- **建议定位**：作为 **P2/P3 阶段的单变量诊断杠杆**（放在 P1 的 Overlay 关闭、`mesa_glthread=false` 之后测试，避免多变量混淆）。空文件即可生效（内容不读）；切换后需重开画布（稳妥起见重启应用）以重新执行 `recordOpenglDeviceInfo`；删掉哨兵文件即可回退 `0`。

#### (B) `drawCallUseGlFinish` 与 `loadStore` —— 纯能力位计算，**不能靠 INI 或普通配置覆盖**

- **`loadStore`**（全局字节 RVA `0x34d18d6`）：全二进制只有一处写入（`0x3d31d3`），来源是遍历 `glGetStringi(GL_EXTENSIONS)` 检查是否存在扩展 **`GL_ARB_shader_image_load_store`**。日志 `loadStore=1` 说明 radeonsi 正常提供了该扩展。不是 INI/注册表/环境变量键。
- **`drawCallUseGlFinish`**（全局字节 RVA `0x34d18f0`）：全二进制唯一写入在 `0x3d34f4`，值来自纯逻辑函数 `sub_455c20`（`0x455c20..0x455c6e`），输入全是其他能力全局位（`0x34d18f1`、`0x34d18f2`、`0x34d18d6`、`0x34d18e4` 类能力标志，以及 `sub_46c4a0`/`sub_46c480` 两个辅助判定）。**与显卡字符串名单、INI、环境变量均无直接读取关系**。当前日志打印 `drawCallUseGlFinish 0` 是这套能力公式算出来的默认结果。
- **实验性间接改变 `loadStore`（仅备选，优先级低）**：Mesa 支持 `MESA_EXTENSION_OVERRIDE` 环境变量过滤 GL 扩展字符串，理论上 `MESA_EXTENSION_OVERRIDE=-GL_ARB_shader_image_load_store` 可让 `loadStore=0`。**【未验证】副作用风险**：在 `resizeGL`（`0x228a48`）附近发现依赖这些能力的分支会弹出 `"您当前的显卡驱动不支持打开草稿..."` 类能力限制提示（具体逻辑未完整跟踪），可能限制画布功能。**不建议在 P1 阶段使用**。

#### (C) INI 里的 `glInfoForDictionary` —— **已证实不是覆盖入口，改了完全无效**

- `hsjpro.exe` 中读取/包装该配置的 getter `sub_1221e0` 只有两个调用点：
  1. `0x12215`：Qt MOC 元对象 `qt_static_metacall` 的 `Q_PROPERTY` getter thunk（供 QML 属性读取）。
  2. `0xfa802`：从 QSettings 读字符串 → `fromJson` → `toJson` 重新序列化 → 写回 QSettings（`sub_f2220`）并上报/发信号（`0xf9ed0`/`0xf3170`）。
- 它**从不写入** `hsjpro_engine.dll` 的全局 `0x34d18f0`（`drawCallUseGlFinish`）或 `0x34d18d6`（`loadStore`）。它只是把引擎记录的设备信息 JSON 当缓存配置做读写同步。**明确告知主控和用户：不要去改 INI `glInfoForDictionary` 尝试调 GL 参数，无用功。**

### 5.4 各类图形环境变量适用性总表（区分有机制支撑 vs 猜测/不适用）

| 环境变量 / 选项 | 对当前画世界是否适用 | 结论与证据 |
|---|---|---|
| **`mesa_glthread=false`（全小写）** | **适用（Wine GLX 进程内直接过 libGL）** | **【已证实】** 本机实测唯一能关掉 `gl0` 线程的写法（`MESA_GLTHREAD=0` 无效）；有 #8026/#11558/#17270 机制与案例支撑；开销为失去 GL 命令异步分发。**P1 推荐 A/B（在 `AllowOverlay=0` 之后单独测）**。 |
| `MESA_GLTHREAD=0`（大写） | **无效（忽略）** | **【已证实】** 本机实测 `gl0` 线程照旧存在，无 stderr 提示。**不要写进启动项当修复**。 |
| **关闭 Steam Overlay（`AllowOverlay=0`）** | **适用且作用于 GLX hook** | **【已证实】** 去掉 `gameoverlayrenderer.so` 对 `glXSwapBuffers`/`glXMakeCurrent` 的 hook 及 `gameoverlayui` 注入抖动；低风险。**P1 第一个行为 A/B**。 |
| `QSG_RHI_BACKEND=opengl` | 仅 Qt Quick/QML UI | **【已证实】** `Qt6Quick.dll` 内含 `QSG_RHI_BACKEND`（可选值字符串 `opengl`、`vulkan`、`d3d11`、`d3d12`、`metal`、`software`、`null`）。它只控制 **Qt Quick / QML 场景图**后端（画世界 FluentUI QML 窗口默认已是 OpenGL），**不影响 `HsjGLView` 画布 GL 绘制**。无必要显式设置。 |
| `QSG_RHI_BACKEND=software` | 仅 UI 诊断 A/B（有条件推荐） | 仅当用户确认**花屏只出现在 QML 界面控件/菜单/弹窗，而画布笔迹像素本身正常**时，才有机制针对性（让 QML UI 用 CPU 场景图渲染）。对画布内容花屏预期无效；强制软件场景图会降低 UI 动画流畅度。同族还有 `QSG_RHI_PREFER_SOFTWARE_RENDERER`。**区分花屏范围后再用**。 |
| `QT_WIDGETS_RHI` / `QT_WIDGETS_RHI_BACKEND` | 低相关 | `Qt6Gui.dll` 有字符串，但作用于 QRhiWidget/Widgets RHI 渲染路径；画世界画布是自研 `HsjGLView` 原生 GL 控件而非标准 QRhiWidget。**无证据支持**。 |
| `QT_OPENGL=...` | **不适用（Qt 6 已废弃 angle 选择）** | **【已证实】** `qwindows.dll` 字符串明确写着 `"QT_OPENGL=angle is no longer supported in Qt 6"`。Qt 6 下改它切换不了画布后端。 |
| `QT_ANGLE_PLATFORM=...` | **不适用** | 全部 Qt/引擎二进制中无该字符串；程序目录也没有 ANGLE 的 `libEGL.dll`/`libGLESv2.dll`。纯猜测项，排除。 |
| `WINED3D_*`（如 `WINED3D_CONFIG` 等） | **不适用** | 画布是原生 OpenGL/GLX（不是 Direct3D），不经过 WineD3D。除非改 WineD3D 也不影响 `HsjGLView`。 |
| `__GL_THREADED_OPTIMIZATIONS=0/1` | **不适用（NVIDIA 专有）** | 这是 NVIDIA 官方闭源驱动的 `libGL` 环境变量，**Mesa radeonsi 忽略它**。对 AMD 显卡想用线程控制只能走上面的 `mesa_glthread`（`drirc` 机制）。 |
| `LIBGL_ALWAYS_SOFTWARE=1` | **仅极端排错对照，不是修复** | 会强制 GL 走 llvmpipe 纯 CPU 软光栅，画布帧率会暴跌，且画世界大画布重负载下体验不可接受。当前 `glRender` 本来就是硬件 radeonsi，不存在“误用软件渲染导致花屏”的问题。仅在怀疑一切 GPU/驱动问题时短暂做一次对照才有意义。 |
| `WINE_SIMULATE_WRITECOPY=1` | **继续保留** | 见 §3，只影响 `VirtualProtect` 旧保护码返回值，与像素缓冲无关。 |
| `WINEDLLOVERRIDES` / `mscms` | **保留** | 见 §2，颜色管理 profile 创建防崩溃，与花屏无关。 |
| 窗口版本设置 / `winecfg` Windows 版本 | **不要指望它修 V8 或数位板** | 见 §3.3，V8 `CHECK` 与版本号无关；原生 WinTab 在 Wine 里也不随 Windows 版本改用 XI2/`WM_POINTER`。 |

### 5.5 `tabletInput/api` 与窗口驱动组合小结

- `winex11.drv`（XWayland）下只有两条实际路径：
  - `api=1` + XWinTab（当前）：能拿到真实压感（10 月已验收画布压感），但受 XWinTab 官方 v0.5.0 的锁死状态机、`(0,0,0)` 包、双路鼠标流干扰。
  - `api=1` + Wine 原生 `wintab32`：`HWND_MESSAGE` 窗口 attach 失败（`wintab.c:1027-1029`），压感不可用。
  - `api=0`（Windows Ink）：`GetPointerPenInfo` 等全是 LastError `0x78` 桩，压感不可用。
- 所以**修复方向不是换 Proton/GE 或改 Windows 版本，而是保留 `api=1` 并修好 WinTab 桥本身**（最小补丁 XWinTab，或未来给 Wine `wintab.c` 做支持 message-only owner / 虚拟 HWND 的非官方 Proton 补丁——后者改动大、维护成本高，不如先最小补丁 XWinTab）。

---

## 6. 机器上可用 Proton / GE / Wine 清单与固定 Runner 操作指引

### 6.1 现有可用运行器盘点（只读核查）

| 类型 / 来源 | 路径 | 版本 / 说明 | 对画世界的适用性 |
|---|---|---|---|
| Steam `Proton - Experimental`（当前使用） | `/home/<user>/.local/share/Steam/steamapps/common/Proton - Experimental` | `version`: `1796831738 experimental-11.0-20261209-x86_64`；buildid `27263902`（TargetBuildID `27566432` 待 12-25 05:05:12 更新） | **当前唯一已配好三项补丁并验证压感的环境**；`mscms` 未修，`WM_POINTER` 未实现，`wintab` 不支持 `HWND_MESSAGE` |
| Heroic 下载的 GE-Proton（Flatpak Heroic 目录） | `~/.var/app/com.heroicgameslauncher.hgl/config/heroic/tools/proton/GE-Proton11-12-x86_64` | `GE-Proton11-12`（Wine 11 GE 分支） | 有 `compatibilitytool.vdf` 可被 Steam 识别（或复制到 Steam `compatibilitytools.d`），但已核实其 `GetPointerPenInfo` 等仍是 stub、经典 WinTab `wintab.c` 不变；**换它既不能解决数位板也不能去掉 writecopy，且换 runner 还可能触发 prefix `remove_tracked_files` 清掉补丁 DLL（尤其版本号低于 `11.0-100` 时）** |
| Epic EGL 目录下的 GE-Proton | `~/.local/share/com.epicgames.eglv2/compat/runtime/GE-Proton10-34` | `GE-Proton10-34`（Wine 10） | 版本更旧（Wine 10，`10.0` 前缀），若直接给现有 prefix 用会触发 Proton **降级清理 tracked files**（删除补丁 `wintab32.dll`/`mscms.dll`），**严禁直接拿它跑现有 prefix**；其 `WM_POINTER` 同样未实现 |
| `compatibilitytools.d` | `~/.local/share/Steam/compatibilitytools.d` | **不存在 / 当前无自定义 Proton** | 锁版本时需要新建并放实体副本（见 6.3） |
| Flatpak Steam | `~/.var/app/com.valvesoftware.Steam` | **不存在** | 无另一套 Steam |
| 系统 Wine | `which wine` / 系统包 | **未安装** | 无 |
| umu 相关 | `~/.local/share/umu` | 只有 `steamrt4` / `umu-shim` 运行时缓存，无独立 Wine/Proton 本体 | 不构成额外可选 runner |

### 6.2 待更新风险（非常紧迫）

- `appmanifest_1493710.acf`：`StateFlags=6`（Update Required），`buildid=27263902` → `TargetBuildID=27566432`，`ScheduledAutoUpdate=1798146312` = **2026-12-25 05:05:12 CST**。
- 一旦用户在那之后打开 Steam 或到点联网自动更新，Steam 会就地升级 `Proton - Experimental` 目录：
  1. 虽然 `version` 若仍为 `11.0-100` 不会触发 prefix 整体重建，但**无法预知新 build 是否改了 `wintab32`/`winex11.drv`/`mscms`/`ntdll`**（例如若 `mscms` 被改成上游返回 NULL 的 C 版本，行为恰好一致；但若改了 `ntdll` WRITECOPY 或 `winex11.drv` GL/X11 处理，就可能改变症状基线，让 A/B 结果失真）。
  2. 若新版本号字符串升级导致 prefix `version` 判定触发降级或跨版本升级逻辑，补丁文件有被清理/覆盖风险。
- **建议：在任何 P1 A/B 实验之前，先做“不改行为”的 runner 固定（冻结当前已验证的 `experimental-11.0-20261209` 副本）**，这样后面测 Overlay/glthread 时 Proton 绝不会半路偷偷升级干扰结论。

### 6.3 在 Steam 里固定 Proton 不被自动更新的具体做法（供主控/用户执行，本子代理未执行）

**关键事实（已核实目录结构）**：
- `Proton - Experimental` 目录里**没有 `compatibilitytool.vdf`**（Steam 对官方 `proton_experimental` 是硬编码识别的），但有 `toolmanifest.vdf`：
  - `"version" "2"`、`"commandline" "/proton %verb%"`、`"require_tool_appid" "4183110"`（SLR 4.0 soldier）、`"use_sessions" "1"`、`"compatmanager_layer_name" "proton"`。
- 目录内约 1,899 个符号链接经检查**全部是相对路径链接**，没有指向目录外的绝对符号链接（适合用 `cp -a` 原样复制）。

**推荐步骤（实体复制到 `compatibilitytools.d`，不要用符号链接指向官方目录——符号链接仍会随着官方目录被 Steam 更新而变内容！）**：

1. 完全退出 Steam（确认无 `steam` / `steamwebhelper` 进程）。
2. 创建自定义目录并做**真实文件复制**：
   ```bash
   mkdir -p ~/.local/share/Steam/compatibilitytools.d
   cp -a "/home/<user>/.local/share/Steam/steamapps/common/Proton - Experimental" \
         ~/.local/share/Steam/compatibilitytools.d/proton-exp-hsjpro-20261209
   ```
3. 在 `~/.local/share/Steam/compatibilitytools.d/proton-exp-hsjpro-20261209/compatibilitytool.vdf` 新建文件，内容为（key 与目录名保持一致）：
   ```vdf
   "compatibilitytools"
   {
     "compat_tools"
     {
       "proton-exp-hsjpro-20261209"
       {
         "install_path" "."
         "display_name" "Proton-Experimental-hsjpro-20261209"
         "from_oslist" "windows"
         "to_oslist" "linux"
       }
     }
   }
   ```
4. **保留复制过来的 `toolmanifest.vdf` 原样不动**（这样它继续用 `proton %verb%` 启动并挂接 SLR 4.0 soldier 容器）。自定义 `compatibilitytools.d` 目录不在 Steam 的 `appmanifest_*.acf` 仓库管理下，**Steam 永远不会自动更新它**。
5. 启动 Steam → 右键画世界 Pro 快捷方式 → 属性 → 兼容性 → 勾选“强制使用特定 Steam Play 兼容工具” → 下拉选择 **`Proton-Experimental-hsjpro-20261209`**。
6. 切换 runner 首次启动时会做一次工具变更检查：
   - 由于这个副本的 `version` 文件与当前完全相同（`1796831738 experimental-11.0-20261209-x86_64`），prefix `version` `11.0-100` 与工具版本完全一致 → 不会触发升级，也不会触发降级清理 `tracked_files`。为保险起见，首次切换前可先备份 prefix 内 3 个关键文件（`wintab32.dll`、`XWinTabHelper.dll.so`、`mscms.dll`）的哈希/副本，启动后核对 sha256 不变。
7. 注意剩余的活动部件：**SLR 4.0（soldier，AppID `4183110`）和 Steam 客户端本身仍会独立更新**。SLR 容器里的 glibc/Mesa 运行时库更新频率较低且通常是兼容修复，一般无需冻结；如果极端追求完全可复现，可在 Steam 设置里单独关注 soldier 更新日期，但**不建议为冻结 SLR 而卸载/禁用 Steam 全局更新**。官方的 `Proton - Experimental` 即使之后在 12-25 自动升级到 `TargetBuildID 27566432`，也不会再影响画世界（只要快捷方式选的是自定义 runner）。

---

## 7. 优先级行动方案（明确“保留 / 移除 / 修改 / 试验”）

### P0 —— 立即明确保留，不要删（改动只会倒退）

- **保留** `WINEDLLOVERRIDES=mscms=n` 与 `system32/mscms.dll`（`68c9e587…`）：当前 Proton 的 `WcsCreateIccProfile` 仍是致命 stub，上游 `6bf850b5` 未进入；补丁 DLL 与当前 Proton `.text` 完全一致，无 CRT/ABI 漂移。
- **保留** `WINE_SIMULATE_WRITECOPY=1`：绕过已用 minidump 证实的 V8 `0x04 == old_protection` 启动致命断言；只改 `old_protection` 返回码记账，无证据导致花屏/堆破坏。
- **保留** 程序目录 `icuuc.dll`（20/20 导出转发仍匹配当前 `icu.dll` / ICU 68）与 `system32` 下 XWinTab 两个文件、`user.reg` 中 `hsjpro.exe` 的 `wintab32=native`。
- **保留** `hsjpro.ini` 的 `tabletInput/api=1`（WinTab）。不要切 `api=0`（Windows Ink 未实现），也不要直接切回 Wine 自带 `wintab32`（不支持 Qt message-only 窗口）。
- **不要**直接改 `hsjpro.ini` 的 `glInfoForDictionary`（反汇编已证实它不会写回引擎能力全局）。
- **不要**用 GE-Proton10-34 或任何 Wine 10 runner 直接跑当前 prefix（会触发降级 `remove_tracked_files` 删除补丁 DLL）。
- **不要**用 `MESA_GLTHREAD=0`（大写）做 glthread 实验（实测被忽略）。

### P1 —— 低风险、按顺序单变量执行的 A/B（不碰数位板补丁，前 3 步总耗时约 1–2 天日常使用观察）

> 原则：每次只改一个变量，观察期覆盖“以前容易出问题的时长”（尤其是画 30–60 分钟以上、经历 Alt 吸色等操作）。一次只验证一件事，避免多变量混在一起说不清是谁起效。

1. **第 0 步（冻结基线，不改变运行行为）**：按 §6.3 在 **2026-12-25 05:05 CST 之前**把当前 Proton 实体复制为 `compatibilitytools.d/proton-exp-hsjpro-20261209` 并把画世界快捷方式指到它。确认数位板与画布表现和之前相同（基线一致）。
2. **第 1 个行为 A/B：关闭 Steam Overlay（`AllowOverlay=0`）**。
   - 操作：Steam 里右键画世界 → 属性 → 常规 → 取消勾选“在游戏中启用 Steam 叠加界面”（或主控在离线/Steam 关闭时修改 `shortcuts.vdf` 的 `AllowOverlay` 为 `0`，本报告不代改）。
   - 启动项保持 `WINEDLLOVERRIDES=mscms=n WINE_SIMULATE_WRITECOPY=1 %command%` 不变。
   - 观察：① 冷启动数位板成功率是否有变化（特别是连续重启时）；② 长跑 30–60 分钟画布是否还花屏；③ 是否还出现 `console-linux.txt` 里伴随 `gameoverlayui` 的 `tcache_thread_shutdown`。
   - 预期成本：仅画世界内 Shift+Tab Overlay 不可用。若数位板/花屏明显好转，保持关闭即可，不必做后续叠加实验。
3. **第 2 个行为 A/B：关闭 Mesa glthread（用小写 `mesa_glthread=false`）**。
   - 前提：在第 1 步（Overlay 关）结论明确后再加/或若第 1 步无效，先恢复 Overlay 到用户原偏好再单独测 glthread 也可；**推荐顺序为在 Overlay 关闭基础上叠加，若两者组合有效再回头拆一次确认各自贡献**。
   - 启动选项精确写法（注意大小写）：
     ```
     WINEDLLOVERRIDES=mscms=n WINE_SIMULATE_WRITECOPY=1 mesa_glthread=false %command%
     ```
   - 自检是否真生效：运行期间可在终端执行 `pgrep -a hsjpro` 找到进程 pid 后 `ls /proc/<pid>/task` 对应 `comm` 检查（或 `for t in /proc/$(pgrep -f 'hsjpro.exe' | head -1)/task/*/comm; do cat $t; done | sort -u | grep -E 'gl0|cs0'`）：不应再看到 `hsjpro.ex:gl0` / `...:gl0` 线程，且 stderr/Proton 日志（若开 `PROTON_LOG=1`）里能看到 `ATTENTION: default value of option mesa_glthread overridden by environment.` 提示——看到这句就证明 Mesa 收到了小写 `mesa_glthread` 覆盖！
   - 观察：长跑花屏是否消失、Alt 吸色是否还触发 `[HSJ_GL_GEOMETRY v3] swap-failed`、帧率/笔刷跟手度是否有可感变化。若无效或掉帧可感，删掉 `mesa_glthread=false` 即回退。
4. **仅当花屏确认只发生在 QML UI（菜单/面板/弹窗）而非画布像素时**：才追加单变量测试 `QSG_RHI_BACKEND=software`（拼到启动项 `%command%` 之前），用来区分“Qt Quick 场景图渲染问题”与“自研 GL 引擎绘制问题”。

### P2 —— 运维习惯与低成本卫生措施（配合 P1，零代码风险）

- **数位板坏时不要反复在软件内切换或连续强杀重启**：
  - 因为 XWinTab 的 `handle` 锁死是**进程内永久状态**，在应用内反复开关画布/切换输入 API 都清不掉 `handle=128`；反复强杀反而进入 `gameoverlayui`/Wine 进程快速 teardown 的高发窗口（两次 `tcache` 都发生在这模式里）。
  - 正确做法：数位板一发现没压感，**干净地退出画世界整个进程**（必要时等 3–5 秒确认进程完全退出，或检查 `pgrep -a hsjpro.exe` 确认无残留后再启动），减少一秒内连开连杀。
- **【可选、非紧急】把 `mscms=n` 从全局环境变量收窄到 `hsjpro.exe` AppDefaults**：
  - 仅在做其他注册表维护时顺手考虑：`HKCU\Software\Wine\AppDefaults\hsjpro.exe\DllOverrides` 添加 `"mscms"="native"`，验证压感与启动正常后再从启动项移除 `mscms=n`。因补丁 DLL 已改 `0x40` 魔数，Wine 会把它当 native PE 加载。**未实测前保持现状即可，不值得为此单独折腾**。
- **P2 诊断级引擎开关（只在 P1 两步都做完仍花屏、且怀疑引擎 draw 同步时使用）**：
  - 优先试 **`pc_draw_type_3`**（强制 `glMemoryBarrier(0x428)+glFlush()`，比 `glFinish` 温和）：在 prefix 的
    `/home/<user>/.local/share/Steam/steamapps/compatdata/4071422257/pfx/drive_c/users/steamuser/AppData/Local/HuashijiePro/pc_draw_type_3`
    创建空文件（`touch` 即可，内容从不读取），重开画布/重启画世界，看日志是否变为 `pc_draw_type=3` 且花屏是否改善。
  - 若模式 3 无效，再试 **`pc_draw_type_1`**（强制每批次 `glFinish()`，文件名 `pc_draw_type_1`）：若连 `glFinish` 都无效，强烈说明问题**不在自研引擎 draw 之间的 GPU 执行顺序**，而应回到 Overlay/Mesa glthread/GL context 交换层面；若有效但卡/掉帧，则证明是引擎-驱动同步时序问题，可带着这个明确结论反馈或缩小同步粒度。
  - 验证完删除文件并重启即回 `pc_draw_type=0`（注意目录里 `1` 优先级高于 `3`，测试时只留一个文件）。

### P3 —— 症状 1 的根治方向：给 XWinTab v0.5.0 打一个**最小化补丁**（隔离构建、充分验收后再替换）

- **强烈不建议**恢复 10-21 那个 `middle-pan` 侧键桥接实验版（`5dbbbd7e…`）：它已由用户取消并回滚，引入额外侧键/pan 状态桥逻辑，违背“最小变量”原则。
- 建议基于上游干净 tag `v0.5.0`（`ce23c85b`）源码，**只改以下 3 类小点**（先用干净源码重编核对默认产物，或直接在官方二进制旁隔离测试新编译版）：
  1. **修死锁句柄状态机（核心）**：
     - `WTOpenW` 里不要提前把 `g_context.handle` 设为 `128`；改为**所有初始化（设备 id 有效、`queue_init`、`BeginEvents`、`CreateThread`）全部成功后**再赋值有效 `HCTX`，失败统一走清理并保证 `handle = 0`。
     - dummy（`id == -1`）路径**不要返回非空 HCTX**：直接返回 `NULL`（并清理 `handle=0`），让 Qt 明确知道本次没开上 WinTab（Qt 会在后续重试或下一次打开画布时重调 `WTOpenW`，而不是捧着一个永远无事件的假 HCTX）。
     - `WTClose` **所有成功关闭路径都无条件把 `handle = 0`**（把 `handle=0` 移出 `if (id != -1)` 分支，放到公共收尾路径）。
     - 配套 `load_xwintab`：当 `id == -1`（未找到设备）时不要留下“已加载但 `g_isLoaded=1`”的假象，或允许每次 `WTOpenW` 在 `id == -1` 时重新枚举设备（注意重扫前正确关闭旧 `xcb_connection_t` / 清理旧句柄，避免 fd 泄漏）；保证 `WTOpenW` 失败后再次调用能够真正重试。
     - 顺带修 `thread_func`（`WinTab.c:444-449`）：XCB 连接断开/出错退出线程时，把上下文标记为失效并触发关闭/重连逻辑，避免“线程死了但 `handle` 还在”的静默僵尸状态。
  2. **消除 `(0,0,0)` 假包与双路干扰放大**：
     - 在 `XWinTabHelper` 回调桥接层保存上一次有效的 `(x, y, pressure, tiltX, tiltY)` 状态：遇到非 valuator 事件或 `MoreEventsMask` 未凑齐后续 valuator 的包时，**不要回调 `(0,0,0)`**，要么直接丢弃不完整包，要么沿用上一次有效坐标/压感（Wine 自带 `wintab.c:942-945` 在 `axes_count==0` 时就是复用上一次 packet 数据的做法，可直接参照其思路）。
     - 过滤掉与目标 pen device 无关的设备包，尽量减少 root window 全局监听带来的噪声。
  3. **修事件泄漏**：
     - `XWinTabHelper.c:148-155` 的 `while ((xcb_event = xcb_poll_for_event(...)))` 循环每次迭代末尾（包括所有 `continue` 路径）调用 `free(xcb_event)`；顺手释放 `:188-190`、`:387` 的 `error`/`xcb_err`。
  - **不需要优先动的**：`WTPacketsPeek` 空指针 bug 与导出序号（已证实 Qt 按名字 `GetProcAddress` 且不调用 Peek，不受影响；顺手按 Wintab 规范修正序号属于锦上添花，但要小心不要改变 `WTClose` 等 Qt 已用函数的导出名字）；Y 轴 `scale_axis` 公式**不要动**（常用路径实测正确，除非四角测试证明翻转）。
  - **验收标准（必须在隔离副本或测试时段由用户配合确认后才替换正式文件）**：
    1. 连续 20–30 次冷启动/热重启画世界，统计真实压感成功率（区分真 HCTX 与压感测试页实测压感 >0，不能只看 `success=true`），模拟“先不插板/延迟识别设备再打开画布”看能否恢复而不必重启进程。
    2. 连续高强度画线 1–2 小时，检查进程 RSS 增长（对比补丁前泄漏消除效果）、无 `(0,0,0)` 尖刺包、无 `WT_PACKET` 后莫名断流。
    3. 用户在画布上确认压感曲线、倾斜与日常手感正常；保留官方原版 `wintab32.dll`（sha256 `80d415cb…`）与 `XWinTabHelper.dll.so`（`359a26ba…`）的备份以便一键回滚。
    - 构建环境可复用 10 月脚本仓库 `/home/<user>/Documents/Codex/2026-10-20/h/outputs/huashijiepro-proton-fixes` 的交叉编译思路（XWinTab 上游自带 MinGW/CMake 构建配置），新 PE 放在**测试副本/独立测试目录**先验证，不直接覆盖正式 prefix。

---

## 8. 明确未验证事项、方法学说明与中间产物索引

### 8.1 未验证 / 证据边界清单（不当作已证结论）

1. **`tcache_thread_shutdown` 的具体崩溃进程与写坏堆的代码位置**：两次日志行无进程名/tid，对应 `.dmp` 已不存在，无栈可复原。“堆破坏发生在更早时刻、与快速重启 + Overlay/`gameoverlayui` 同秒活动相关”是**【推断】**，不能断言一定是 `hsjpro.exe` 或一定是 Overlay 写的堆。
2. **Mesa glthread 与关闭 Overlay 对画世界花屏的实际疗效**：机制证据强（#8026 颜色错、#11558 radeonsi GLX 锁问题、Overlay hook `glXSwapBuffers`），且 `mesa_glthread=false` 的开关效果已用独立脚本实测确认，但**未在画世界上做 A/B**（遵守不启动正式界面约束）。
3. **`pc_draw_type` 模式 1/2/3 对花屏的疗效**：已从反汇编确认 4 种模式的 GL 调用差异，未在正式画布实测性能与效果。
4. **XWinTab dummy `id==-1` 启动落入率**：已从二进制证明一旦落入 dummy/失败则 `handle=128` 永久锁死到进程退出；但历史上某几次用户感知“数位板坏了”的启动，具体有多少比例是 dummy `id==-1`、多少是 `(0,0,0)` 包/模式误判/核心鼠标流干扰、多少是线程中途退出，现有日志因 `success=true` 无法区分 dummy（且未开 `XWINTAB_LOG`）。后续带日志的小样本冷启动测试可给出精确比例。
5. **XWinTab `scale_axis` 的 Y 区间端点极端方向**：已确认 `pkY` 在 Qt 参数下等于 `ev->y`（`[0, +abs(lcOutExtY)]`）且日志抽样一致；Qt 内部 `r13` 区间结构布局的细节未 100% 锁定。鉴于用户日常能正常作画，不把它作为主因；若用户补充“坐标整体上下反/偏”，再做 5 分钟四角点按验证。
6. **Mesa glthread 下 Wine 主线程与 `wglMakeCurrent` 跨线程交接**：日志显示同一 `hglrc` 在不同 tid 间 `make-current-reused` 交接频繁，但缺少 `wglMakeCurrent(NULL)` 配对日志，未证明存在并发同时绑定同一 `hglrc`（OpenGL 规范禁止并发绑定同一 context 到两个线程；如果应用真有不配对的跨线程绑定，那本身也是 Wine/应用层 bug，可作为后续 `WINEDEBUG` 方向之一，但当前无证据断言）。
7. **上游 `6bf850b5` 的具体合入分支时间线**：已确认当前 `experimental-11.0-20261209` 二进制和 Valve `experimental_11.0` 分支 HEAD（`99e19772`）均不含该 C 实现，而上游 commit 日期标为 2026-06-12（GitHub commit date 与合入 Proton 分支时间可能不同，以“当前二进制 `.text` 反汇编仍是 unimplemented stub”这一本地事实为准）。

### 8.2 分析过程中的工具与文件注意事项（供接手者避坑）

- `work/agent-proton/valve-xinput2.c`（0 行 / 14 B）与 `valve-pointer.c`（14 B）是早先猜测路径拉取 GitHub raw 返回的 `404: Not Found` 占位文件——**Wine 的 `winex11.drv` 没有单独的 `xinput2.c` 文件**，XI2 处理就在 `mouse.c` 的 `X11DRV_GenericEvent` / `x11drv_xinput2_*` 与 `event.c` 中（本报告 §4.2 引用的 `exp11-mouse.c` 与 `exp11-event.c` 才是真实有效源码，均 65 KB+，拉自 commit `99e19772`）。`exp11-input.c` 与 `valve-input.c` 是 `user32` 的输入队列代码，不是 winex11 的 XInput2 处理，引用时勿混淆。
- `exp11-manager.c`（289 行）是 `winex11.drv` 的 Tablet Manager（`wintab` 相关辅助模块），`X11DRV_WintabProc` 主体在 `exp11-wintab.c`（`wintab.c`，62 KB）。
- `work/agent-proton/xwintab-pr4.patch` 实际内容是 **GitHub API 限流返回的 HTML 页面**（不是 patch 文本），**千万不要拿它 `git apply`**；PR #4 的现象佐证（鼠标干扰/跳点）来自 `xwintab-pr4.json` 的元数据/正文讨论。`mesa-issue-*-notes.json`（30 B）也是 API 请求状态说明，正文在 `mesa-issue-*.json` 主文件里。
- `re_helper.py` 早期版本的 `rva2off` 用 `max(vsz, sz)` 计算节覆盖范围，对紧邻节的边界 RVA 可能产生轻微重叠歧义；本报告中所有关键 RVA（`0x34d190c`、`0x12e8`、`0x202f` 等）均已用显式节边界与指令 next-IP 复核过。
- 早期生成的大体积中间反汇编 `livicore.dis`（655 MB）已清理，工作区无 `core*` 转储残留，无遗留测试进程。

### 8.3 关键中间产物索引（均在 `/home/<user>/Documents/Codex/2026-12-23/x20-steam-proton-huashijie-pro-gg/work/agent-proton/`）

| 文件 | 内容 |
|---|---|
| `test_glthread.py` | 本机 Mesa glthread 独立实测脚本（pbuffer + 线程 `comm` 检查，验证大写 `MESA_GLTHREAD=0` 无效、小写 `mesa_glthread=false` 有效） |
| `wine-6bf850b.patch` | 上游 `WcsCreateIccProfile` 由 stub 改为 C `return NULL` 的补丁原文 |
| `icu_exports.txt` | 当前 Proton `icu.dll` 完整导出列表（用于核对 20 个 `icuuc` 转发符号） |
| `exp11-virtual.c` / `exp11-loader.c` | ValveSoftware/wine `experimental_11.0`（commit `99e19772`）的 `virtual.c`（`simulate_writecopy` 逻辑）与 `loader.c`（默认名单） |
| `exp11-wintab.c` / `exp11-wintab32.c` | `winex11.drv/wintab.c` 与 `wintab32` 源码（`tablet_attach_queue`、`X11DRV_WintabProc`） |
| `valve-message.c` | `user32/message.c`（`NtUserWintabDriverCall` → `user_driver->pWintabProc` 在 `:4858`） |
| `exp11-mouse.c` / `exp11-event.c` / `exp11-window.c` / `exp11-x11drv_main.c` | `winex11.drv` 的鼠标/XI2 `GenericEvent`、事件循环、窗口 `event_mask` 源码（双路鼠标投递的代码证据） |
| `exp11-manager.c` | Tablet Manager 源码 |
| `mesa-issue-8026.json` / `mesa-issue-11558.json` / `mesa-glthread-issues.json` / `mesa-glthread-wine.json` | Mesa glthread 上游 issue 原文 JSON（颜色错误、radeonsi swap 死锁、Wine 相关报告） |
| `engine-record-opengl.dis` / `record-opengl-start.dis` / `engine-gl-config.dis` | `hsjpro_engine.dll` 的 `recordOpenglDeviceInfo` 与绘制参数全局分析反汇编片段 |
| `xwintabhelper.dis` / `xwintabhelper.dynsyms` | 安装版 `XWinTabHelper.dll.so` 反汇编与动态符号（验证 `CheckEvents` 无 `free`、`handle_event` 逻辑） |
| `xwintab-commits.json` / `xwintab-releases.json` / `xwintab-pulls.json` / `xwintab-issues.json` | XWinTab 上游版本/issue 元数据（确认 `v0.5.0` 为最新提交） |
