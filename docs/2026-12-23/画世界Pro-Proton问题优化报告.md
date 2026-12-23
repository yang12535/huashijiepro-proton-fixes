# 画世界 Pro（Steam Proton）问题优化报告

> **公开仓阅读说明（`huashijiepro-proton-fixes`）**：本文原样搬运自作者本地 `outputs/画世界Pro-Proton问题优化报告.md`，仅把 Markdown 链接重写为 GitHub 仓内相对链接并将用户名 `<user>` 脱敏为 `<user>`。文中以行内代码出现的 `outputs/...` 对应关系：工具在 `tools/`、加固二进制在 `dist/`、源码在 `src/xwintab-hardened/`、其余报告与备份清单在 `docs/2026-12-23/`；`work/...` 行内代码是作者本机中间测试/审计存档路径，未上传（关键机器可读 JSON 与日志摘录已收录到 [evidence/](evidence/README.md)）。`mscms.dll` 链接指向未收录二进制说明页；正文保留 2026-12-23 当晚作者机器的快照语境（如磁盘剩余空间、正在运行的其他 AppID），请按你自己机器实际情况判断。

> 报告日期：2026-12-23（Asia/Shanghai）
> 适用环境：Steam Proton Experimental（基线为 `11.0-100` / `experimental-11.0-20261209-x86_64`；**2026-12-23 20:11 Steam 已自动更新为 `1797844437 experimental-11.0-20261221-x86_64`**）、非 Steam 快捷方式 `HuashijiePro`（目标键 `'1'`，`appid=-223545039`）、prefix `compatdata/4071422257/pfx`、画世界 Pro `3.4.6` build `463`（Qt `6.12.0`）、AMD Radeon 780M（radeonsi / Mesa `25.2.8`）、Wacom CTL-472（USB `056a:037a`）、GNOME Wayland + XWayland。
> 配套索引：[审计附录 README（附录索引与全量哈希总表）](审计附录/README.md)
>
> **【2026-12-23 20:30–20:42 紧急追加：今晚 Steam 点「启动」无法进入画世界已修好】** 20:11 Steam 把 Proton Experimental 从 `20261209` 自动更新到 `20261221` 后，你 20:11:46 与 20:12:19 两次点启动都在约 20 秒后失败（Wine 报 `mscms.dll.WcsCreateIccProfile` 未实现函数 abort，画世界日志报 `[Fatal]: Cannot create window: no screens available`）。**根因不是数位板补丁或 `mscms.dll` 文件丢失**（它们哈希全部完好、原封未动），而是我们部署的启动项 `WINEDLLOVERRIDES=mscms=n;wintab32=n,b` **分号没加双引号**，被 Steam 的 `/bin/sh -c` 从分号处劈成两段：前半段 `mscms=n` 成了不导出的 shell 局部变量，后半段 `wintab32=n,b` 反被当成普通环境变量传给游戏，导致 Wine 没走你的补丁 `mscms.dll` 而加载了 Proton builtin `mscms.dll` 并在桩函数上 abort。现已在生产 `user.reg` 给 `hsjpro.exe` 单行加入 `"mscms"="native"` 兜底（与原有 `"wintab32"="native"` 并列），并修复了 `hsj_tool.py` 的引号生成与 `status` 检查。**现在无需退出 Steam、无需修改启动选项，直接在 Steam 里点画世界 Pro「启动」即可**（考虑到你正在 Steam 里玩 AppID `2289650`，我没有替你关 Steam、改 VDF 或在桌面弹窗；真机点击验收见附录 G）。完整根因、对照实验、57 秒真实 `hsjpro.exe` 带原坏 LO 端到端复测与可选清理方法见 [附录 G](审计附录/附录G-Steam启动分号截断与mscms兜底修复.md)。

## 证据标签约定

全文严格区分三档可信度，不拿机制推断冒充实测疗效：

- **【实锤】**：本机文件哈希、反汇编指令/地址、源码精确行号、真实 `libxcb` socket 线级测试、ASan/UBSan/LSan 日志或应用原始日志行号直接支撑。
- **【机制推断】**：由实锤源码与协议机制推导出的因果解释；括号内注明强度（高 / 中-高 / 中），尚未完成真机画布对照实验。
- **【待验证】**：必须在真实桌面 `:0` 上由物理数位板落笔、拔插 USB、长时间绘画或 Steam UI 启动才能确认的项目。

附录 A–F 是各独立审计/验证任务的原始报告（各自顶部均附主控交付补充说明，**顶部说明优先于正文旧基线口径**）；[附录 G](审计附录/附录G-Steam启动分号截断与mscms兜底修复.md) 是主控针对 20:12 Steam 启动失败新增的根因与修复记录。本文 Markdown 链接只指向 `outputs/` 下交付文件；正文里的 `work/...` 路径仅以行内代码形式标注证据存档位置，供你在本机离线复核。

---

## 1. 一页速览（先看这一页）

### 1.1 两个问题的结论一句话版

| 问题 | 根因结论 | 分级 | 现在的状态 |
| --- | --- | --- | --- |
| **1. 启动时「看脸」数位板/触控异常，以及运行中笔跳点、变鼠标、压力异常** | **「看脸」最直接的代码级根因**是首版补丁原生 helper v1（`295f0c2a…`）把 XI1 `ListInputDevices` 迭代器的 `rem`（剩余 class **记录条数**）误当**字节数**跟 `sizeof` 比较：真机笔 `ValuatorInfo` 处 `rem=5 < 8` 被拒，于是 `Load()=1` 但 `GetSelectedDevice()=NULL`，设备是否选上取决于枚举排布与后续 class 条数。叠加第二层 PE `wintab32.dll` v1（`b00ec1ce…`）的全局光标同步标志竞争、`pkTime` 未来漂移与 Peek/Get 截断不一致，会在 Qt 里触发 20px 判据误判进 `MouseMode`（笔跳点/粘鼠标位置）。另有 helper QDS/OpenDevice 畸形回复越界读面，已一并加固（属纵深防御，非现网根因）。 | 【实锤】根因与修复机制；真机落笔疗效【待验证】 | **已部署修复版**：PE `wintab32.dll` **v2**（`e9e10140…`）+ 原生 `XWinTabHelper.dll.so` **v4**（`e8c5382b…`） |
| **2. 用久了「软件渲染会花屏？」** | **【实锤】不是软件渲染**：71 个去重会话共 103/103 次画布 OpenGL 初始化全部是硬件 `AMD Radeon 780M Graphics (radeonsi, phoenix, LLVM 20.1.2, DRM 3.64, ...)`（OpenGL 4.6 Compatibility Profile，经 `winex11.drv` GLX 直通宿主 Mesa），不是 `llvmpipe`。日志与反汇编更指向 **Wine `winex11` 与 XWayland/Mutter 之间的窗口几何/呈现状态重入风暴**（`y=40↔y=0` 乒乓、负坐标漂移），叠加 Mesa `glthread`（`gl0` 异步分发）与命令提交/交换时序变量。`checkGLError=0` 存在观测盲区，「花屏→GL 错误→崩溃」的完整因果链尚未坐实。 | 非软件渲染【实锤】；几何/呈现风暴与 glthread 机制【机制推断，强度中-高】；花屏疗效【待验证】 | **已生效基线**：`AllowOverlay=0` + 小写 `mesa_glthread=false` + 原有 `WINE_SIMULATE_WRITECOPY=1`、`mscms=n` 保持；`pc_draw_type` 保持默认 `0`，给出严格单变量阶梯验证树 |

### 1.2 当前生产 prefix 已部署生效的文件（全部经主控只读复核）

记 `P = /home/<user>/.local/share/Steam/steamapps/compatdata/4071422257/pfx`：

| 文件 | 当前 SHA256 | 大小 / 属性 | 说明 |
| --- | --- | --- | --- |
| `P/drive_c/windows/system32/wintab32.dll` | `e9e101405e72974aeb9e63f268a480ba0fb80c7a9383d6b6f4987a852f2264b4` | 249,142 B，`0664` 普通非 symlink | **PE v2**（最终版），修复光标同步竞争、`pkTime` 漂移、Peek/Get 截断 |
| `P/drive_c/windows/system32/XWinTabHelper.dll.so` | `e8c5382b7bc2c966b6d073f8852d47b92518b20e93e843e71ada77c48e7ad313` | 101,688 B，`0664` 普通非 symlink | **原生 helper v4**（最终版），修 `rem` + QDS 原子预校验 + OpenDevice `num_classes` 守卫 |
| `P/drive_c/windows/system32/mscms.dll` | `68c9e587468c3e82f072ece3869fe6a50f1f215a3c8c0be1c9181eb8c3c50083` | 649,121 B | **原有兼容补丁，未改动**（额外备份见 [README.txt](backup-20261223-153226/compat-patches-backup/README.txt)） |
| `P/drive_c/Program Files/HuashijiePro/icuuc.dll` | `3cbf90e9370ee8a010e6181931a4d2110573f480e28c88b0914a6a02cd63111c` | 6,127 B | **原有兼容补丁，未改动** |
| Proton 共享 `.../Proton - Experimental/files/lib/wine/x86_64-windows/wintab32.dll` | `7c35360aaf3ed10868924e947d51bc18040099e2e38419698620fe8653b3e033` | 113,413 B，`0555` | **本任务全程未写入共享 runner**；当前 sha 为 Steam 于 20:11:38 官方更新 Proton Experimental 后的 builtin（更新前为 `db35e6fe…`，同为 113,413 B、`0555`） |

当前启动与配置基线（`status` 实测）：

- `LaunchOptions` = `WINEDLLOVERRIDES=mscms=n;wintab32=n,b WINE_SIMULATE_WRITECOPY=1 mesa_glthread=false %command%`（**注意其中分号未加引号，20:12 两次 Steam 启动因此截断失败**；已在 `user.reg` 加 `mscms=native` 兜底修好，直接启动即可。`shortcuts.vdf` 部署时哈希为 `2ace0d0f…`，20:12:19 Steam 启动自动回写 `LastPlayTime` 后变为 `46ba915f…`；`LaunchOptions` 与 `AllowOverlay` 未变，非目标快捷方式全部未动）。
- `AllowOverlay = 0`；`hsjpro.ini` 的 `[tabletInput] api = 1`（未切 `0`）；`user.reg` 中 `hsjpro.exe` 的 `"wintab32"="native"` 与 20:28 新增的 `"mscms"="native"` 实测均为 `'native'`。
- `pc_draw_type` 哨兵数为 `0`（保持默认 `0`）；`XWINTAB_LOG` 自检日志开关未开（`None`）。
- `hsjpro.ini` 里 `user=` 行恰好 1 行（整行长度 1835 字符，工具从不写这一行；应用启动自行刷新 token 属正常行为，本文不记录其值）。

### 1.3 已完成的验证与未完成的验证（一句话分清）

- **【实锤】已通过的验证**：
  - 真机 `:0` **只读探针**对生产 v4 `.so` 连续两轮 `Load()=1`、`GetSelectedDevice()` 选中 **`id=10`**（`nButtons=9`、`hasTilt=1`、X/Y `[0,262143]` 分辨率 `10000`、压力 `[0,65535]`），`Shutdown()=1`，rc=0。
  - **隔离生产路径冒烟**（私有 Xvfb `:94` + `SteamLinuxRuntime_4` 容器 + `proton run hsjpro.exe`，运行观察 71 秒）：**17/17 项检查全 True**——进程持续存活且出现可见窗口、`/proc/<pid>/maps` 同时映射生产 PE v2 与生产 helper v4 `.so`、Wine `loaddll` 确认 `wintab32.dll` 以 `native` 加载、`WTOpenW` 打开句柄成功、应用自报 `[TabletInputManager] startup savedApi=1 preferredApi=1 activeApi=1 success=true`、0 page fault / 0 fatal / `[CrashPrompt] Fatal crashes in the last hour: 0`，退出后进程/wineserver/锁与 socket 全部清零，4 个关键二进制 sha 与 `shortcuts.vdf` 前后不变。
  - helper v4 独立内存安全与协议回归：**0 ASan / UBSan / LSan 错误、0 条 LSan suppress**（含 30 万次精确紧凑 QDS fuzz `mismatches=0`、10 万次 `ListInputDevices` 畸形 fuzz、65/65 设备排布选中、OpenDevice 与 QDS 真实线级 `libxcb` 对照）；生产路径 `.so` 在宿主 glibc 2.39 与 SLR4 容器 glibc 2.41 下直接 `dlopen` + 5 个 `dlsym` 全部 PASS。
  - PE v2 独立状态机矩阵（真 Qt `QWindowsTabletSupport` harness，隔离环境）：`patch_core_a` **15/15**、按修正透明判据的 v2 harness run **26/26** 通过，6 个 storm 场景 `mouseMode` 全 0。
  - 工具安全：15 项修复回归在当前 v4 manifest 下重跑 **15/15 PASS**；只读 `status` 在 app 运行与未运行两种状态下均验证前后 10 个受保护文件 `sha256/size/mtime_ns` 零改动。
- **【待验证】尚未覆盖的真实场景（刻意不做，留给你 3 分钟验收）**：
  - 没有从 Steam UI 点击启动过游戏；没有在真实桌面 `:0` 移动光标、落笔绘画、按住侧键或物理拔插 USB；没有验证真实压感曲线、X server 原生硬件 `ProximityIn/Out` 投递；没有连续数小时真实画布绘画做花屏 A/B。
  - 隔离冒烟在 Xvfb `:94` 上跑，屏幕日志里的 GL renderer 是 `llvmpipe`、helper `probe_device_now: selected device id -1`（无物理板）——**这是测试屏的正常现象，跟真机 `:0` 的 radeonsi 和 `id=10` 是两回事**，切勿拿隔离屏日志判断真机状态。冒烟未打开画布，所以当天日志 `pc_draw_type` 计数为 0（该字段要**打开草稿/画布后**才在 `PaintEngine.cpp:247` 打印）。

### 1.4 三条最重要的使用提醒

1. **Proton Experimental 自动更新已实际发生（2026-12-23 20:11:22–20:11:45，比原计划 12-25 提前落盘）**：runner 由 `20261209`（`buildid=27263902`）更新至 `20261221`（`buildid=27566432`，`version` 文件 `1797844437 experimental-11.0-20261221-x86_64`；当前 `appmanifest_1493710.acf` 为 `StateFlags=4`、`ScheduledAutoUpdate=0`）。**同 `11.0` 普通更新确实没有洗掉普通文件补丁或 `user.reg`**：更新后实测两个补丁 sha 仍为 `e9e10140…` / `e8c5382b…`，`mscms.dll`/`icuuc.dll` 完好，`"wintab32"="native"` 仍在（第 5 章机制结论成立）。当晚启动失败是 LO 分号引号问题，已用 `user.reg` 加 `"mscms"="native"` 兜底修好（见顶部追加提示与附录 G）；更新后随手跑一次只读 `status` 核对即可。**仍然千万不要在 Steam「属性 → 兼容性」里手动强制切到旧版 Proton 或旧 GE-Proton（例如从 11.x 降到 10.x/更早）**：同 prefix 降级 `major.minor` 会触发 `remove_tracked_files()`，删掉 `user.reg`（连 `"wintab32"="native"` 与新加的 `"mscms"="native"` 一起丢）、`mscms.dll`、`wintab32.dll` 并触发 `copy_pfx()` 重建。万一误降级，按 [第 5.4 节恢复 SOP](#54-误降级后的完整恢复-sop) 恢复。
2. **`/home` 磁盘只剩 2.7 GB 可用（`df -h` `Use%` 100%）**：不要新建 Proton prefix、不要把 runner 复制到 `compatibilitytools.d`（实测 `Proton - Experimental` 一个目录就占 **1.5 GB**，会吃掉过半剩余空间，且锁旧版反而诱导同 prefix 降级风险）。
3. **运维工具 4 个文件必须放在同一目录一起用**（`outputs/` 里已经放好，`.sh` 内部调用同目录 `hsj_tool.py`，只单独拷 `.sh` 会找不到 Python 脚本而安全失败）。`status` 随时只读可跑；**其余所有写命令（`set-*`、`rollback`、`reapply`）统一建议先完全退出画世界 Pro 并退出 Steam 客户端再执行**（工具自身也按命令做了进程守卫，见 6.2）。

### 1.5 四个工具入口与 3 分钟验收速引

- 运维主脚本：[hsj_tool.py](../../tools/hsj_tool.py)（sha256 `5689bd40db10373120f2f843f0a3a46a57b9b4c4b53e24010ab271a67cb47d2b`；20:36 相对前版 `399e0953…` 等行号仅改 8 行修复分号引号与 `status` 检查，行数仍为 1256 行）
- 状态与开关包装：[画世界-状态与切换.sh](../../tools/画世界-状态与切换.sh)（无参数 = `status`，带参数原样透传）
- 一键回滚包装：[画世界-一键回滚.sh](../../tools/画世界-一键回滚.sh)（调用 `rollback` 并透传参数）
- 诊断包收集包装：[画世界-收集诊断信息.sh](../../tools/画世界-收集诊断信息.sh)（调用 `diag` 并透传输出目录）

**3 分钟真机验收速引（板子当前已在线：`lsusb` 实测 `056a:037a Wacom CTL-472`）**：先跑上面无参 `status` 确认哈希与 `api='1'` → 从 Steam 正常启动画世界 Pro → 打开画布做 20 次落笔抬笔、快速甩笔折线/转圈、悬停跟笔、按住笔尖再按/松侧键、拔插一次 USB 等约 1 秒恢复、连续画 10–15 分钟看有无花屏/色块/残影。完整步骤与异常取证流程见第 7 章。

---

## 2. 安全红线、验证范围与诚实披露

### 2.1 全程遵守的安全红线【实锤】

- **真实桌面与显示服务器零干扰**：未在 `:0`、`:1` 或 gdm 的 `:1024/:1025` 弹窗、移动光标、`SetCursorPos`、注入点击/按键、`select` 输入或 grab 设备。对 `:0` 只做了：只读 `xinput` / `ListInputDevices`（以及 `OpenDevice` 后立即 `CloseDevice`）检查，以及对生产 helper `.so` 的只读探针（只调 `Load`/`GetSelectedDevice`/`Shutdown`，不跑 `BeginEvents` 事件订阅）。
- **所有 Wine/GUI/线级畸形回复测试全部在自建隔离环境完成**：使用一次性 Xvfb（`:94`、`:95`、`:97`）和私有假 X server Unix socket（`:193`、`:194`、`:196`）。截至本报告交付前，全部子代理均为 `completed`，`pgrep -a Xvfb` 为空，所有测试 X lock/socket 均不存在。
- **不碰输入注入与内核态**：未使用 `uinput`、未开启 OpenTabletDriver（OTD）接管设备。
- **进程与文件保护**：真实 `steam` 客户端保持未运行；清理测试进程前核对 `/proc/<pid>/cmdline` 与归属，清理临时文件使用 Python `Path.unlink`/`shutil.rmtree`/`os.replace`，全程未执行 shell 删除命令；未 `git commit`。
  - 顺带说明一个重要细节：真实画世界主进程运行起来后，Qt/引擎会把主线程 `/proc/<pid>/comm` 从 `hsjpro.exe` 改成 **`Mb108UiThread`**。因此判断进程归属要看 `maps` 里的 `hsjpro.exe` 镜像映射与 `compatdata/4071422257`/`cwd`，不能只看 `comm`。工具 `app_running()` 已按这一点修复（见 6.3）。
- **配置与隐私保护**：
  - 从不整份覆盖 `shortcuts.vdf`、`user.reg`、`hsjpro.ini`、`settings.ini`；从不把 `hsjpro.ini.orig` 写回当前 `hsjpro.ini` 洗 token；从不触碰 `settings.ini` 与 `drafts/` 画稿目录。
  - 写文件一律先备份、预检通过后临时文件 + `os.replace` 原子写；若目标是符号链接只替换链接本身，**绝不写穿共享 Proton 目录文件**（已在沙盒专项测试验证）。
  - 含 token 的 `hsjpro.ini` 备份权限 `0600`，备份根目录 `B=outputs/backup-20261223-153226` 权限 `0700`；报告与 `diag` 均不输出真实 `user=` 值、JWT 或 `dictEncryptedSecret`（`diag` 的金丝雀实测 0 泄露）。

### 2.2 测试侧诚实披露（读附录数据前要知道的 3 件事）

1. **附录 D 早期日志目录污染事故（已披露并恢复）**：D 在矩阵中途曾因 `meta_env` 携带旧 `T1_LOG_DIR`/`T1_DLL_PATH`，导致 6 个 `t1x` 运行顺序写入 5 个 `t1m_p_*` 目录。D 在附录 D §4 完整披露并恢复了现场。本文引用 v1/v2 对照数据时，一律采用报告标明归属正确、经 `dll_sha_match=True`/`output_valid=True` 校验的 `*_clean`、`t2v2_*` 与 `final/` 冻结二进制对应项。D 工作目录里的 `work/agent-d-verify/final/wintab32.dll` 保持 v1（`b00ec1ce…`）是刻意保留的对照基线，**生产 prefix 与 `outputs/` 备份里部署的都是 v2 `e9e10140…`**。
2. **附录 A（A2）的两处口径说明**：A2 报告 §11.2 诚实记录了测试代码自身的若干次修正（均非被测 helper 代码 bug）；另外 A2 §12 把「真机硬件 Prox 投递、物理 USB 拔插、真实压感曲线」写成「由主控生产冒烟确认/验证」是乐观假设——主控冒烟在无物理板的 Xvfb `:94` 上跑，**这些项目仍属【待验证】**，已在附录 A 顶部补充说明中正式纠偏。
3. **历史中间日志取舍**：`work/main/helper-v3-build/logs/` 下的 `qds_v3_case_*.log` 与 `units_asan_v3.log` 是早期误把 A2 v2 源码编进测试目标的污染日志，**不引用**；v3 的正确证据是 `qds_oob_v3_full_local.log` 等 `*_full_local.log` 与主控 `v4_wire_results.json`（v3 与 v4 的 QDS 代码逐字节一致），而最终定论全部以 v4 上的全新回归日志为准。

---

## 3. 问题 1：启动「看脸」数位板异常与运行期笔流异常

### 3.0 分层根因总览：不是一个开关坏了，而是四层因素叠加

附录 B 的一个重要发现是：日志里每次启动都打印 `TabletInputManager ... activeApi= 1 success= true`，**不能证明压感或数位板路由正常**。反汇编 `TabletInputManager::initialize/applyApi`（`hsjpro.exe` `0x1401a0e80`/`0x1401a0790`）显示，这个 `success` 只是通过 Qt QPA `QWindowsApplication` vtable `+0x38/+0x40` 切换布尔开关并立即回读一致，**根本不检查 WinTab `WTOpenW` 是否真正收到压力包**（【实锤】）。历史日志里的触控异常表现为两种截然不同形态（【实锤】）：

- **形态 A：笔退化成鼠标**。`stylus press` 归零或极少，取而代之的是 `【HsjPaintView】 ... 鼠标按下 LeftButton/RightButton`；右键变成 `pickcolor-begin right=true`（右键吸色），压感为 0 或固定。典型如 run 8（10-20 `23:14:56` 切 `api=1` 后，`activeApi=1 success=true` 但 `stylus=0`、左键鼠 77、右键鼠 5）与 run 59 中段持续约 47 秒的「笔变鼠标」窗。
- **形态 B：Stylus 事件到了 Qt，但压力贴 0/1**。典型 run 14：`device="wintab"` 的 `stylus press` 正常出现（`mouse=0`），但内置检测器连续报 `HsjPaintView.cpp:1036 [StylusPressure] no pressure data ... samples=40/44/52 distance=1024.8/1659.03/1859.65 device="wintab"`，满 3 次发出 `stylusPressureUnavailable()`。

同时，历史时间线证明两件事（【实锤】，详见 [附录 B](审计附录/附录B-历史日志与触控异常时间线审计.md)）：

1. **Proton 自带 WinTab 在这台机器 + Qt 组合下本来就不顶用**：原 Wine `wintab32.dll` 对 Qt 的 `HWND_MESSAGE` 消息窗口不给压力包却 `WTOpen` 成功。10-21 `11:46:53`（run 13）装入 XWinTab v0.5.0 后，用户 `11:47:16` 明确确认「会，真实压感正常了」。所以不能把数位板退回 Proton builtin `db35e6fe…`（见 3.5 对该 DLL 测试数据的解读）。
2. **你从未在 UI 手动乱切过数位板 API**：全部日志 `preferenceChanged` 0 次，除最初 `savedApi=-1` 外 `api` 全为 `1`；10-21 晚的「侧键实验版」当时已按你的要求回滚（当前 `hsjpro.ini` 无 `[XWinTab]` 侧键实验配置残留，XWinTab v0.5.0 原版状态在基线时已确认）。但 XWinTab 原版及其首版魔改补丁仍有下述代码缺陷，解释为什么「压感大部分时候好、偶尔看脸坏 / 中途变鼠标 / 跳点」。

把本次定位到的四层因素按权重排开：

| 层 | 组件与位置 | 缺陷本质 | 与现象的关系 | 修复载体 |
| --- | --- | --- | --- | --- |
| **L1** | 原生 helper v1 选设备 `check_device` | `input_itr.rem`（剩余 class **条数**）误比 `sizeof` **字节数** | **「启动看脸」选不到真笔的直接代码级根因**：`Load()=1` 但选设备失败/回退，取决于 stylus 在 `ListInputDevices` 的排布与其后尾随 class 条数 | **helper v2 修起，最终 v4 `e8c5382b…`** |
| **L2** | PE `wintab32.dll` v1（`b00ec1ce…`） | ① 队列外全局光标同步标志被积压旧 normal 包抢走；② `pkTime` 同 ms 强制 `last+1` 造成未来时间漂移；③ `WTPacketsPeek` 与 `WTPacketsGet` 截断规则不一致（另上游原版还有跨 prox 混弹、侧键污染、断连不重连等更严重问题） | 运行时笔跳点、瞬移、粘光标（Qt 判进 `MouseMode` 锁住 `mouseLocation`）、时间戳失序/延迟感、启动或 Proximity 转换瞬间异常 | **PE v2 `e9e10140…`** |
| **L3** | 原生 helper v2/v3 的 `QueryDeviceState` 与 `OpenDevice` reply 解析 | 信任畸形回复的 `num_classes`/长度字段，libxcb 迭代器步长与精确堆分配边界不一致 → 堆越界读与非原子部分状态改写 | **与用户现网「看脸」无因果关系**（正常 Xorg/XWayland 回复自洽不触发）；属于恶意/异常 X server 或 X 代理下的崩溃/状态污染纵深防御缺口 | **QDS 在 v3 修、OpenDevice 在 v4 修（v4 全闭环）** |
| **L4** | X11 核心鼠标流与 WinTab 双路并存、XWayland 事件模型、Qt QPA 路由 | WinTab 包流一旦断档/乱序或 `pkButtons` 异常，Qt 与画世界回退核心鼠标事件；XWayland 下 Proximity 行为与原生 X 有差异 | 形态 A（笔变鼠标/右键吸色）与运行期偶发抖动的上层放大器 | 通过 L1/L2 稳定 WinTab 流 + 保守按键映射缓解；残留边界见 3.6 |

### 3.1 【实锤】L1：原生 helper `input_itr.rem` 单位错误——「启动看脸」的直接根因

#### 机制与反汇编证据

- libxcb 的 `xcb_input_input_info_next`（`libxcb-xinput.so.0` 偏移 `0xe9f0`）在 `0xea04` 调 `input_info_sizeof` 计算**字节步长**推进 `it.data`，但在 `0xea09` 用 `subl $0x1, 0x8(%rbx)` 把迭代器的 `rem` 字段**每次减 1**——即 `rem` 是**剩余 class 记录条数**，不是剩余字节数。
- 首版补丁 helper v1（`295f0c2a5e2c9ac36d464f502d1c5d095868501adae6464ff4b695a676308175`）的 `check_device` 却按旧 libxcb 惯性思维写成了 `rem < sizeof(...)`（KeyInfo 阈值 8、ButtonInfo 阈值 4、ValuatorInfo 阈值 8）做边界保护。
- 对 `[ButtonInfo, ValuatorInfo]` 的 stylus，走到 `ValuatorInfo` 时若其后还有 `R_after` 条尾随 class 记录，则当前 `rem = R_after + 1`。`rem < 8` 意味着 **`R_after <= 6`（即后面少于 7 条 class）就拒绝这块笔**。

#### 最小复现与真机交叉印证

- **v1 最小复现（7/7 复现）**：构造合法 stylus 位于 `ButtonInfo`+`ValuatorInfo` 且改变尾随 class 数 `R_after`：在 `R_after = 0..6` 时 `ValuatorInfo` 处 `rem = 1..7`，**7/7 全部漏选 stylus（`selected stylus=0`）**；`R_after >= 7` 才选中。程序汇总输出 `bug1_rem_misuse_reproduced=1`（存档日志 `work/agent-a2-verify/v1-archive/logs/bug_minimal_repro_v1.log`；ASan/UBSan 干净，证明这是纯逻辑 bug 而非内存破坏，三元返回码 `rc=2` 是测试程序刻意设计不是崩溃）。
- **真机 `:0` 只读实测命中**：v1 下你的 CTL-472（`056a:037a`）对应 XI1 设备 `xwayland-tablet stylus:14`（XInput `id=10`）排在第 9 个设备，轮到它的 `ValuatorInfo` 时 **`rem=5 < 8`**，直接 `return 0` 拒选——外部表现正是 **`Load()=1`（helper 加载成功）但 `GetSelectedDevice()=NULL`（没有绑定笔设备）**。设备枚举顺序、USB 接入顺序、系统里其他输入设备 class 数量的任何变化，都会改变 `rem`，这就是「看脸」的来源。
- **修复后真机实测**：修复 `rem` 后直到最终生产 v4 `e8c5382b…`，对生产 `P/drive_c/windows/system32/XWinTabHelper.dll.so` 真机 `:0` 只读探针**连续两轮**结果一致：
  - `Load()=1 selected=non-NULL`
  - `id=10 nButtons=9 hasTilt=1`
  - `xAxis=[0,262143] res=10000`，`yAxis=[0,262143] res=10000`
  - `pressureAxis=[0,65535] res=1`
  - `Shutdown()=1`，rc=0，stderr 空（存档日志 `work/main/real_device_probe/final_deployed_prod_v4_probe.log`）。

#### v4 修复的精确口径与边界（已验证）

- `xi1_input_info_stride`（v4 源码 `XWinTabHelper.c:612–623`）：Key 记录 8B、Button 记录 4B、Valuator 记录 `8 + 12*axes_len` B，未知 `class_id` 返回 0 直接 fail-closed；`rem` 只判 `>0` 并按记录条数 `-1`。
- `check_devices` 先在 libxcb 精确分配大小 `32 + 4*r->length` 内用纯整数偏移预校验全部 class 记录与紧凑名字（`1+len` 步长、无逐项对齐填充）后才调 `check_device`；`nButtons<=32` 截断、`device_use` 限 2/3/4、`device_id` 限 1..127、`axes_len>=3`。
- **多 chunk Valuator 保护**：X server `CopySwapValuatorClass` 按 `VPC=20` 把轴拆块序列化；helper 只保留**第一个** `ButtonInfo` 和**第一个** `ValuatorInfo`，防止尾部 chunk 覆盖 X/Y/压力范围。实测 23 轴设备拆成 20+3 块时保留首块（`axisCount=20`、压力 `257..8191`、X/Y 物理范围正确），不被第二块（`axisCount=6`）覆盖。
- **65/65 排布全过 + 10 万畸形 fuzz**：`pre_kbd 0..4 × trailing_kbd 0..12`（含 stylus 严格排在最后一位、`trailing=0`）共 **65/65** 组合全部选中 `id=14`；过去必拒的「stylus 后只尾随 1 条 4B ButtonInfo（`rem=2`）」也通过。10 万次精确紧凑分配畸形/截断 `ListInputDevices` fuzz 全部 fail-closed 或合法选中（`accepted=1108`），0 ASan/UBSan/LSan。
- **Pass 1 恒回退 Pass 2 是无害冗余（不是 bug，不用改）**：XI1 `ListInputDevices` 的 `CopySwapClasses`（Xserver `Xi/listdev.c:270–287`）只序列化 Key(0)/Button(1)/Valuator(2)，**永不序列化 `ProximityClass(4)`**。因此 helper 内 `require_prox=1` 的 Pass 1 恒不命中、自动回退 `require_prox=0` 的 Pass 2。两次扫描**共用同一份 `dev_list_reply` 内存缓冲**，没有额外 X server 网络往返，开销可忽略。真正的 Proximity 事件订阅是在 `OpenDevice` 之后由 `get_event_classes` 按服务器返回的 class 列表生成（Xserver `Xi/opendev.c:131–134` 会检查设备 `dev->proximity` 并返回 Proximity 类）——所以**不缺 Proximity 订阅**。
- **`XWINTAB_DEVICE` 环境变量**：语义是**区分大小写的完整设备全名精确匹配**（`strncmp` 且长度相等，非子串）。实测 `Wacom Intuos Stylus` 选中，`wacom intuos stylus`（小写）和 `Stylus`（子串）都返回未选中（`-1`/`NULL`）。不设它时 helper 自动排除 eraser/mouse、优先选 stylus/pen，换板子或多设备时最稳。**默认建议不设**（当前 LO 里也没有设它）。
- **协议细节边界**：`device_id` 线上字节的 bit7（`0x80`）在 XI1 里是 `MORE_EVENTS` 标志，因此 helper 对 `event->device_id` 用 `& 0x7f` 取设备号、用 `& 0x80` 判 `MORE_EVENTS` 是正确的；`detail` 只接受 `1..32`（`detail=0` 或 `33..255` 不产生移位 UB，已实测通过）。

### 3.2 【实锤】L3（顺手加固）：Helper QDS 与 OpenDevice 回复解析越界读（v2/v3 → v4）

> **定性先说清**：这两处是**纵深防御（defense in depth）加固**，不是「启动看脸」的根因。正常 Xorg/XWayland 会生成自洽回复，不会触发。触发前提是异常/恶意的 X server、X 代理（如某些转发/嵌套 X 服务器）或回复被截断篡改。加固它们是为了封死「Wine 进程因 helper 解析 reply 越界读而 SIGSEGV 崩溃或状态被部分污染」这一层隐患。二者都是**纯越界读、无越界写**。

#### A. `QueryDeviceState`（QDS，v2 有缺陷 → v3 修复 → v4 保持逐字节不变）

**libxcb 反汇编证据**（`libxcb-xinput.so.0`）：
- `xcb_input_input_state_next`（`0x12cc0`）每步调用 `xcb_input_input_state_sizeof`（`0x12c90`）→ `input_state_data_sizeof`（`0x12c50`）→ `input_state_data_unpack`（`0x12bc0`）往一个 **96 字节栈缓冲**解包：KEY(0)/BUTTON(1) 用 `movdqu` 一次直接拷贝 32B 位图、合计解包返回 34B，而 `sizeof` 在 `0x12ca5` `add $0x2,%eax` 后得到线步长 **36B**——**即使记录本身已被截断，`next` 为算步长调用的 `data_unpack` 也会先把 34B 从堆块里读出来（越界读发生在推进之前）**。
- VALUATOR(2) 的 `data_sizeof` 为 `2+4*num_valuators`（`num_valuators` 读记录第 3 字节 `p[2]`），`sizeof = 4+4*nv`；未知 `class_id`（如 `>=3`）返回 `-2` → `sizeof` 得 **0（步长 0）**。
- `next` 每步执行 `subl $1, 0x8(%rbx)`（`0x12cd9`）把 `it.rem` 减 1，但 **`it.data` 永远不会被置成 `NULL`**。因此 v2 写的 `for (c=0; c<num_classes && it.data; ...)` 在畸形 `num_classes`/`length` 下：遇到未知类会原地踏步空转/错读，遇到截断记录会越界读，而且边读边写 `g_buttonsState`/`g_axisCache` 造成**非原子部分更新**。（早期用大缓冲测试没暴露，是因为 malloc 块远大于 `32+4*length`；改成精确 `malloc(32+4*length)` 后立即稳定 ASan 越界。）

**v3/v4 修法**（v4 源码 `XWinTabHelper.c:138–211`）：
- 完全不调用 libxcb `input_state_next`/`classes_iterator`，自己实现纯整数步长 `xi1_input_state_stride`：KEY(0)/BUTTON(1)=36B、VALUATOR(2)=`4+4*p[2]`、其他一律 0。QDS 合法类只有 0/1/2（接近感应状态由 ValuatorState `mode` 字段的 `OUT_OF_PROXIMITY` 位表达，没有单独的 Proximity 状态类）。
- **两遍扫描保证原子性**：第一遍（`:167–174`）从 `pos=32` 起对全部 `num_classes` 条记录做预校验，每步先查 `total_bytes - pos >= 4`，再查 `stride != 0 && stride <= total_bytes - pos`（`total_bytes = 32 + 4*reply->length`）；**任何一条不满足立即 `return`，此时尚未写任何全局状态**。第二遍（`:178–211`）才按同一游标应用 Button（`num_buttons` cap 32，沿用 `b=1..nb` 映射 `1<<(b-1)` 的既有约定）与 Valuator（内层 `j` 循环的 `break` 只是单条记录内轴数达到 `min(axisCount, MAX_AXES)` 上限的正常截断，不影响后续 class 继续处理）。
- **活性语义保留**：`query_device_state_sync`（`:216–240`）逻辑未改——只要从 X server 收到 reply（`err==NULL && reply!=NULL`），即使内容畸形被 helper 拒用状态，仍刷新 `g_lastStateQueryMs` 并返回 `ok=1`，避免把「回复格式异常」误判成「X server 死了 / USB 拔了」而触发断连重连风暴。

**实测对照（真实 `libxcb` 线级 socket + 紧凑 malloc ASan）**：

| 测试 | v2 | v3（`b8ccdda7…`） | **v4（`e8c5382b…`，生产版）** |
| --- | --- | --- | --- |
| 紧凑 malloc 最小复现（`malloc(32+4*length)`） | v2：case 0..3（精确分配 32/40/68/72 B）**4/4 ASan `heap-buffer-overflow`**（`child_exit=23`，行号 `v2:138/148/161`）；v2 线级 mode 4（前合法 Button + 后未知类 9）把 `buttonsState` 从初值改成 `0x6`（`VERDICT FAIL`，非原子部分应用） | `oob_cases_caught_by_asan=0/4`，阳性对照干净 | **`oob_cases_caught_by_asan=0/4 positive_control_clean=1`**（case 0..3 `child_exit=0`，case 4 合法对照 `buttonsState=0x2`；5 个子进程 ASan stderr 全 0B） |
| A2 线级 PoC（零 mock，真 `libxcb` 从私有 socket `:193` 读回复并自行分配，`detect_leaks=1`） | v2 mode 0/1/5 均 `rc=23` ASan OOB；mode 4 非原子改写 `buttonsState=0x6` FAIL | v3 全 PASS（与 v4 代码相同） | **v4 mode 0..5 全部 `rc=0`、`MODE n VERDICT PASS`、0 泄漏**：畸形 mode 0/1/4/5 全部 `qds_sync_ok=1` 且 `btn_same=1, cache_same=1`；合法 mode 2（`length=9` 恰好 36B ButtonState）精确更新 `buttonsState=0x6`；合法 mode 3（`length=7` 恰好 28B、nv=6 的 ValuatorState）精确写入 `{101,202,303,404,505,606}` 且第 6 轴之后哨兵不变、`buttonsState` 不变 |
| 主控独立线级 PoC（另一套 7 场景脚本） | v2 mode 0/1/3/5（分配 32/40/68/72B）4 组 ASan OOB；mode 6 非原子部分更新把 `0x12345678` 改成 `0x2` | 7 场景全 rc=0，合法精确更新、5 组畸形（含截断 Valuator、未知类）全原子拒绝且 `ok=1` | v4 同源码编译复测 7 场景 `all_pass=True`，`detect_leaks=1` 全 rc=0 零泄漏 |
| 紧凑分配参考模型 fuzz | v2 大缓冲 fuzz 掩盖越界且部分更新计数偏高（`changed=189323`） | 30 万同种子计数与 v4 完全相同 | A2 **30 万次**（`seed=0xC0FFEE23`，每次比对 `g_buttonsState` 和全部 256 个 `g_axisCache` 元素）：`valid_applied=139265`（其中 `changed=113901`）、`atomic_fail_closed=160735`（头不足 12288、未知类 110411、步长出界 38036）、合法零类 9648、**`mismatches=0`**。主控另跑 **100 万次**紧凑分配 fuzz：合法 583,609 例与独立参考模型 100% 一致、畸形 416,391 例 100% 原子拒绝，0 ASan/UBSan/LSan |

另外 v4 单元测试里对 `handle_event` 跑了 25 万个随机 128B 包（固定种子 `0x20261223`）0 sanitizer 错误，对 libxcb 事件包释放跑了 10,000 个包（5,000 个 X Error + 5,000 个 core ClientMessage）确认 0 泄漏，20 万大缓冲 QDS 随机回复 `changed=74949`（比 v2 的 `189323` 少，正是未知类不再部分改写状态的预期结果）。

#### B. `OpenDevice` 的 `get_event_classes`（v3 仍有越界读面 → v4 修复）

- **根因【实锤】**：`OpenDevice` 返回的 `xcb_input_input_class_info_t` **每条只有 2 字节**（`class_id` @0、`event_type_base` @1），libxcb 为回复精确 `malloc(32 + 4*reply->length)` 字节；但 `xcb_input_open_device_class_info_length(reply)`（反汇编 `0xf050`：`movzbl 0x8(%rdi),%eax`）直接返回 payload 里未经 `length` 校验的 `num_classes` 字节（0–255）。v3 在 `get_event_classes` 里直接按这个 `num_classes` 循环读 `info[i].class_id`（`v3:502`），一旦 `num_classes > 2*length` 就越出 libxcb 堆块读。
- **v4 修复**（`XWinTabHelper.c:490–499`，是 v3→v4 唯一代码改动，增量补丁 4 行有效守卫）：
  - 位置在既有的 `if (!reply || error) { free(error); free(reply); return 0; }` 之后、读 `info` 之前：
    `num_classes = xcb_input_open_device_class_info_length(reply);`
    若 `num_classes < 0 || (size_t)num_classes > 2u * (size_t)reply->length`，先 `free(reply)` 再 `return 0`（不泄漏 `reply`、不向 `out` 写部分结果、不污染 `conn_err`）。
- **合法回复数学上零误拒【机制推断，已被实测证实】**：合法回复有 `j` 条 2B 记录，共 `2*j` 字节，`length = ceil(j/2)` 个 4B word，恒有 `j <= 2*ceil(j/2)`（`j` 为偶数时恰好取等号）。所以 `num_classes <= 2*length` 对所有合法 X server 回复恒成立。真实 Xvfb `:95` 上设备的 `OpenDevice` 回复恰好 `num_classes=4, length=2`（精确取等号），v4 实测返回 3 个事件类且 100 次完整 `BeginEvents` 零误拒。栈上 `classes[5]` 写入受 `count+1/+2 <= max_classes(5)` 限制，无越界写。

**A2 线级 `od_wire` 同一测试源码编译 v3/v4 对照表**（真 `libxcb` 从 `:193` 分配回复，0 泄漏，`detect_leaks=1`）：

| mode | `length` (4B word) | `num_classes` | 精确分配 | 场景内容 | v3（`b8ccdda7…`） | **v4（`e8c5382b…`）** |
| --- | ---: | ---: | ---: | --- | --- | --- |
| 0 | 1 | 1 | 36B | 合法 Button | rc=0 `n=2 out=[1605,1606,0,0,0]` | rc=0 `n=2 out=[1605,1606,0,0,0]`（一致） |
| 1 | 0 | 1 | **32B** | 无 class 数据却冒称 1 类 | **rc=23 ASan `heap-buffer-overflow` READ**（32B 区后 0 字节处，`v3:502`，分配栈含 `xcb_wait_for_reply`） | **rc=0 `n=0 out=[0,0,0,0,0] conn_err=0`** |
| 2 | 1 | 40 | **36B** | 4B 数据区冒称 40 类 | **rc=23 ASan `heap-buffer-overflow`**（36B 区后 0 字节处） | **rc=0 `n=0 out=[0,0,0,0,0] conn_err=0`** |
| 3 | 2 | 4 | 40B | 合法 4 类（Button/Valuator/Prox/其他） | rc=0 `n=5 out=[1605,1606,1607,1610,1611]` | rc=0 `n=5 out=[1605,1606,1607,1610,1611]`（一致） |
| 4 | 1 | 2 | 36B | **临界相等** `num_classes == 2*length`（Button+Valuator） | rc=0 `n=3 out=[1605,1606,1607,0,0]` | rc=0 `n=3 out=[1605,1606,1607,0,0]`（紧边界不误拒） |
| 5 | 1 | 3 | 36B | **刚超 1 条** `num_classes == 2*length+1` | **rc=23 ASan `heap-buffer-overflow`**（36B 区后 0 字节处） | **rc=0 `n=0`（原子拒绝，输出全 0）** |

- 紧凑 malloc fork 复现同样闭环：v3 `oob_cases_caught_by_asan=2/2`（case 0/1 `child_exit=23`）→ v4 **`0/2`**（case 0/1 `child_exit=0` 返回 `n=0`，case 2 合法对照 `n=5` 正确，子进程 ASan stderr 全 0B）。主控另一套独立 OD 线级 PoC（`work/main/od-wire-ab/`）也独立复现 v3 mode 1/2 `rc=23` OOB、v4 干净 `n=0` 且合法 mode 0 与 `num_classes==2*length` 紧边界 mode 输出与 v3 完全一致。
- 触发位置说明：v3 的越界读最坏后果是在非 ASan 构建下多读越界最多约 508B（255 条 × 2B 减去余量），导致异常订阅 mask 或跨页 SIGSEGV（DoS），**不会越界写内存**；触发点仅在每次 `BeginEvents`（连接/断线重连）执行一次。

### 3.3 Helper v4 其余实测：事件矩阵、断连/冻结、容器 glibc 边界

以下均在 v4 `e8c5382b…` 上实测通过（【实锤】，完整数据见 [附录 A](审计附录/附录A-原生Helper测试与内存安全验证.md)）：

- **笔画与按键合成矩阵（`units_asan_v4.log` 全 `[OK]`）**：完整 6 轴笔画（含压力非零 `pmin=257/pmax=8191`、chained/immediate ProxIn、3 chunk 乱序 ButtonPress、侧键 detail=2/3 带/不带 `MORE`、笔尖松开时侧键位仍在等）精确断言通过；XWayland stylus 模型（不发 ProxIn/Out）下悬停压力在笔尖位（bit0）置位前被门控在 `pmin`（贴最小值/零压感，不向 Qt 报非零悬停压力）、落笔与抬笔转换正确；`detail=0` 与 `detail=33..255` 0 UBSan 移位错误；`first_valuator`（6..255）× `num_valuators`（0..255）越界轴缓存索引 100% 不触碰；15ms pending 超时只 emit 恰好 1 次；150ms 状态核对限流与 2000ms 活性探测精确（无效设备 `id=99` 触发 1 次 QDS 后 `CheckEvents` 返回 0 作为 USB 拔出信号，`Shutdown` 干净）。
- **真实 Xvfb `:95` E2E（ASan+UBSan+LSan `detect_leaks=1`）**：无 stylus 设备时 100 次 `Load/GetSelectedDevice/Shutdown` 全 `Load=1 selected=NULL` 且文件描述符 `4→4`（delta=0）；`DISPLAY=:93`（不存在 server）连测 20 次 `Load()` 全返回 0 且失败 fd 全部关闭（FD `4→4`）；`XWINTAB_DEVICE` 对 `'Xvfb mouse'`（`axes_len=2<3`）、小写错名、主指针（`use=0`）全部正确拒绝；手动绑定虚拟设备 `id=6` 后 `get_event_classes` 真实返回 `count=3`（`1605/1606/1607` 即 ButtonPress/Release/MotionNotify 加 `(dev<<8)`）；`axisCount=1/0` 时坐标/压力/倾斜零投影保护精确；100 次完整 `Load → bind id=6 → BeginEvents → Shutdown` 循环 FD 始终 `4→4`。
- **断连、重连与 `SIGSTOP` 冻结（`disconnect_summary_v4.json`，全 `rc=0`、0 泄漏）**：
  - **场景 A（杀 X server 后重启）**：首次检出断线 **9.1ms**，首次 `Shutdown` 0ms；重启后 **672.3ms** 完成重连（杀服后累计 2013.1ms）；二次杀服 **7.4ms** 检出，worker 在预算内退出（worker 总退出等待 2ms，`pthread_join` 0ms）。
  - **场景 B（`SIGSTOP` 冻死 X server，模拟进程假死不退出）**：阻塞 XCB 读不会被唤醒（400ms 内 `CheckEvents` 增量 0，符合预期）；`WTClose` 等 **5001ms** 预算超时后**安全拒绝释放内存返回失败（防止 worker 仍在用时发生 UAF 释放后使用）**，join 记录 `ok_in_budget=0`、`worker_total_exit_wait_ms=5016`；随后对假死 server 发 `SIGKILL`，**31.3ms** 内阻塞解开并退出（另一次早期版本机制复测杀服后 22.9ms 解开）。这条是**有意设计的安全底线**：宁可 `WTClose` 超时也不冒释放后使用的风险。
  - **场景 C（测试末段直接杀服）**：**9.5ms** 检出断线，`Shutdown` 0ms，worker 4ms 内退出，`rc=0`。
- **ABI 与加载环境边界**：
  - `sizeof(DeviceInfo)=48`、`offsetof(pressureAxis)=28`、`nButtons` 偏移 40、`hasTilt` 偏移 44 与 PE 侧 ABI 匹配；5 个 Wine spec 导出 `Load`/`GetSelectedDevice`/`BeginEvents`/`CheckEvents`/`Shutdown` 齐全（`__wine_init_so_dll` 是 ELF `LOCAL` 自包含函数，不依赖外部 `ntdll` 符号）。
  - 最低 glibc 要求精确为 **glibc ≥ 2.34**（引用 `dladdr1@GLIBC_2.34`）。
  - **已实测可加载**：宿主机 glibc 2.39 `dlopen(RTLD_NOW)` + 5 个 `dlsym` PASS；当前 Proton 实际使用的 **`SteamLinuxRuntime_4` 容器（glibc 2.41）** 对构建目录产物和**生产 prefix 里实际部署路径的 `.so` 文件本身**直接 `dlopen`（`RTLD_NOW` 与 `RTLD_LAZY`）及 5 个 `dlsym` 均 PASS、`ldd` 无缺失（A2 日志 `dlopen_prod_prefix_v4.log` 中 `C_LOADER_RESULT PASS`）；`RTLD_NOW|LOCAL` 与 `RTLD_LAZY|LOCAL` 均 PASS。最终隔离冒烟里 Wine `loaddll` 与 helper hardened 日志也再次证明生产 v4 `.so` 在 SLR4 + Proton 容器内真实加载成功。
  - **不能裸加载的环境【实锤】**：sniper / soldier 平台自带的原始 sysroot glibc **2.31** loader 不能绕开容器直接 `dlopen` 这个 helper（`NOW` 与 `LAZY` 都精确报 `version 'GLIBC_2.34' not found`，同环境阳性对照 2.31 版 `libxcb`/`libxcb-xinput` 加载成功）。在正常 Proton `run` 流程里走 SLR4 容器（glibc 2.41），不碰这个边界。

### 3.4 【实锤】L2：PE `wintab32.dll` 为什么从上游原版一路改到 v2

#### 上游 / 任务前原版 XWinTab 的致命缺陷（D 真 Qt 状态机 harness 实测）

先明确基线：你 prefix 里任务前的 `wintab32.dll`（`80d415cb…`）是 **XWinTab v0.5.0 官方原版**，`XWinTabHelper.dll.so`（`359a26ba…`）是它的配套 helper。它让压感在 10-21 第一次工作起来（用户原话「真实压感正常了」），但 D 用真 Qt `QWindowsTabletSupport` 状态机 harness（在隔离 Xvfb `:97` 上用可控 mock helper 注入确定事件序列）对照上游重编 `8ba12b36…`、原版 `80d415cb…`、PE v1 `b00ec1ce…` 与 PE v2 `e9e10140…`，实测原版/上游存在以下硬伤（【实锤】，详见 [附录 D](审计附录/附录D-WinTab与Qt状态机场景验证报告.md)）：

| 缺陷 | 原版 `80d415cb…` / 上游 `8ba12b36…` 实测表现 | 后果 |
| --- | --- | --- |
| `WTPacketsPeek` 未定义行为（UB） | Peek 必崩（进程 `rc=5`）；独立静态探针 `unit_peek_only` 抓到 `Peek(128)=64` 而 `Get(128)=0`（`peek_get_match` 单向漏检） | 任何调用 Peek 的客户端直接异常 |
| Proximity 与普通包混弹/混队列 | 普通流里混入 `proxOut`（storm `outE=72/73`），prox 包驱逐/穿插导致批次错乱 | Qt 在 `translateTabletProximityEvent` 里 `WTPacketsGet(1)` 拿到错误包，prox 状态机错乱 |
| `MouseMode` 频繁误判 | storm Press 自坐标匹配仅 **0/348**，笔一进 `MouseMode` 就锁在鼠标位置 | 笔瞬移、跳点、画不上线、粘鼠标 |
| 侧键污染 WinTab 按键位 | `pkNot01=528`（出现非 0/1 的按键位组合），物理笔画配对 P/R 变成 **348/282 不配对** | 一笔画一半被截断、残留按键状态、右键吸色干扰 |
| `WTEnable` 开关后残留状态 | `enable_toggle` `reenable_pd_nonzero_count=43/65`，`leaveWithButtons=21` | 重新启用后 `pointData.state` 非零（卡压感/卡按键） |
| 断连后 worker 直接退线程不重连 | 上游 `gt_begin_count=1`：`CheckEvents` 返回 0 直接退出事件线程、不重连，末态 `pd.state=1` 卡死 | X server 重启或瞬断后必须重启画世界 |
| 热插拔失效 | `hp1` 热插拔场景收不到事件（`qtEv=0`） | 拔插 USB 后笔直接失联 |

#### PE v1 补丁（`b00ec1ce…`）已做对的架构改进（PE v2 全部保留）

v1 是在 XWinTab 基础上重写的 WinTab 包队列与事件循环补丁，它解决了一大批基础架构问题（D 实测验证 v1 在这些项上成立，v2 代码保留未回退）：

1. **热插拔 HCTX 重开与断线 worker 事件循环**：设备断开/worker 检测到连接失效后退出事件循环并支持重开 HCTX、断线后重连；v2 在 4 代连续断连/重连测试中 **4 代全部重连成功**，每代 `Press==Release` 配对、末态 `pointData.state=0`（对照上游卡 `pd.state=1`）。
2. **队列原子 push + `PostMessageW` 顺序一致**：压入队列与投递通知配对管理，不跨 Proximity 批次混弹；`WTPacketsGet` 严格按游标 `(nextRead + read) % size` 弹包，prox 包不被普通包驱逐。
3. **pre-leave release（离开前释放）与 `WTEnable(FALSE)` 中断清理**：在禁用、prox 离开或异常中断时主动压入干净的释放包（`buttons=0, pressure=0`）并发 `WT_PROXIMITY` leave 消息，避免笔尖/按键状态卡在按下态；`WTEnable(FALSE)` 清空队列并重置按键状态。
4. **只向 WinTab 包暴露笔尖 bit（`pkButtons` 只含 bit0）**：这是有意的保守取舍，专门防你历史上遇到的两个坑——**防右键吸色**、**防按着笔尖画画时再按/松侧键把笔画截断**。侧键实验版在 10-21 晚引发过问题并回滚，所以 v1/v2 都不把侧键映射进 WinTab `pkButtons`。
5. **与 helper 活性探测配合的断线恢复**：helper 侧有 2s 活性探测与 150ms 限流的状态核对（正常绘画时不产生额外同步 QDS 往返，只在压力/按键不一致时才触发核对），PE worker 配合重开 HCTX 实现断线恢复。

#### PE v1 残留的三个 PE 层缺陷，以及 PE v2（`e9e10140…`）的精确修法

尽管 v1 修好了架构骨架，D 的严格 A/B 抓出 v1 仍有三个直接导致「笔跳点 / 时间戳漂移 / Peek 不一致」的 bug：

**缺陷 ①：光标同步用「队列外全局标志」，被 ProxIn 前积压的旧 normal 包抢走**

- **Qt 侧机制（源码实锤，`qwindowstabletsupport.cpp`）**：
  - Qt 在 `:196` 只 resolve 了 `WTPacketsGet`（**从不 resolve/调用 `WTPacketsPeek`**），`:200` 要求 `wTOpen/wTClose/wTInfo/wTEnable/wTOverlap/wTPacketsGet/wTQueueSizeGet/wTQueueSizeSet` 全部非空才启用。
  - `:472` 收到 `WT_PROXIMITY` 时调 `wTPacketsGet(m_context, 1, ...)` 取 1 个 prox 包，`m_state` 在 `:516` 被设为 `PenProximity`。
  - `:572` 处理普通 `WT_PACKET` 时调 `wTPacketsGet(m_context, TabletPacketQSize, ...)` 批量取包。
  - 关键判定在 `:632–641`（先读源码注释 `:583–588`：Qt 假定数位板驱动在 enter proximity 时会把系统鼠标指针吸附到笔尖位置并保持同步）：
    - `mouseLocation = QWindowsCursor::mousePosition()`；
    - **当且仅当 `m_state == PenProximity` 的那个首包**（`:633`），`m_state` 改为 `PenDown`，并按 `m_mode = (mouseLocation - globalPosF).manhattanLength() > m_absoluteRange ? MouseMode : PenMode` 判定模式——`m_absoluteRange` 在 `:215` 硬编码为 **`20`（像素 Manhattan 距离）**；
    - 紧接着 `:640–641`：**只要 `m_mode == MouseMode`，就把这一包的 `globalPosF` 直接替换成 `mouseLocation`（系统光标位置）**，后续 `m_mode` 一直锁在 `MouseMode`（直到离开/重置路径）。
  - 此外 `:609–610` `buttons = convertTabletButtons(packet.pkButtons, ...)`（映射表见 `:462–466` 与 `:523–540`：逻辑键 `0x1/0x2/0x4` 经 `CSR_SYSBTNMAP` 映射到左/右/中键，其他非零值 fallback 成 `Qt::LeftButton`），`:653–656` `pressureNew` 只有在 **`packet.pkButtons` 非零**且设备类型为 Pen/Eraser 时才取 `scalePressure(pkNormalPressure)`，否则压力直接给 `0`。所以 `pkButtons` 的 bit0（笔尖）与坐标同步精度直接决定 Qt 画不画、画在哪、用什么压力。
- **v1 为什么会误判进 `MouseMode`**：v1 用队列外的全局 `syncCursorOnNextNormal` 标志表示「下一个 normal 包要 `SetCursorPos` 同步光标」。worker 线程在生产者侧看到 ProxIn 后把标志置位，但消费者侧队列里**还积压在 ProxIn 之前进来的旧 normal（移动/悬停）包**——这些旧包先被 `WTPacketsGet` 弹出，抢先消费掉全局同步标志（或者 ProxIn 后首包弹出时同步时序已错开）。结果 Qt 处理 Proximity 后首个落笔包时，系统光标不在笔尖位置，而是停在旧鼠标位置或旧 normal 包位置；一旦 `(mouseLocation - globalPosF)` 的 Manhattan 距离 `> 20px`，Qt 就判进 `MouseMode`，把笔尖坐标强行替换为 `mouseLocation`——**这就是「笔跳一下 / 瞬移到鼠标处 / 粘在鼠标位置画」的直接 Qt 机制**。
- **v1 为什么把 `SetCursorPos` 关掉会更糟（排除「读回延迟」假说）**：D 测试了 v1 加 `XWINTAB_NO_CURSOR_SYNC=1`（关闭光标同步）的对照：普通/xway storm 下 `mouseMode` 反而飙到 **1946 / 230** 且出现包冻结；同时空闲探针实测 `SetCursorPos` **200/200 次全部即时生效**（不存在 XWayland `SetCursorPos` 异步读回延迟导致读不到新位置的假说）。说明问题不是「同步光标」本身错了，而是 **v1 同步标志在队列外乱序、同步错了包**。

**缺陷 ②：`pkTime` 同毫秒强制 `lastPkTime + 1` 造成未来时间漂移**

- v1 为了强行保证 `pkTime` 严格递增，在同一毫秒产生多个包时执行 `pkTime = lastPkTime + 1`。在包产生速率远高于 1kHz（风暴测试每秒数万包）时，时间戳每秒「预支」大量未来毫秒：实测 v1 storm 包时间戳最大领先真实时钟 **`maxPkTimeFutureLeadMs` 达 51,755ms（clean 对照）/ 51,872ms（原运行）——即未来漂移 51 秒以上！** Qt 用 `packet.pkTime` 作为 `handleTabletEvent` 的事件时间（`:693–694` `m_eventTime = packet.pkTime`），未来时间戳会扰乱 Qt/应用内按时间排序、合并或笔刷间距的时间判断，并在积压释放时出现长时间「追帧」延迟。
- **v2 修法**：`next_pk_time_locked()` 直接返回 `GetTickCount()`，不再做强递增，未来漂移彻底消除（`maxPkTimeFutureLeadMs` **51755/51872 → 0ms**），`pkTimeBackward`（时间倒退）保持 **0**。
- **代价与判据说明（如实披露）**：同一毫秒内产生的多个包现在 `pkTime` 相等（并列），所以 D 统计里 `pkTimeNonInc`（非严格递增计数）从 v1 的 0 变为 v2 的 `57621`（同 ms 并列计数，**不是时间倒退**）。WinTab 规范与上游实现都不要求 `pkTime` 严格递增（上游直接用 `ev->time`），Qt 也不因 `pkTime` 相等而丢弃包；D 在 v2 的物理笔画与 Qt 笔画计数精确 1:1 对应（`54 == 54`），仅 1 例 `causal_time` 673ms 延迟来自测试场景自带的 600ms 主线程泵冻结（`T1_NO_PUMP_DUR_MS`），不是时间戳漂移。

**缺陷 ③：`WTPacketsPeek` 与 `WTPacketsGet` 截断规则不一致**

- v1 静态探针 `peek_sym`：`Peek(128)` 返回 5 而 `Get(128)` 返回 0（Peek 跨 prox 边界或绕过队列 pop 逻辑）。D 在 v1 storm 里也观察到 `Peek > Get` 达 **16570 / 16923** 次。
- **v2 修法**：Peek 与 Get 共用同一游标与截断规则（游标 `(nextRead+read)%size`；`count==1` 时若队头恰为 prox 头允许 peek 单个 prox 头，`count>1` 只 peek 连续 normal 包、遇 prox 即停——与 Get 的消费边界完全对齐）。
- **验证结果与「为什么 storm 里还有 `ret_gt_peek_total=93`」**：
  - 静态 `peek_sym`：v1 `Peek(128)=5 vs Get(128)=0` → v2 **`0 vs 0`**。
  - 运行期 `peekdiag` 前缀一致性检查 `prefix_memcmp` 前缀错配 **全 0**；v1 storm `Peek>Get` 的 16570/16923 次在 v2 **降为 0**。
  - `t2v2_peekdiag_storm_hp0_f800` 中剩余 `ret_gt_peek_total=93`：D 源码核实全部是**测试钩子自身**（`wTPacketsGetAudit` 先调一次 Peek 统计、再额外加锁调一次 Get）在两次加锁之间 worker 线程又 push 了新包造成的测试侧 TOCTOU（检查期间 `prefix_diff=0`）。而且 **Qt 6 运行时从不调用 `WTPacketsPeek`**（源码只 resolve `wTPacketsGet`，见 `:196`），因此这个测试钩子 TOCTOU 与画世界运行无关。

**PE v2 光标同步改动的精确实现（保留逃生开关）**

- `cursorSyncPending`：prox-in 到达时置 `TRUE`。
- `push_normal_locked` 把当前是否需要同步光标的标记**快照进每个队列项自己的 `item.syncCursor` 字段**——只有在这个项成功 `queue_push_grow` **且** `PostMessageW` 成功后才把 `cursorSyncPending` 清 `FALSE`（若投递失败不丢标记）。
- `emit_leave_locked` 压入离开包（`relPkt`）之前先清 `FALSE`（**leave/释放包绝不同步光标**，避免松笔或离开时把鼠标拽走）。
- `WTPacketsGet` 弹出带 `item.syncCursor=TRUE` 的 normal 项时，在**释放队列锁之后、返回给 Qt 之前**调用 `SetCursorPos`——保证该项弹出时 `SetCursorPos` 对应的就是这个 prox 后的首包自身坐标。
- 保留 `XWINTAB_NO_CURSOR_SYNC=1` 作为应急逃生开关（若某种特殊远程桌面/窗口管理器环境下不想动系统光标，可临时加进 LO 关闭同步；本机实测不需要关）。

#### PE v2 的实测数字（D 独立验证，【实锤】）

1. **核心回归与矩阵**：`patch_core_a` **15/15 全过**；26 个 v2 harness run 按修正后的透明判据 **26/26 PASS**；v2 6 个 storm run 的 `mouseMode` **全部为 0**（normal 的 `s1/s2/s3/s1_imm1/s2_imm1` 与 xway 的 `s1/s2/s3/s1_imm1` 均 `mouseMode=0`；xway 下 `proxMsgIn=1 proxMsgOut=0` 属 XWayland 无 ProxOut 的设计边界，见 3.6）。
2. **严格同输入 A/B（`t1m_p_storm_hp0_f800_clean` v1 vs `t2v2_storm_hp0_f800` v2）**：

| 指标 | PE v1（`b00ec1ce…`） | **PE v2（`e9e10140…`，最终生产）** | 说明 |
| --- | ---: | ---: | --- |
| Qt 收到事件记录数 `qtEvRecords` | 62,815 | 62,815 | 两边输入与事件量完全一致 |
| `proxMsgIn / proxMsgOut` | 103 / 102 | 103 / 102 | Proximity 消息数一致 |
| **`mouseMode` 次数** | **17,267**（clean）/ 16,465（原） | **0** | 光标同步竞争根治 |
| **`maxPkTimeFutureLeadMs`** | **51,755 ms**（clean）/ 51,872 ms（原） | **0 ms** | 未来时间漂移归零 |
| `pkTimeBackward`（时间倒退） | 0 | 0 | 无倒退 |
| `pkTimeNonInc`（非严格递增计数） | 0 | 57,621 | 同 ms `GetTickCount()` 并列的正常代价 |
| `doubleEnter` / `unmatchedLeave` / `leaveWithButtons` | 0 / 0 / 0 | 0 / 0 / 0 | 进出与按键残留配对干净 |
| **Press 包自坐标匹配** | **39 / 54** | **54 / 54** | v1 有 15 次按下首包坐标对不上自身（被旧批次/光标抢走同步），v2 全部 54 次精确等于自身包坐标 |
| 物理笔画数 == Qt 笔画数 | — | **54 == 54** | 笔画数无丢失、无凭空多笔 |

3. **`enable_toggle`（随机高频 `WTEnable` 开关）里 3 例 `mouseMode` 的诚实归因**：v2 在 `s11`/`s12` 出现 3 例 `mouseMode=1/2`（对应 `WTEnable(FALSE)` 距 ProxIn 133/147/146µs 三例，v1 同型也有 124/101µs）。D 追到微秒级原因：测试高频随机切 `WTEnable`，这 3 例都是 `WTEnable(FALSE)` 恰好比 ProxIn 晚 **133–147µs** 到达，触发 v1/v2 共有的「预 leave 保护包」（`buttons=0, pressure=0`）被 Qt 在 `m_state == PenProximity` 下按 `:633–641` 消费，产生**单包 Move 瞬态**（注意 leave 包本身不带光标同步标记，不会 warp 光标，41µs 后 ProxOut 即把状态复位 `PenUp`；下一笔 ProxIn 时 `mModeAtGen=0` 且落点坐标精确）。全程 `P/R 55/55` 配对、`qt_double_press_without_release=0`、`qt_orphan_release_without_press=0`、`reenable_pd_nonzero_count=0`、末态 `pd.state=0`。**真实画世界只在初始化和退出时调 `WTEnable`，不会像测试那样高频随机开关。** 早期 `clean_windows_exact` 判据失败也查实是 oracle 时间窗口径不对称（`hi=we+80ms` 配异步刷写 `monoUs` vs 期望 `[ws+50ms, we-50ms]`），统一闭区间后重算 s12 12/12、s11_imm1 12/12 exact。

### 3.5 Proton 自带 builtin `wintab32.dll` 测试数据的正确解读

**Proton 自带 `wintab32.dll`（`db35e6fe…`）在 harness 里的 `createFail` 不能误读为「它更好」**：Proton builtin 走 Wine 自家 `wintab.c` 架构（`:1018–1116` 用 `libXi`/`XListInputDevices`/`XOpenDevice` 并往 Win32u 挂 `X11DRV_register_event_handler`，非 XWinTab 的 helper 架构）。D 在 `:97` 虚拟环境 harness 中测它时：

- `use_reg=False`（不强制 native override）时它找到的是 X server 核心虚拟鼠标/键盘（trace 报 `Wintab is disabled`）或 Win32u HID 路径下没有对应 HID 数位板，`WTOpenW` 返回 NULL（`createFail=1, qtEv=0, rc=0`）——即 **`WTOpen` 根本没打开，当然 `mouseMode=0`**，这是「没工作」而不是「工作得好」。
- `use_reg=True`（带 `user.reg` 的 `wintab32=native`）时 Wine 优先按 native 查找该 DLL，因测试环境 `wintab32` 查找/覆盖配置报 126（`rc=2`），同样是环境/加载路径差异，不是状态机能力评分。
- 再加上附录 B 的真机历史证据（原 Wine WinTab 对 Qt `HWND_MESSAGE` 消息窗口不给压力包），结论很明确：**不要用 Proton builtin 替换现在的补丁组合**。另外上游 `unit` 里的 `unitNullHwndOpenWasNull=1` 也已被 D 揭穿是前序 `ctx` 未关导致 `WTOpenW` 忙返回 NULL 的「假通过」（空闲探针证实上游并非正确处理 NULL HWND）。

### 3.6 保守取舍、双路输入与已知残留边界（诚实清单）

#### 保守取舍（刻意如此，不建议乱改）

1. **WinTab 包只携带笔尖按键 bit（`pkButtons` 只保留 bit0，侧键不映射进 WinTab 按键位）**：防右键吸色（`pickcolor-begin right=true`）、防「按着笔尖画到一半按/松侧键」把当前笔画截断——直接呼应你 10-21 侧键实验版回滚的历史。
   - **边界说明**：这说的是 **WinTab `pkButtons` 字段**不带侧键位。侧键物理按下时，X11 核心鼠标路径仍可能按系统鼠标键产生核心鼠标事件；Qt 在 `m_tabletSupport` 激活并优先消费 WinTab 事件时会按 `mMode`（PenMode / MouseMode）分流，但若 WinTab 流断档或系统把侧键当独立鼠标键派发，画世界仍可能看到鼠标侧键行为。真机验收时请专门测一下「按住笔尖再按/松侧键」（第 7 章）。
2. **`hsjpro.ini` 保持 `[tabletInput] api=1` 不动**：历史证明 `api=1` 就是走 WinTab/XWinTab 的有效路径（隔离冒烟 `activeApi=1 success=true` 且 `WTOpenW` 成功）；工具的 INI 回滚也明确拒绝把 `api` 写回 `0`（`hsj_tool.py:616–617`）。
3. **默认不设 `XWINTAB_DEVICE`**：让 helper 自动排除 eraser/mouse 选 stylus；除非你以后接了多块板/多支笔需要精确绑定，否则手动设错大小写或子串反而会选不到设备（它是完整全名大小写敏感匹配）。
4. **X11 核心鼠标流与 WinTab 双路并存说明**：XWinTab/PE 通过 `XSelectExtensionEvent` 在 helper 自己的专用 XCB 连接上订阅 XI1 扩展事件（`XWinTabHelper.c:548–553`），**不 grab 设备、不 grab 窗口、不拦截发往 Wine/XWayland/Mutter 的其他客户端事件**。所以 X11 核心鼠标流物理上依然同时存在；正常情况 Qt 在 `m_tabletSupport` 激活时优先用 WinTab 包（`mMode` 区分 Pen/Mouse），WinTab 断流时才退化为鼠标流（形态 A）。修复 L1+L2 的目的就是让 WinTab 流不再断、不乱、不抢错光标。

#### 已知残留边界清单（【实锤】机制边界 / 【待验证】真机影响）

| 边界项 | 具体机制与实测事实 | 对日常使用的影响评估 |
| --- | --- | --- |
| `pkTime` 同 ms 并列（`pkTimeNonInc` 非零） | v2 `pkTime` 用 `GetTickCount()`，同毫秒多包时间戳相等；`pkTimeBackward=0` | 上游与 WinTab 规范允许；Qt 不因相等丢包。真机高压笔刷下的细微时间排序表现【待验证】 |
| Peek 测试钩子的跨锁 TOCTOU | D 测试钩子先 Peek 再额外加锁 Get 之间 worker push 导致的 `ret_gt_peek_total=93`（`prefix_diff=0`） | **Qt 从不调用 Peek，真实 app 零影响**【实锤】 |
| `enable_toggle` 的 133–147µs 单包瞬态 | 极限测试在 ProxIn 后 133–147µs 内调 `WTEnable(FALSE)` 产生预 leave 单包 Move | 真实 app 只在初始化/退出调 `WTEnable`，正常绘画不触发 |
| `dispose` 极限 mid-stroke 高频销毁 | D 极限测试每 800ms 销毁重建一次 tablet support（`~QWindowsTabletSupport` 只 `WTClose`+`DestroyWindow` message-only HWND，异步 `PostMessage` 的 release 随 HWND 销毁丢失、未弹包丢弃、`pointData.state` 为进程全局）：完整笔画 49/49 与 Press 50/50 全对；`disposeWithStateNonZero` 多数为销毁瞬间物理笔尖本来就按着（`pd=1 == phys_tip=1`）而非卡键 | 真实 Qt `m_tabletSupport` 生命周期不会每 800ms 销毁重建；异常强杀窗口瞬间的卡键风险已由 pre-leave release 尽量缓解【实锤边界】 |
| **XWayland 无 ProxOut 模型下 Qt 收不到 `TabletLeave`** | v2 在 xway storm 中 `proxMsgIn=1 proxMsgOut=0`：离板 2.2s 后末态 `pointData.state=0`、`hoverNonZeroPressure=0`、落笔坐标全部正确，但 Qt 收不到 `TabletLeave`（`proxMsgOut=0`） | **上层已知边界**【实锤】：压感与内部状态能复位，但应用层「离开感应区」回调在 XWayland 不发 ProxOut 时不触发；是否影响画世界悬停 UI 光标样式属【待验证】 |
| X server 被 `SIGSTOP` 永久冻结时的阻塞 | XCB 同步读在 server 假死时不返回；`WTClose` 等 5s 超时**安全拒释放返回 FALSE 防 UAF**；server 被杀/退出后约 23–31ms 内解开退出 | 正常桌面 Mutter/XWayland 不会长期 `SIGSTOP`；真死锁恢复依赖 server 退出。另 `query_device_state_sync` 对冻结 server 的同步阻塞本身无 socket 级超时取消，靠上述 5s 拒释放兜底 |
| 本地 X11 伪造缓存与 `send_event` 边界 | `handle_event` 计算 `ev_type = response_type - xiEventBase` 时**未对 `response_type` 掩 `0x80`（`send_event` 位）**：因此 `XSendEvent` 发来的带 `0x80` 首包 `ev_type > 9` 会在 `:298–299` 直接忽略（安全方向）。但实测 `XSendExtensionEvent` 后续 `DeviceValuator`（`rt=xiEventBase` 无 `0x80`）若 `device_id&0x7f` 等于选中笔 id，会按 `:324–337` 写入 `g_axisCache` 坐标缓存而暂不 emit；随后一次真实无 `MORE` 的 ButtonPress 会把这组伪造 x/y/pressure 一起带出 1 帧（A2 Case A 实测 x=4321,y=8765,p=999 被下一真实按键带出） | **同 display 本地 X11 客户端互信模型固有限制**：任何能连你 `:0` 的本地 X11 程序本来就能用 `XTestFakeButtonEvent`/`XSendEvent` 伪造输入。无越界写、不跨用户权限，下一帧真实 valuator 即覆盖恢复；helper 只在自己连接上 select 事件不影响他人 |
| Helper glibc 下界 `>= 2.34` | `dladdr1@GLIBC_2.34`；宿主 2.39 与 SLR4 容器 2.41 已实测通过；裸 sniper/soldier sysroot 2.31 loader 不可直接加载 | 当前 Proton 走 SLR4 容器正常加载【实锤】；若未来换不带 SLR4 的老 runner 且容器 libc < 2.34 会加载失败 |
| QDS / OpenDevice 加固的适用范围 | 防异常/恶意 X server 或 X 代理的畸形 reply | 正常 Xorg/XWayland 不触发，与现网「看脸」根因分开计权重 |
| 真机物理端到端验证缺口 | 未在 `:0` 真笔落笔、未物理拔插 USB、未测真实压感曲线、未验证硬件 `ProximityIn/Out` 在真机 XWayland 下的投递 | **【待验证】** 由第 7 章 3 分钟真机验收直接覆盖 |

---

## 4. 问题 2：用久了「软件渲染会花屏？」

本章证据主要来自 [附录 B（历史日志时间线）](审计附录/附录B-历史日志与触控异常时间线审计.md)、[附录 E（qwindows/引擎渲染与几何反汇编）](审计附录/附录E-qwindows渲染几何风暴与pc_draw_type审计.md) 与 [附录 C（GL/Proton 环境审计）](审计附录/附录C-Proton-Wine-WinTab与兼容补丁审计.md)。**注意附录 B、C、E 正文都是部署前基线快照**，正文里「当前」指基线审计时刻；最终生效的启动项以本报告第 1 章与 `status` 为准。

### 4.1 【实锤】结论先行：它根本没有切到软件渲染（llvmpipe）

1. **103/103 次画布 OpenGL 初始化全部是硬件 OpenGL**：71 个去重会话（`LIVE` 当前 prefix 日志 + `RESC` 救援快照 `/home/<user>/画世界Pro-卡死救援-20261112-140121/...` 合并去重）里，共 103 次 `[PaintEngine.cpp:247]` 画布初始化，GL renderer 字符串**每一次**都是：
   `opengl AMD Radeon 780M Graphics (radeonsi, phoenix, LLVM 20.1.2, DRM 3.64, ...)` —— **硬件 OpenGL 4.6 Compatibility Profile**，路径是 Wine `winex11.drv` → GLX → **宿主 Mesa `25.2.8`（radeonsi）**，不是 `llvmpipe`，也不是 ANGLE/DXVK/Vulkan。
2. **画布是原生 WGL `HsjGLView`**（`QQuickWindow::setGraphicsApi(3)`，OpenGL）。二进制和 INI 里搜「软件渲染 / CPU渲染 / 渲染模式 / 硬件渲染 / isSoftware」**0 个功能开关命中**，INI 里没有渲染引擎切换键。你在二进制里能搜到的 ANGLE / D3D / SwiftShader 字符串位于 `livicore.dll`，那是给内嵌 CEF 网页模块 `QLiteView` 用的，**不服务画布渲染**。
3. **为什么隔离测试日志里出现了 `llvmpipe`？** 只有本次主控在隔离 Xvfb `:94` 上跑的冒烟日志里 GL renderer 是 `llvmpipe`——因为 Xvfb 是软件帧缓冲、没有硬件 DRI 直通，这是**测试屏预期现象**，真机桌面 `:0` 不走那条日志。
4. **你历史上明确说「花屏」的那一次记录**：10-28 唯一一次你明确提到花屏的语境是 **Hydrogen（Chromium 系应用）合成 + CS2 高负载**场景，当时内核日志**没有 GPU reset**。所以如果你现在说的「花屏」是画布里的错色块、局部脏块（tile 没刷干净）、残影或呈现撕裂，需要按「画布/笔刷合成或呈现画面损坏」来排查，而不是去关一个并不存在的「软件渲染」开关。

### 4.2 【实锤】日志里的硬证据：GL 交换失败极少，但观测存在盲区

#### A. 71 个会话里 `swap-failed` 只有 2 次，唯一一次画布 GL 致命退出是 run 15

- 全 71 个去重会话中，`swap-failed` 总共只出现 **2 次**：
  - **run 15**（RESC `hsjpro_20261021.log:20310`，GL 线程 TID `1028`）：`2026/10/21 21:44:42.689` 报 `swap-failed hwnd=0x40112 error=2`（`GetLastError` 码 `2` = `ERROR_FILE_NOT_FOUND`，这是 Win32 错误码透传，**不是「文件真丢了」的字面意思**，而是 WGL/`SwapBuffers` 失败时 `GetLastError` 留下的值）。**同一毫秒的前一行 `20309`** 是 `Shader::bindVbo previous GL error 1282 fsh= "shaders/blit.fsh"`（`1282` = `GL_INVALID_OPERATION`），随后进程直接消失（无正常 `程序结束`）。
  - **run 62**：`swap-failed error=6`，发生在**吸色**时。
- 全 71 会话日志文本里，运行期 `GL error` 只有 run 15 那 **1 条**（`1282`）。`showRenderError`、「当前OpenGL环境异常…」「画布渲染环境异常」「渲染环境」在 `LIVE` 全部日志里均为 **0 次**；`0` 次 FBO/texture/shader 编译失败、`out of memory`/`bad_alloc`/`context lost`、0 次内核 GPU reset。
- **`checkGLError` 的可观测性盲区【实锤】**：全局 `checkGLError`（`0x1834d1908`）在全部 71 会话里恒为 **`0`**。它的含义是「**不在每次 GL 调用后主动 `glGetError()` 查错**」，**不是「GL 从来没出错」**：
  - 正因为平时不主动查错，错误码会在 GL 上下文里**积压**，直到某个偶然调了 `glGetError` 的地方被读出来——run 15 的 `Shader::bindVbo previous GL error 1282` 里的 **`previous`** 一词就是直接证据：**1282 是更早的某个 GL 调用（绘制/blit）积压下来的错误，只是在 `bindVbo` 绑定顶点缓冲时才被顺带读到**，`bindVbo` 本身不一定是肇事者。
  - 画布像素颜色画错、脏 tile、纹理未刷新这类「花屏」发生时，GL 层完全可以 0 错误、`swap-before success=true` 照常打印（附录 B §3 可观测性边界原文确认）。

#### B. 三个别被日志表象误导的「恒真 / 限流」字段【实锤】

- **`swap-before ... success=true` 是硬编码恒真，不是交换成功**：`qwindows.dll` 在 `swapBuffers`（`0x180074460`）里先以 `r9b=1`（写死 true）调 trace（`0x74596` 打 `stage="swap-before"`），**随后 `0x745b7` 才真正 `call GDI32!SwapBuffers(hdc)`**。真实交换成败只看有没有 `swap-failed`。而且不能拿 `swap-before` 行数当帧率（`sequence` 变化会重置每轮 10 条配额，`make-current` 不消耗帧预算）。
- **`native-budget-exhausted` / `render-budget-exhausted` 是纯日志限流，不是显存/内存耗尽**：`native-` trace 按 `hwnd` 计满 **`1000`（`0x3e8`）** 条就静默并打一条 `native-budget-exhausted`（`0x180009e87`/`0x9eb1`）；`render` trace 按 `(GLContext, hwnd)` 总预算 **`1200`（`0x4b0`）** 条（外加每个新 `sequence` 10 条成功 `swap-before` 配额）打满后打 `render-budget-exhausted`。run 59 在 `21:33:15` 之后 `native-` 变成 0 条，**不是几何停止变化，而是这路日志被限流静音了**——风暴其实还在继续（要看不受 1000 条预算限制的 `geometry` 行）。全库 `native-budget-exhausted` 15 次、`render-budget-exhausted` 1 次，都是 trace 计数。
- **`glFinish=false`（`drawCallUseGlFinish=0`）不是开关坏了**：71 会话统一参数为 `pc_draw_type=0`、`loadStore=1`、`arbLock=0`、`nvLock=0`、`can_use_interlock_ext=0`、`supportMemoryBarrier=1`、`supportMemoryBarrierByRegion=1`、`drawCallUseGlFinish=0`、`colorspace=0`、`NORMAL_CANVAS_MAX_SIZE=6000`。radeonsi 不支持 `GL_ARB/NV_fragment_shader_interlock`，引擎探测到 `loadStore=1` 且有 `MemoryBarrier`/`ByRegion` 支持，于是在 `0x180455c20` 主动选择「用内存屏障替代每次 drawCall 后 `glFinish`」的算法分支（日志 `glUseLock=false`、`glFinish=false` 都是探测后的算法选择，见 `hsjpro_engine.dll` `HsjGLView::resizeGL` `0x180228810–0x180229580`）。

#### C. 「用久了」本身不是充分条件：3 个 10–15 小时长会话全部正常退出

- 长会话 run 13（**9.82h**）、run 25（**15.37h**）、run 70（**15.48h**）**全部正常退出**（`程序结束`）；run 70 进程内存全程在 **994–1053MB** 平稳波动，没有持续上涨泄漏。「用久了」里包含数小时闲置空窗，单纯累计运行时长不构成直接证据。
- 71 次启动 = **47 次有 `程序结束`（`exitEngine true`）+ 24 次无正常结束记录**。这 24 次不能一概算成「画着画着花屏崩溃」：
  - 其中一组是**启动 1.6–3.7s 在草稿页初始化早期就消失**（如 run 11/16/42/69；run 69 精确对应 Steam scope 外部终止，console 记录 pid 变化 + `game stopped`）。
  - **两次 `tcache_thread_shutdown()`（glibc 堆元数据损坏触发的 SIGABRT）精确发生在「刚启动、还在草稿页、没有任何画布输入」的阶段，不是画着画着花屏**（【实锤】，附录 B §2 表逐行核实）：
    - **run 54**：`2026-11-15 21:07:37.106 → 21:07:38.866`（存活仅 **1.76s**），Steam `console-linux.txt` **行 45358** `[2026-11-15 21:07:38] tcache_thread_shutdown(): unaligned tcache chunk detected` 紧接 `game stopped`；app 日志末行是 `getDraftAndFolders` / `DraftPage.qml:1182`（草稿列表加载），GL 最后一行 `21:07:38.831 swap-before success=true`。
    - **run 60**：`2026-11-16 21:33:42.584 → 21:33:44.405`（存活仅 **1.82s**），Steam `console-linux.txt` **行 45925** 同样 `tcache_thread_shutdown(): unaligned tcache chunk detected` 紧接 `game stopped`；app 末行是 `BrushManager ... update user brush totalBrushCount=0`（紧接 run 59 在 `21:33:32.533` 关画布收尾异常消失后的下一次启动）。注意它发生在 run 59 几何风暴与收尾异常之后约 10 秒的新进程启动期——**堆损坏可能在上一次会话/同进程生命周期里早已埋下（内存破坏滞后爆雷），但这两次崩溃现场本身都不在画布绘制输入中**。把 `tcache` 也算作「花屏崩」会误判根因方向。

### 4.3 【实锤】窗口几何/呈现重入风暴：run 59 与 run 15 的逐帧现场

`qwindows.dll` 的 `[HSJ_GL_GEOMETRY v3]` trace 里有 `geometry`（Qt 侧几何上报后）与 `geometry-before`（原生 `WM_*` 到达前）两类高频行。附录 E 用反汇编核实了它们的触发点与字段（`geometry` 行不受上述 1000/1200 budget 限流影响，可持续观察速率）。

#### run 59（`hsjpro_20261116.log` 行 109–34023，`21:17:19–21:33:32`，`hwnd=0x30148`，最大化窗口）

- 该会话全长 16.2 分钟，本身还包含一段约 47 秒的「笔变鼠标」窗（`21:18:06–53`，左鼠 21、右鼠 6）——再次印证几何/窗口状态异常与笔路由异常经常伴生。
- 风暴窗口集中在 `21:33:14` 恢复最大化后约 16–17 秒：
  - **按 `geometry` 单指标统计**：有 **17 秒**超过 12 行/s，峰值 **1072 行/s**（第 `21` 秒整秒 `geometry=1072`、`geometry-before=1072`，合计 **2144 行/s**）。
  - 风暴期间共 **14,942 条 `geometry`**，其中**真实几何变更 7,586 次**（约 460 次/秒），**no-op（Qt 判重未实际改变几何）7,356 次**——说明 `winex11`/QPA 层在向 Qt 反复投递振荡消息，而不只是 Qt 自己空转。
  - **触发链（附录 E §4.3/§4.4 逐毫秒对齐）**：在最小化约 14 分钟后恢复最大化，恢复后第 **24ms** 多收到了一轮尺寸为 **`2048x1240`**（**只扣顶栏 40、不扣底部 66 工作区**）的 `WM_WINDOWPOSCHANGED`/`WM_SIZE`/`WM_NCCALCSIZE`；随后 1ms 内 `frame` 跳到 `(0,0 2048x1174)` 再跳回 `(0,40 2048x1174)`，形成 **`frame` 在 `y=40 ↔ y=0` 之间约 50/50 乒乓**的自维持闭环。风暴中 `HSJ_WGL_CLIENT_REFRESH` 触发次数为 **0**（全程 `zoomed=true`）。
  - 收尾也不顺：`21:33:30.168` `gl.aboutToBeDestroyed`、`21:33:30.189 view.destroy` 主线程已销毁画布视图，但主窗口 GL 线程（TID `1036`）仍继续 `make-current-reused`/`swap-before` 空转到 `21:33:32.533` 进程消失；10 秒后下一次启动 run 60 在草稿页 1.82s `tcache` abort（见 4.2 C，时间相邻关系如实列出，不夸大为已证实因果）。
- **最小化时长既不必要也不充分（反例实锤）**：run 39 同样最小化前就是最大化、`dpi=96`、无 `WM_DPICHANGED`，但闲置了 **2537.5 秒（42.3 分钟，比 run 59 的 14 分钟长近 3 倍）** 后恢复，直接回到 `(0,40)`，`geometry` 仅 2 条、`native-` 共 18 条，**完全平稳**。所以「最小化久了必花」不成立；真正的分水岭是恢复瞬间有没有多收到那轮不扣底部工作区的 `2048x1240` 几何消息并进入 `y=40↔y=0` 自维持回路。其他会话也有小规模短时几何变化（如 run 10 有 2 秒合计 30/s），但持续 16 秒、千行级峰值只有 run 59。

#### run 15（RESC `hsjpro_20261021.log`，唯一一次画布 GL 致命 run）

- 时间线（【实锤】）：
  - `21:42:20.24` 打开草稿，`21:42:21.332` 最大化（`qtState=4`）；
  - `21:42:47.53` 用户按 `Ctrl+'='` 放大画布（`key=61` + `ControlModifier`，`"放大画布结束"`，行 `16283–16290`）；
  - **`21:42:48.930` 起出现几何风暴**：先出现中间尺寸 `frame=(0,40 1831x1049)`（`wParam=2` 最大化标志但宽只有 1831），1ms 后 `21:42:48.931` 变为 `frame=(0,0 2048x1174)`，并伴随 `Windowed(2)`/`Maximized(4)` 状态切换与焦点切换；
  - **随后 `frame` 出现持续负坐标线性漂移**：`(-47,-18)` → `(-51,-23)` → `(-55,-28)` → `(-58,-33)` → `(-62,-37)` … → `(-164,-61)`（行 `16325` 至 `18729`，宽恒 2048，x 每约 7ms 减 3–4、y 减 4–5），`sequence` 一路涨到 **285**；`21:42:57.096`（行 `18728`）打出**全库唯一一条** `render-budget-exhausted`。
  - 强度口径：按 `geometry` 单指标峰值约 **92 行/s**（9–11 秒超阈值），按 `geometry + geometry-before` 合计口径持续 **11 秒**超 12/s、峰值 **184 行/s**——比 run 59 小一个数量级，但同样出现了明确的 `y=0/y=40` 横跳与持续负坐标漂移。
  - **105 秒后**（`21:44:42.652` 还有最后一次 `stylus press` 正常画了一笔，`21:44:42.689`）以 `Shader::bindVbo previous GL error 1282 fsh="shaders/blit.fsh"` + `swap-failed error=2` 进程消失。

#### 机制推断（分级标注）

- **【机制推断，强度中-高】主嫌疑机制**：Wine `winex11` 与 XWayland/Mutter 之间的**窗口几何/呈现重入与状态同步风暴**（最大化/还原、`WM_NCCALCSIZE` 工作区与客户区矩形不一致、焦点切换叠加），使 WGL swapchain/backbuffer 尺寸与 GL 侧的 `viewport`/`scissor`/`FBO` 状态在风暴期间发生瞬时失步。这比「默认缺少 memory barrier 导致纹理缓慢腐蚀」更贴合 run 59（最大化 `y=40↔y=0` 乒乓）、run 15（`y` 横跳 + 负坐标持续漂移，105 秒后 `blit.fsh 1282` + swap 失败）以及 run 62 吸色时的 `swap-failed`（吸色涉及跨窗口/像素读取路径）。
- **【机制推断，强度中】次级交互变量**：Mesa `glthread`（`gl0` 异步分发线程）在 `loadStore` 批量提交下与命令 flush/交换时序的交互（见 4.4）。`pc_draw_type` 的 `glFlush` 类档位在 `mesa_glthread` 开启时能缩短用户态命令队列积压；但在我们已经关闭 `glthread`（`mesa_glthread=false`）的新基线下，`_3` 与 `_2` 相对默认的主要差异就收敛为「每批 `glFlush` 与少一个 barrier 的组合」，对纯 X11/WM 几何风暴类花屏预期收益有限。
- **【待验证】因果链缺口**：日志没有记录像素级画面，无法直接证明「几何风暴发生时你肉眼看到的恰好是花屏」，也无法证明「花屏 → GL error 1282 → 进程退出」是每次花屏都走的固定链。「花屏与几何风暴/`pc_draw_type` 档位的对应关系」必须通过第 4.6 节的单变量 A/B 来证实或证伪。

### 4.4 已部署生效的基线措施、机制依据与疗效边界

以下两项已经在生产 `shortcuts.vdf` 的目标快捷方式（键 `'1'`）上生效，**不需要你再手动加**：

#### A. `AllowOverlay=0`（关闭 Steam Overlay 对该快捷方式的注入）

- **【实锤】当前状态**：`shortcuts.vdf` 目标键 `'1'` 的 `AllowOverlay` 已是整数 `0`（manifest 里备份的原值 `original_AllowOverlay=1`）。非目标快捷方式 `'0'` 的 Overlay 设置未动。
- **【机制推断，强度中-高】作用机制**：Steam Overlay（GameOverlayRenderer）会 hook GL/Vulkan 交换与窗口呈现路径并注入自己的上下文/覆盖层渲染。关闭它直接减少一个会拦截 `glXSwapBuffers`/`SwapBuffers`、改动 FBO/draw 状态并参与窗口焦点切换的外部变量。属低风险、可逆的基线清理（工具可用 `set-overlay on/off` 切换）。

#### B. 小写 `mesa_glthread=false`（关闭 Mesa GL 命令分发线程 `gl0`）

- **【实锤】为什么必须小写、为什么其他常见写法是安慰剂**（附录 C 用独立 pbuffer + `/proc/<pid>/task/*/comm` 线程名探针在本机 Mesa `25.2.8` 实测）：

| 环境变量写法 | stderr 提示 | `gl0` 线程是否存在 | 结论 |
| --- | --- | --- | --- |
| 默认不设（当前 Mesa 25.2.8 radeonsi 默认） | 无 | **有** | `hsjpro.exe` 不在 `drirc` 禁用名单里，默认开 glthread |
| `MESA_GLTHREAD=0`（网上常见大写写法） | 无（**被忽略**） | **有** | **完全无效的安慰剂**！加了它测试等于没测 |
| `__GL_THREADED_OPTIMIZATIONS=0/1` | 无 | 有 | **NVIDIA 闭源驱动专有变量**，Mesa radeonsi 直接忽略 |
| **`mesa_glthread=false`（全小写，当前已用）** | `ATTENTION: default value of option mesa_glthread overridden by environment.` | **没有（确认关闭）** | **本机唯一实测真正关掉 `gl0` 分发线程的写法**（drirc 布尔字符串解析，用 `false` 最无歧义） |

  - 关闭范围边界：`mesa_glthread=false` 只关掉 GL 命令的 `gl0` 分发线程，**不会**关掉 radeonsi 的其他辅助线程（`cs0` shader 编译、`disk$0` 缓存、`sh0`/`sh_opt0` 等仍在），也不改变显卡硬件加速本身。
  - Wine GLX 为什么会受影响：Wine 的 `opengl32` 通过 `winex11.drv` 在**同一个 Linux 进程内直接调用宿主 `libGL.so.1`**，因此 Wine 程序同样走宿主 Mesa 的 glthread 拦截层（把 GL 调用塞进异步 `gl0` 线程执行），这一点与 DXVK/Vulkan 路径不同。
- **【实锤】上游已知问题佐证（机制相关，不等于已证明你的花屏由它引起）**：
  - Mesa **#8026**（open，`mesa_glthread` breaks wine tests）：glthread 默认开启后 Wine 测试出现**真实渲染颜色错误（wrong rendered colors）**——直接证明 glthread 在 Wine 场景下能造成像素/颜色层面的输出错误，而不只是崩溃。
  - Mesa **#11558**（open，`glXSwapBuffers` deadlock under `XLockDisplay`）：持 `XLockDisplay` 锁调 `glXSwapBuffers` 在 glthread 下死锁，报告者明确点名 **radeonsi**（及 Iris、Zink）——证明 glthread 与 Wine/X11 的 GLX 锁/交换路径存在已知交互缺陷模式（本机未观察到这种死锁，但机制面吻合）。
  - Mesa **#17270**（closed，状态同步错误）：glthread 下 `glGetIntegerv(GL_MATRIX_MODE)` 在首次 `glMatrixMode` 前返回错误值——属于 **OpenGL Compatibility Profile** 状态同步错误；画世界正是 **GL 4.6 Compatibility Profile**（二进制标有 `DeprecatedFunctions`）。
- **副作用与疗效边界（诚实写）**：
  - 性能代价：失去 GL 命令异步分发，极高 draw-call 负载下笔刷跟手度/帧率可能有可感变化（多数人画图负载下无感，需你主观感受确认）。
  - 完全可逆：想恢复 glthread，先完全退出 Steam 与画世界，运行 `bash ".../outputs/画世界-状态与切换.sh" set-glthread on`（会移除 `mesa_glthread=false`）；想再关掉用 `set-glthread off`（重新加回小写 `mesa_glthread=false`）。
  - **疗效【待验证】**：关闭 `gl0` 的开关机制已实测生效，但它对**你真实画布长时间绘画的花屏**疗效尚未做真机 A/B（遵守不在真桌面启动正式画画的边界）。

#### C. 原有兼容项保持不动（`WINE_SIMULATE_WRITECOPY=1` 与 `mscms.dll` native）

- `WINE_SIMULATE_WRITECOPY=1`（LO 中）与 `mscms=n`（`WINEDLLOVERRIDES` 中，配 `system32/mscms.dll` native 文件 `68c9e587…`）以及 `APPDIR/icuuc.dll`（`3cbf90e9…`）是**任务开始前就存在的三项兼容补丁**，本次没有改它们的机制，也没有把它们纳入 `rollback`/`reapply` 的修改范围。
- 工具每次 `status` 都会只读自检并打印：`mscms.dll=原兼容补丁完好; icuuc.dll=原兼容补丁完好; WINE_SIMULATE_WRITECOPY='1'`。
- **注意**：`reapply` 只恢复两个数位板补丁二进制，**不恢复 `mscms.dll`**。因为同 prefix 降级 Proton 会从 `tracked_files` 删掉 `mscms.dll`，主控额外备份了它到 [compat-patches-backup/mscms.dll（公开仓说明）](backup-20261223-153226/compat-patches-backup/mscms.dll-未收录说明.md)（恢复方法见同目录 [README.txt](backup-20261223-153226/compat-patches-backup/README.txt)，以及第 5.4 节）。

#### D. 绝对不要做的事：不要加 `LIBGL_ALWAYS_SOFTWARE=1`

- **`LIBGL_ALWAYS_SOFTWARE=1` 会强制 Mesa 走 `llvmpipe` 软件渲染**——那才真的把硬件 radeonsi 变成 CPU 软件渲染！既然你的目标恰恰是排查/避免「软件渲染花屏」，加这个变量会人为制造软渲染并毁掉 A/B 对照。**任何时候都不要把它加进 LaunchOptions**（当前 LO 里没有它，`status` 可核对）。

### 4.5 `pc_draw_type` 哨兵的真实机制（反汇编核实）与四个档位怎么选

这是画世界引擎自带的隐藏诊断回退（不是 Wine 参数），在 `hsjpro_engine.dll` 初始化 GL 时读取（`0x180068a7d–0x180068d4f`）。以下全部由附录 E 逐指令反汇编核实（【实锤】）：

#### 触发文件、优先级、生效时机与验证方法

- **目录**：`P/drive_c/users/steamuser/AppData/Local/HuashijiePro/`（`QStandardPaths::writableLocation(9)`）。**不在 `config/` 子目录**，不要放进 `hsjpro.ini` 里。
- **认哪些文件名**：`pc_draw_type_1` **或** `pc_draw_type_1.txt`（`_2`、`_3` 同理，`无后缀` 和 `.txt` 两种名字引擎都认，只检查文件存在性、不读内容）。
- **优先级**：**`_1` > `_2` > `_3`**。如果同时存在 `_1` 和 `_3`，生效的是 `_1`——所以每次 A/B 必须确保**只存在当前要测的那一档哨兵**（工具的 `set-draw-type N` 会自动只保留目标档，见下文）。
- **何时读取、何时能看到验证日志**：只在 **GL 初始化（`onInit`/启动阶段）** 读一次，**改完必须完全退出画世界 Pro 并重新启动**；而且 **必须打开一个草稿/画布之后**，才会在日志 `[PaintEngine.cpp:247]` 那一行看到 `"opengl pc_draw_type=N"`（例如 `grep 'pc_draw_type='` 过滤当天 `AppData/Local/HuashijiePro/log/hsjpro_YYYYMMDD.log`）。**没打开画布时日志里没有这行**（默认 0 没建哨兵时，开画布后也会打印 `pc_draw_type=0`）——不要刚启动停在草稿页没看到 `pc_draw_type` 就以为哨兵没生效或日志丢了。
- **当前状态**：`status` 显示 `pc_draw_type 哨兵: 0`（目录下 6 个哨兵名字一个都不存在），即默认档 `0`。
- **工具怎么安全切换**：`set-draw-type N`（`N` 为 `0/1/2/3`）会先检查 Steam/画世界/wineserver 全部退出（`:472–473`），然后只处理上述 6 个哨兵文件名（`:479–491` 先全量预检）：
  - 遇到**非空文件、非普通文件或是符号链接**，一律拒绝删除并**在改任何文件前退出**（保护你自己的同名文件不被误删）。
  - 只有 **0 字节普通非 symlink 文件**才会被清理（同时处理无后缀与 `.txt` 两种名字），目标档（`N=1/2/3`）通过 `atomic_write_bytes` 创建空的 `pc_draw_type_N.txt`；`set-draw-type 0` 只清理这 6 个空哨兵、不新建任何哨兵，回到默认 `0`。
  - **它不碰 `hsjpro.ini`、不改 `api`、不碰 `settings.ini`**；唯一额外写的文件是工具自己在 `~/.local/share/huashijie-pro-tools/`（目录 `0700`）下记录 `managed_sentinels` 清单的状态 JSON（用于追踪哪些哨兵归工具管）。
  - `rollback` 里的 `draw-type` 项还会尊重 `manifest.preexisting_sentinels`（本机 manifest 的 `preexisting_sentinels=[]`、`created_sentinels=[]`），不会误删你原有的空 `.txt` 文件（只删非 `preexisting` 且确为 0 字节的普通文件，非空文件打印 `[保留非空文件]` 跳过）。

#### 为什么默认 `0` 不是「没有屏障」：`0x428` 双屏障与它的盲区

1. **本机默认 `0` 实际走的路径**：`loadStore=1`、`18ed=0`（interlock 合并大批标志，`0x1834d18ed`，因 `can_use_interlock_ext=0` 且 `nvLock=0` 而为 0）时，跳到 `0x180454b10` 循环——每 **6 顶点**一批执行 `glDrawArrays`（`0x454b28` 一带）后，**既调 `glMemoryBarrierByRegion(0x428)`（`0x454b3a`）又调全局 `glMemoryBarrier(0x428)`（`0x454b54`）**，每批双屏障都执行！
   - `0x428` 位含义【实锤】：`0x400 (GL_FRAMEBUFFER_BARRIER_BIT) | 0x20 (GL_SHADER_IMAGE_ACCESS_BARRIER_BIT) | 0x08 (GL_TEXTURE_FETCH_BARRIER_BIT)`，覆盖 `imageStore` 写与后续 `imageLoad`、纹理采样、FBO 读写。
   - **`0x428` 的规范盲区【实锤】**：它**不包含** `GL_SHADER_STORAGE_BARRIER_BIT (0x2000)`（SSBO），也**不包含** `GL_TEXTURE_UPDATE_BARRIER_BIT (0x100)` / `GL_BUFFER_UPDATE_BARRIER_BIT (0x200)`。如果有部分笔刷/合成步骤走 **SSBO** 或缓冲/纹理上传更新而不是 image load/store，`0x428` 在 GL 规范上并不覆盖这些资源的可见性同步——这正是为什么 `_1`（`glFinish`）仍有诊断价值：它能一次性覆盖所有命令与资源类型，用来验证「是不是 draw 级同步/可见性时序问题」。
2. **所以 `_2`/`_3` 不是「给默认路径补上一条缺失的屏障」，而是「换一种屏障组合并加 `glFlush()`」**：`glFlush()` 的作用是强制把用户态/驱动命令缓冲提交给内核 DRM/驱动队列（防止命令积压与延迟批量提交），它**不像 `glFinish` 那样阻塞 CPU 等 GPU 排空**。

#### 四个档位精确对照（反汇编地址与净差异）

| 档位（对应哨兵名） | 每批（6 顶点 `glDrawArrays`）后执行的 GL 调用 | 相对默认 `0` 的净变化 | CPU 开销/阻塞性质 |
| --- | --- | --- | --- |
| **默认 `0`**（不建任何哨兵） | `glMemoryBarrierByRegion(0x428)` + **全局** `glMemoryBarrier(0x428)`（双屏障，无 flush） | 基线 | 无 CPU-GPU 阻塞；驱动可合并/延迟提交命令缓冲 |
| **`3`**（`pc_draw_type_3[.txt]`） | **全局** `glMemoryBarrier(0x428)`（`0x4549fe`）+ **`glFlush()`**（`0x454a07`），**无条件执行** | 去掉 `ByRegion`、保留全局 `MB`，**新增每批 `glFlush`**——相对默认净增量集中在 `glFlush`，全局 `MB` 覆盖不比 `ByRegion` 窄 | 与 `_2` 同量级：每批多一次命令提交（winsys/DRM flush），密集小批时可能增加 CPU 开销/轻微掉帧；**不阻塞 CPU 等 GPU 画完** |
| **`2`**（`pc_draw_type_2[.txt]`） | `glMemoryBarrierByRegion(0x428)`（`0x4549ab`）+ **`glFlush()`**（`0x4549b4`）（外层还检查了 MBBR 函数指针非空，本机恒真） | **删掉了默认已有的全局 `MB(0x428)`**，只留 `ByRegion`，再加 `glFlush()` | 与 `_3` 同量级，不阻塞等 GPU |
| **`1`**（`pc_draw_type_1[.txt]`） | 每批无条件 **`glFinish()`**（`0x180454934` 循环） | CPU 每 6 顶点批都等 GPU 完全排空 | **性能代价最大**：直接串行化 CPU/GPU，压感笔刷吞吐/帧率可能明显下降 |

- **为什么 A/B 首选 `_3` 而不是 `_2`，且 `_1` 只做短期上限验证**：
  - `_2` 在加 `Flush` 的同时削弱了默认的全局屏障覆盖（去掉 `MB(0x428)`）：如果换 `_2` 后结果变了（变好或变坏），**你无法区分是 `glFlush` 起效还是删掉全局 `MB` 导致的差异**；万一 radeonsi 对 region/global barrier 的 cache flush 范围不同，`_2` 甚至可能往覆盖不足方向退化。
  - `_3` 保留了全局 `MB(0x428)`，相对默认的核心净增量就是 `glFlush()`，变量干净得多。附录 E 做的 pbuffer 小测试只验证了 `_2`/`_3` 调用 `glGetError()=0`（GL 调用本身合法不报错），**不代表它们在真画布上治花屏有效**。
  - `_1`（`glFinish`）是**最强同步上限探针**：如果连 `_1` 都能消除某类花屏，就强烈支持「loadStore 批间/资源可见性时序」假设；如果 `_1` 都无效，就能**有力排除 draw 级同步问题**，把排查火力集中到 FBO/blit/context/WGL 呈现状态机与窗口几何层。**`_1` 绝不做长期默认**。

### 4.6 两个 `QT_WINDOWS_GL_*` 环境变量：为什么都不动（含附录 B 早期建议的修正）

这里附录 B（较早的只读审计）与附录 E（后续对 `qwindows.dll` 反汇编核实）有过一次认识更新，**以附录 E 的反汇编结论与本节为准**（附录 B 顶部补充说明也已指明）：

| 环境变量 | 反汇编真实语义【实锤】 | 对 run 59 / run 15 类问题的预期作用 | 最终处置 |
| --- | --- | --- | --- |
| `QT_WINDOWS_GL_GEOMETRY_TRACE` | 控制 `[HSJ_GL_GEOMETRY v3]` 几何与交换 trace 打印；**设为 `0` 会把 `swap-failed` 和错误现场日志也一起关掉**（不只是关掉冗余 `geometry` 行） | 关掉后反而失去下次花屏/交换失败时的黑匣子证据 | **保持默认（不设该变量，默认开启）**，**绝不设 `0`** |
| `QT_WINDOWS_GL_REFRESH_CLIENT_AREA` | `qwindows.dll` 用 `qEnvironmentVariableIntValue` 读取，未设或非 0 默认开启，`0` 关闭客户区刷新处理。但反汇编 `0x5f110` 与 `0x66a80` 两处均先用 **`IsZoomed(hwnd)` 判断：最大化/最小化/全屏下代码级直接 return 禁用** | **对 run 59 预期效果为零**：run 59 风暴全程 `zoomed=true`、`qtState=WindowMaximized`，71 会话里 `HSJ_WGL_CLIENT_REFRESH` 日志触发 **0 次**（`refreshed=0, failed=0`），代码根本没进客户区刷新路径。注意：设 `=0` **不会**关掉 Qt 正常重绘或 WGL 交换，只是关掉这段本就没触发的代码 | **保持默认不设（首选）**：少占一个无收益的 A/B 变量。它唯一剩余的价值是纯预防封堵 `0x66e05` 卡死 `+0x125` 的低概率路径（附录 E 评估为零风险但非修复）；如你未来想封这个隐患，可用 `set-refresh-client-area 0`（`default` 恢复不设），但**不要指望它治 run 59 的花屏** |

- 另外 `QT_WINDOWS_GL_NATIVE_GEOMETRY` 不要动；日志里出现的 `inputMapped` 只是 `ClientToScreen` 的返回值字段，不是渲染开关。
- **不要一次叠多个变量**：同时改 `REFRESH_CLIENT_AREA=0` + `_3` + `mesa_glthread` 会让任何结果都无法归因（附录 E §6 警告）。我们已经固定 `AllowOverlay=0` + `mesa_glthread=false` 作为当前基线，后续 A/B 只在这之上每次动一个变量。

### 4.7 单变量 A/B 决策树（出现花屏/异常画面时照着走）

前提：保持当前已部署基线 `AllowOverlay=0` + `mesa_glthread=false` + `api=1` + `mscms=n` + `WINE_SIMULATE_WRITECOPY=1` **不动**。每次改完任何哨兵/LO，都要**完全退出画世界并重启、打开草稿/画布后**再看 `[PaintEngine.cpp:247]` 的 `pc_draw_type=N` 验证生效。所有 `set-*` 命令执行前先**完全退出画世界 Pro 并退出 Steam 客户端**。

#### 第 0 步：先记录花屏现场（不退出也能先看，收集诊断包随时可做）

1. 记下花屏发生的大致时间（精确到分钟）、当时在做什么（刚恢复最大化？最小化切回？全屏游戏/CS2/Hydrogen 切换后？放大画布 Ctrl+'=' 后？吸色时？）、花屏形态（整屏撕裂 / 局部脏色块 / 笔刷叠加错色 / 残影不消 / 随后卡死或闪退）。
2. 跑只读诊断打包（不需要退游戏，但退出后打更干净）：
   `bash "/home/<user>/Documents/Codex/2026-12-23/x20-steam-proton-huashijie-pro-gg/outputs/画世界-收集诊断信息.sh"`
   （默认把 `huashijie-proton-diag-<时间戳>.tar.gz` 生成到家目录 `/home/<user>`；也可以加一个参数指定输出目录。）
3. 打开 tar 包里的 `05-keyword-summary.txt` 和 `04-app-log-*.tail.txt`（或原始日志目录 `P/drive_c/users/steamuser/AppData/Local/HuashijiePro/log/` 中当天 `hsjpro_YYYYMMDD.log`），看下面两个分支信号。

#### 分支 A：伴随窗口几何/WM 呈现风暴（优先查这个）

- **看什么信号**：花屏前后日志里 `geometry` 行速率飙升（例如持续 **>200 行/s**；`geometry` 不受 1000 行 budget 限流，可直接按秒数行数），**或者**即使速率不到 200/s 也出现以下任一硬特征：
  - `frame=(0,40 ...)` 与 `frame=(0,0 ...)` 在 `y=40`/`y=0` 之间反复乒乓；
  - `frame` 左上角出现负坐标（如 `(-47,-18)` → `(-164,-61)` 那样持续漂移）；
  - `Windowed(2)` 与 `Maximized(4)` 伴随焦点切换来回跳；
  - 紧接着出现 `Shader::bindVbo previous GL error` 或 `swap-failed`。
  - **为什么要加「低峰值但有 y 横跳/负漂移」这条**：run 15 是真实致命 run，但它的 `geometry` 单指标峰值只有约 92 行/s——如果只死盯 `>200 行/s` 会漏掉 run 15 型风暴；run 59 则是 `geometry` 峰值 1072/s 的典型巨风暴。
- **怎么处理**：这类风暴的源头在 Wine `winex11` ↔ XWayland/Mutter 窗口状态层，**`pc_draw_type` 治不了它，别急着叠 `_3`/`_1`**（叠了只会多改一个无关变量）。优先做呈现/窗口侧规避与排查：
  - **规避触发动作**：最小化恢复、切桌面切回、全屏游戏（如 CS2）/Chromium（Hydrogen）高负载切换回来后，**停 1–2 秒确认窗口尺寸与画布画面已稳定（自动保存完成）再落笔**；避免在最大化/还原动画进行中狂按 Super 键、连点最大化、边切焦点边 `Ctrl+'='` 放大画布。
  - **如果花屏恰好在 `mesa_glthread=false` 基线之后才出现或明显变多**：可单独做一次反向验证 `set-glthread on`（先退 Steam 和画世界）对比是否 `gl0` 关闭本身在某些场景引入呈现差异——每次只动这一个变量，测完记录结论。
  - 若几何风暴频繁且伴随 `blit.fsh 1282`/`swap-failed`，把 `diag` 包发回来，下一步应在窗口管理器/XWayland/Proton 呈现层做针对性隔离，而不是继续调引擎 barrier 档位。

#### 分支 B：几何平稳，但笔刷叠加错色 / 脏色块 / 残影（走 `pc_draw_type` 阶梯）

按下面顺序严格**单变量**测试，**每测完一步先退回 `0` 再进下一步**：

1. **第 1 步：单独试 `_3`（首选增量 `glFlush` 档）**
   - 完全退出画世界与 Steam 后执行：
     `bash "/home/<user>/Documents/Codex/2026-12-23/x20-steam-proton-huashijie-pro-gg/outputs/画世界-状态与切换.sh" set-draw-type 3`
   - 正常启动画世界、打开画布，日志确认 `[PaintEngine.cpp:247]` 出现 `"opengl pc_draw_type=3"`。
   - 在**同一支笔刷、同一画布操作**下重复刚才诱发花屏的操作 10–15 分钟。同时留意帧率/笔刷跟手度是否有可感下降。
2. **第 2 步：退回 `0` 后，单独试 `_2` 作对比（可选但有助于区分机制）**
   - 先退画世界与 Steam 执行 `set-draw-type 0`，确认 `status` 显示 `pc_draw_type 哨兵: 0`；再执行 `set-draw-type 2`。
   - 重启开画布确认 `pc_draw_type=2`。**解释结果时必须记住 `_2` 删掉了默认的全局 `MB(0x428)`**：如果 `_2` 有效而 `_3` 无效，说明关键可能不在 `Flush` 而在屏障组合差异；如果 `_3` 有效，先看 `_3` 能否以较小代价稳定复现。
3. **第 3 步：退回 `0` 后，短期单独试 `_1`（`glFinish` 同步上限探针）**
   - 同样先 `set-draw-type 0` 再 `set-draw-type 1`，重启开画布确认 `pc_draw_type=1`。
   - **只短期测试**，接受明显的 CPU 等待开销（卡帧/掉笔感），目的不是日常使用，而是证伪/证实同步假设：
     - **若 `_1` 能消除花屏** → 坐实是 draw/loadStore 批间 GPU 可见性或提交时序问题（尤其 `0x428` 不覆盖 SSBO 等资源的那部分）。接下来找代价更小的替代（例如保持 `mesa_glthread=false` 或回测 glthread 开关对比），不要直接把 `_1` 当长期默认。
     - **若 `_1` 也无效** → **有力排除 draw 级同步原因**，不要再在 barrier/flush 参数上浪费时间；把注意力集中到 WGL backbuffer/FBO 尺寸失步、`blit.fsh 1282` 上下文状态、XWayland 呈现重入或应用自身 tile/纹理合成逻辑（把 3 步结果连同 `diag` 包发回分析）。
4. **测完任何一步回到长期基线**：
   - 先完全退出画世界与 Steam，执行：
     `bash "/home/<user>/Documents/Codex/2026-12-23/x20-steam-proton-huashijie-pro-gg/outputs/画世界-状态与切换.sh" set-draw-type 0`
   - 再跑一次只读 `status`，确认 `pc_draw_type 哨兵: 0`（如果你手动创建过**非空**或工具状态里没记录的非空哨兵文件，`set-draw-type` 会拒绝删并提示你，请自己检查后移走，不要用强制手段乱删）。

---

## 5. Proton 更新 / 降级与补丁存活专章（重要：12-25 有计划更新）

本章源码行号均直接取自当前机器上的 `/home/<user>/.local/share/Steam/steamapps/common/Proton - Experimental/proton` 文件，并已在本轮多次 `proton run` 后实测验证。

### 5.1 当前 Proton 与 prefix 关键文件位置

- **Runner**：`Proton - Experimental`，runner 内部版本标识在部署基线时为 `1796831738 experimental-11.0-20261209-x86_64`（**2026-12-23 20:11:38 已被 Steam 自动更新为 `1797844437 experimental-11.0-20261221-x86_64`**），`config.vdf` 无自定义 `CompatToolMapping`（默认 Proton）。运行容器为 **`SteamLinuxRuntime_4`**（pressure-vessel，容器内 glibc `2.41`）。实测 runner 目录占 **1.5 GB**。
- **prefix `version` 不在 `pfx/` 里**：以下三个文件都在 **`compatdata/4071422257/` 根目录**下（不是 `pfx/` 子目录）：
  - `version`：内容 `11.0-100`（`proton` 脚本里的 `self.version_file`）；
  - `config_info`：首行 `11.0-100`（记录 prefix 配置指纹 `prefix_info`）；
  - `tracked_files`：当前精确 **2,107 行**，记录由 Proton `default_pfx` 安装/复制进 prefix 的文件与目录相对路径（供卸载/降级时清理）。
- **在 `pfx/` 里的两个标志文件**（均已实测存在）：
  - `pfx/creation_sync_guard`：prefix 初始创建完成守卫（`self.creation_sync_guard`）；
  - `pfx/.update-timestamp`：记录 `wine.inf` mtime，用来告诉 Wine 不需要因 `wine.inf` 时间戳变化而重跑 prefix 注册表更新。

### 5.2 为什么「同 11.0 普通升级 / 同版本更新」不会洗掉补丁【实锤：源码 + 实测】

依次过一遍 Proton 启动时执行 `setup_prefix`（定义 `proton:996`，由 `proton run` 启动链调用）的每一道关口：

1. **你的补丁是普通 PE/ELF 文件，不是 Wine builtin 标记文件**：`file_is_wine_builtin_dll`（`proton:82`）先检查符号链接是否指向 runner 的 `lib/wine/...` 目录（`:83–101`），普通文件则 `seek(0x40)` 读 20 字节，看是否以 `b"Wine placeholder DLL"` 或 `b"Wine builtin DLL"` 开头（`:105–108`）。我们部署的 `wintab32.dll`（MinGW 编译的 PE v2）和你原有的 `mscms.dll` 都是普通文件补丁，该函数返回 **False**。
2. **第一关 `upgrade_pfx`（`proton:680`，由 `setup_prefix` 在 `:1004` 调用）**：`:681–682` 写着 `if old_ver == CURRENT_PREFIX_VERSION: return`。当前 prefix `version` = `11.0-100`，runner 的 `CURRENT_PREFIX_VERSION` 也是 `11.0-100`——**同版本直接原样返回，什么都不删、什么都不拷**。即使以后 `11.0` 内更新（同 `major.minor` 但 build 变化）导致 `old_ver != CURRENT_PREFIX_VERSION`（或 `prefix_info` 变化），往下看第 3、4 关依然保护普通文件补丁。
3. **第二关 `copy_pfx`（定义 `proton:876`，调用 `proton:1010`）**：`setup_prefix` 在 `:1006` 判断 `if not file_exists(self.creation_sync_guard, follow_symlinks=False):` 才进入复制——你的 `pfx/creation_sync_guard` 存在，条件为 False，**不会走 `copy_pfx()`**。即使将来走到 `copy_pfx()`，它本身也只补 `not file_exists(dst_file)` 的**缺失文件**（`:894–896`），并在 `:899–901` 写入 `.update-timestamp` 防止 Wine 因 `wine.inf` mtime 变化重跑 `wine.inf`。
4. **第三关 `update_builtin_libs`（定义 `proton:903`，调用 `proton:1109`）**：
   - 调用条件在 `:1107`：只有 `old_ver != CURRENT_PREFIX_VERSION or old_prefix_info != prefix_info` 时才执行。同版本且配置指纹没变时根本不调用（本轮两次 `proton run` 实测后 `tracked_files` 行数、命中行号、`creation_sync_guard` 均未变）。
   - **即使被调用也不会覆盖普通文件补丁**：循环里 `:921` 先查源文件是否 builtin（非 builtin 跳过）；关键是目标侧 `:924–928`：
     - `if file_is_wine_builtin_dll(dst_file): os.unlink(dst_file)`（只有目标本身是 Wine builtin 才先删再换）；
     - **`elif file_exists(dst_file, follow_symlinks=False): # builtin library was replaced` → `:928 continue`**——目标已经存在但**不是** builtin（比如被我们替换成了普通文件补丁）时，**直接 `continue` 跳过**！既不覆盖文件，也不执行后面 `:935` 的 `tracked_files.write(...)`（追加写名单在 `continue` 之后，跳过了就不会重复写进 `tracked_files`）。
   - `XWinTabHelper.dll.so` 在 runner 自带的 `default_pfx` 目录树里**根本不存在同名源文件**，`os.walk(g_proton.default_pfx_dir)` 遍历不到它，正常更新永远不会碰它。
5. **`wine.inf` 检查**：runner 的 `files/share/wine/wine.inf` 中 `wintab32` 为 **0 匹配**；`mscms` 仅 1 处字符串资源引用 `srgb color space profile.icm,"@%11%\mscms.dll,-1"`（这是颜色配置文件字符串资源引用，不是 DLL 注册/安装覆盖项），不会把 `mscms.dll` 覆盖回 builtin。
6. **真实 `proton run` 前后哈希实测**：本轮 `smoke_v2` 与最终 `smoke_v3` 两次完整 `proton run`（含 `setup_prefix`、容器启动、`hsjpro.exe` 运行、正常关窗与 wineserver 启停）前后，生产 `wintab32.dll`、`XWinTabHelper.dll.so`、`mscms.dll`、`icuuc.dll` **四个文件的 sha256 全部不变**，`shortcuts.vdf` sha256 不变。

#### 关于 2026-12-25 05:05:12 CST 计划更新

部署时 `appmanifest_1493710.acf` 实测快照为：`StateFlags=6`（4=已完全安装、2=需要更新，6 表示已安装且挂着更新标记）、`buildid=27263902`、`TargetBuildID=27566432`、`ScheduledAutoUpdate=1798146312` = **2026-12-25 05:05:12 CST**（UTC `2026-12-24T21:05:12Z`）。**后续实测（20:11:45 更新完成）：该更新已于 2026-12-23 20:11:22–20:11:45 提前执行完成**（`content_log.txt` L25453–L25491），当前 `version` 为 `1797844437 experimental-11.0-20261221-x86_64`、`buildid=27566432`、`StateFlags=4`、`ScheduledAutoUpdate=0`；更新后生产补丁 sha 与 `user.reg` 均未被洗掉。

- 这是 Steam 对 Proton Experimental（appid `1493710`）本身的计划更新，不是游戏 `4071422257` 的文件校验，也不会因为「校验游戏文件完整性」主动洗掉 prefix 补丁（前提是仍是 `11.0` 同 `major.minor` 的普通更新）。
- 更新完成后，建议你跑一次只读 `status`（不用退 Steam 也能跑）确认：两补丁 sha 仍为 `e9e10140…` / `e8c5382b…`、识别为 `补丁版`，`mscms.dll`/`icuuc.dll` 自检完好，`user.reg` override 仍为 `'native'`。若发现同 `11.0` 更新出现意外覆盖（按源码不应发生），先完全退出 Steam 与画世界再跑 `reapply` 即可。

### 5.3 为什么「同 prefix 切旧版 Proton（`major.minor` 降级）」是灾难【实锤】

**触发条件精确在 `proton:695–704`**：取旧 `old_ver`（如 `11.0-100`）拆出 `old_proton_maj, old_proton_min = 11, 0`，再取新 runner 的 `CURRENT_PREFIX_VERSION` 拆出 `new_proton_maj, new_proton_min`。当满足以下任一条件时：

- `int(new_proton_maj) < int(old_proton_maj)`，或
- `int(new_proton_maj) == int(old_proton_maj) and int(new_proton_min) < int(old_proton_min)`

即**跨 `major.minor` 降级**（典型：你在 Steam「属性 → 兼容性」里手动把画世界强制改成 Proton `10.0` / `9.0` / `8.0`，或某个 `major.minor` 更低的 GE-Proton 如 GE-Proton `10-x` 去跑这个已经是 `11.0` 的 prefix），Proton 会进入 `:704 log("Removing newer prefix")` 分支：

1. `:705` 暂存 `MachineGuid`（`system.reg` 里的机器 GUID）；
2. **`:709` 调用 `self.remove_tracked_files()`**；
3. **`:713–714` 删除 `pfx/creation_sync_guard`**。

**`remove_tracked_files`（`proton:656–678`）做什么**：

- 逐行读取 `tracked_files`，拼出 `path = self.prefix_dir + f.strip()`（`self.prefix_dir` 指向 `.../pfx/`）；
- 只要路径存在且 `os.path.isfile(path) or os.path.islink(path)` 就执行 `os.remove(path)`（`:667`）——**它完全不检查这个文件现在是不是已经被你替换成非 builtin 补丁的普通文件**！只要当初安装时写进了 `tracked_files` 名单，见名就删；对目录项则最后尝试 `os.rmdir`（非空目录保留，`:670–675`）；
- 删完后 `os.remove(self.tracked_files_file)`（`:677`）删掉 `tracked_files` 名单本身，`os.remove(self.version_file)`（`:678`）删掉 `compatdata/4071422257/version`。

**随后连锁反应**：回到 `setup_prefix` 主流程，因为 `creation_sync_guard` 已在 `:714` 被删，`:1006` 条件成立 → 调 `copy_pfx()`（`:1010`）从默认模板补回缺失文件、重建 `tracked_files` 和 `version`，而 `user.reg` 已被删掉 → Wine 按默认模板**重建全新 `user.reg`**。

**当前 `tracked_files`（实测 2,107 行）精确命中行号**：

| 行号（1-based） | `tracked_files` 里的路径 | 降级时后果 |
| ---: | --- | --- |
| **第 1 行** | `user.reg`（全名单含 `user.reg` 的只有这一行） | **整个 `pfx/user.reg` 被删！** `"wintab32"="native"` 覆盖项以及该 prefix 所有用户级 Wine 注册表配置一起丢失 |
| 第 936 行 | `drive_c/windows/syswow64/wintab.dll` | 32 位 `wintab.dll` 被删（与 64 位 `wintab32.dll` 不同名，顺带列出） |
| **第 941 行** | `drive_c/windows/syswow64/mscms.dll` | 32 位 `mscms.dll` 路径在名单内会被删（若存在） |
| **第 968 行** | `drive_c/windows/syswow64/wintab32.dll` | 32 位 `wintab32.dll` 被删（本 prefix 主程序为 64 位） |
| **第 1873 行** | `drive_c/windows/system32/mscms.dll` | **64 位原兼容补丁 `mscms.dll` 被删！** 但 `shortcuts.vdf` 的 LO 里 `mscms=n`（native-only，不允许 builtin 兜底）还在 → 需要 `mscms` 的地方加载 native 失败！ |
| **第 1896 行** | `drive_c/windows/system32/wintab32.dll` | **我们的 PE v2 补丁 `wintab32.dll` 被删！** 随后 `copy_pfx()` 把 Proton builtin `db35e6fe…` 拷回来 → 数位板退回「对 Qt `HWND_MESSAGE` 不给压力包」的原生 Wine WinTab |

- `XWinTabHelper.dll.so` 在 `tracked_files` 中 **0 命中**：降级不会直接删这个 `.so` 文件，但 PE 包装 DLL 已被换成 Proton builtin，`.so` 根本不会被加载。
- `APPDIR/icuuc.dll`（`P/drive_c/Program Files/HuashijiePro/icuuc.dll`）不在 `tracked_files` 中：**不受 `remove_tracked_files` 删除影响**，降级后仍保留。
- `shortcuts.vdf`（Steam 用户级配置文件，不在 prefix 内）**不会被 Proton 脚本删除或改写**：所以降级后 LO 仍写着 `WINEDLLOVERRIDES=mscms=n;wintab32=n,b ...`，正是「`mscms=n` 还在但 `mscms.dll` 被删了」造成错配。

**预防铁律**：

- **绝不要**在 Steam「属性 → 兼容性」里给这个非 Steam 快捷方式手动勾选并切换到比 `11.0` 更旧的 Proton / GE-Proton 大版本——只要 `major.minor` 变小就会触发上述删除（反过来 `11.0` → 旧版再切回 `11.0` 同样已经在降级那一刻把文件删了）。
- 想测试其他 Proton 版本的效果，正确做法是**另建独立的测试快捷方式 + 全新独立 prefix**去试，绝不在 `compatdata/4071422257` 生产 prefix 上做升降级实验。但考虑到 `/home` 现在只剩 **2.7 GB** 可用空间，**当前阶段也不建议新建测试 prefix**（一个 Proton prefix 加上 shader cache 很容易吃掉数百 MB 到数 GB）。

### 5.4 误降级后的完整恢复 SOP

如果你不小心在 Steam 界面切了旧版 Proton，看到游戏启动异常、`status` 报 `mscms.dll` 缺失/异常、`wintab32.dll` 变成非补丁哈希、`user.reg` override 变成 `None`，按下面顺序恢复（全程用 Python/工具原子写，不需要重装游戏、不动 `drafts/`、不动 `user=`）：

1. **先在 Steam 兼容性里把版本切回默认 `Proton - Experimental`（不强制指定旧版本）**：这一步本身不要用旧 runner 去启动游戏。降级还会删掉 `compatdata/4071422257/version` 并写回当前 runner 的版本；先把 runner 切回 `11.0` Experimental，可避免你恢复完补丁后下次启动又触发一次降级删除。
2. **完全退出画世界 Pro 和 Steam 客户端**（Steam 托盘图标右键「退出」，确认后台 `steam` 进程退出）。先跑一次只读 `status`：
   `python3 "/home/<user>/Documents/Codex/2026-12-23/x20-steam-proton-huashijie-pro-gg/outputs/hsj_tool.py" status`
   确认底部 `进程状态` 为 `steam_pids=[], hsjpro_pids=[], prefix_wineservers=[]`（若不为空先等几秒再跑，不要带着 wineserver 写文件）。
3. **恢复两个数位板补丁二进制（PE v2 + helper v4）**：
   - 执行：`python3 "/home/<user>/Documents/Codex/2026-12-23/x20-steam-proton-huashijie-pro-gg/outputs/hsj_tool.py" reapply`
     （或 `bash "/home/<user>/Documents/Codex/2026-12-23/x20-steam-proton-huashijie-pro-gg/outputs/画世界-状态与切换.sh" reapply`）
   - 它会先检查 Steam/app/wineserver 已退出，再核对 [patched-binaries/wintab32.dll](../../dist/wintab32.dll) 与 [patched-binaries/XWinTabHelper.dll.so](../../dist/XWinTabHelper.dll.so) 的 sha256 分别等于 `manifest.deployed_sha256`（`e9e10140…` 与 `e8c5382b…`），然后原子写入 `system32/` 并回读校验（`mode=0664`）。
   - **如实知道它的边界**：`reapply` 只恢复这两个文件，**不恢复 `mscms.dll`、不写 `user.reg`、不改 LaunchOptions**。所以必须接着做第 4 步恢复 `mscms.dll`。
4. **恢复被删的 `mscms.dll`（Python 原子恢复，可整段复制运行）**：
   - 先重跑一次上面的 `status`，看 `既有兼容补丁自检` 一行：若 `mscms.dll` 已显示「原兼容补丁完好」可跳过；若显示缺失/异常，运行下面这段 Python（它会先核对备份哈希，再在目标同目录写临时文件并 `os.replace` 原子替换；**绝不写穿符号链接**）：

```python
import hashlib, os, stat, tempfile
from pathlib import Path

src = Path("/home/<user>/Documents/Codex/2026-12-23/x20-steam-proton-huashijie-pro-gg/outputs/backup-20261223-153226/compat-patches-backup/mscms.dll")
dst = Path("/home/<user>/.local/share/Steam/steamapps/compatdata/4071422257/pfx/drive_c/windows/system32/mscms.dll")
expect = "68c9e587468c3e82f072ece3869fe6a50f1f215a3c8c0be1c9181eb8c3c50083"

data = src.read_bytes()
assert hashlib.sha256(data).hexdigest() == expect, "备份 mscms.dll 哈希异常，停止写入"
fd, tmpname = tempfile.mkstemp(prefix=".mscms-restore-", dir=str(dst.parent))
tmp = Path(tmpname)
try:
    with os.fdopen(fd, "wb") as f:
        f.write(data)
        f.flush()
        os.fsync(f.fileno())
    os.chmod(tmp, 0o664)
    if dst.is_symlink():
        dst.unlink()  # 只删链接本身，绝不跟随写穿共享目标
    os.replace(tmp, dst)
finally:
    if tmp.exists():
        tmp.unlink()
assert hashlib.sha256(dst.read_bytes()).hexdigest() == expect
print("mscms.dll 已原子恢复并校验 sha256 通过，mode =", oct(stat.S_IMODE(dst.stat().st_mode)))
```

5. **核对 LaunchOptions 与 `user.reg` override（多数情况下不用手改注册表）**：
   - `shortcuts.vdf` 不在 Proton 降级删除范围内，LO 里的 `WINEDLLOVERRIDES=mscms=n;wintab32=n,b WINE_SIMULATE_WRITECOPY=1 mesa_glthread=false %command%` 通常还在——用 `status` 核对一遍。
   - `reapply` 不改 `user.reg`，所以降级重建后的 `user.reg` 里 `wintab32` override 可能显示为 `None`。**只要 LO 里 `wintab32=n,b`（`n` 优先 = native first，`b` 兜底 = builtin fallback）还在**，且 `system32/wintab32.dll` 已是第 3 步恢复的 native PE v2，Wine 加载 `wintab32` 时就会优先加载这个 native 补丁 DLL，**不需要你手动去编注册表**。`user.reg` 里的 `"wintab32"="native"` 只是额外的双保险；如果 LO 里的 `wintab32=n,b` 也被你手动删了且 override 显示 `None`，再告诉我用字段级工具帮你合并恢复，不要整份覆盖 `user.reg`。
6. **最后全面只读核验后再开 Steam 启动游戏**：
   - 运行 `status`，确认：两补丁 sha 为 `e9e10140…` / `e8c5382b…` 且识别 `补丁版`、`mscms.dll=原兼容补丁完好; icuuc.dll=原兼容补丁完好`、`WINE_SIMULATE_WRITECOPY='1'`、`api='1'`、`AllowOverlay=0`、LO 含 `wintab32=n,b` 与 `mscms=n`。
   - 确认 Steam「属性 → 兼容性」保持默认 Proton Experimental，再启动画世界验证。

### 5.5 为什么否决「复制一份 Proton runner 到 `compatibilitytools.d` 锁死版本」

附录 C 在基线审计阶段曾提出「复制 runner 到 `compatibilitytools.d` 锁版本」的候选建议，主控权衡后**明确未采纳**（附录 C 顶部补充说明也已写明）：

1. **磁盘余量不允许**：实测 `Proton - Experimental` 目录占 **1.5 GB**，`/home` 当前只剩 **2.7 GB** 可用（`Use%` 100%），复制一份会立刻吃掉过半剩余空间，带来 Steam 更新/着色器缓存写入 ENOSPC 的风险。
2. **锁版本反而放大误降级风险**：自定义 runner 一旦停止维护或被 Steam 自动更新甩开 `major.minor`，你或 Steam 切回默认 Proton 时更容易发生同 prefix 跨版本回退，直接踩 `remove_tracked_files()` 的雷。
3. **没有必要**：同 `11.0` 普通更新在源码和实测中都不洗普通文件补丁（见 5.2），保留默认 Proton Experimental 即可正常拿到安全与兼容性更新。

---

## 6. 工具使用与安全审计结论

本章所有行号均对应**当前最终交付版** `hsj_tool.py`（共 **1256 行**，sha256 `5689bd40db10373120f2f843f0a3a46a57b9b4c4b53e24010ab271a67cb47d2b`）。它在 2026-12-23 20:36 相对 `399e0953…` 仅改了 `:345`、`:684`、`:690`、`:757–762` 共 **8 行**（全部为单行等行替换，无行增删），因此本章引用的所有行号在 `399e0953…` 与 `5689bd40…` 中完全一致。附录 F 正文里的行号对应审计基线原版（1008 行，短 sha `da85405f…`）或 A3 中间修复版（sha `3a88cf01…`），与最终版行号不同属正常偏移；附录 F 顶部说明与 [附录 G](审计附录/附录G-Steam启动分号截断与mscms兜底修复.md) 已给出这一口径。

### 6.1 四个交付工具文件与部署要求

| 文件（点击打开） | SHA256 | 权限 | 作用 |
| --- | --- | --- | --- |
| [hsj_tool.py](../../tools/hsj_tool.py) | `5689bd40db10373120f2f843f0a3a46a57b9b4c4b53e24010ab271a67cb47d2b` | `0755` | 核心 Python CLI，全部检查、原子写入、脱敏与回滚逻辑都在此；20:36 等行号补上 `set_env_token` 分号值自动加引号与 `status` 分号警告/`mscms` override 显示 |
| [画世界-状态与切换.sh](../../tools/画世界-状态与切换.sh) | `90b79e5080a07fd86db71df1758e58bfeec7c32695966b7bcce252622d4bb88d` | `0755` | 无参数时执行 `status`；有参数时原样透传给 `hsj_tool.py` |
| [画世界-一键回滚.sh](../../tools/画世界-一键回滚.sh) | `c370193bb37ea58a8184341c4ba06e3c9ae6ac4091dcb1846685e558d53c1302` | `0755` | 执行 `rollback` 并原样透传 `--only` / `--force` / `--manifest` 参数 |
| [画世界-收集诊断信息.sh](../../tools/画世界-收集诊断信息.sh) | `7efd39132ea75bbae68dcc49246dc8c133b6c1626add761d05d7ebf082163f28` | `0755` | 执行 `diag`；可透传一个输出目录参数 |

部署与参数纪律（【实锤】）：

- **4 个文件必须放在同一个目录**：三个 `.sh` 都用脚本自身所在目录 `DIR` 拼出 `"$DIR/hsj_tool.py"` 调用。若只把 `.sh` 单独拷到别处而漏拷 `hsj_tool.py`，Python 找不到文件会返回 `rc=2` 并在做任何修改前失败（M8 已用沙盒实测确认安全失败，不会误改文件）。
- **不支持 `--yes` / 交互确认**：工具不接受 `--yes`，传未知参数会报 `SystemExit("未知参数 ...")` 非零退出。它的安全模型是「**进程守卫 + 写前全量预检 + 原子替换 + 写后回读校验 + 非零退出码如实报告**」，而不是靠人敲 `y` 兜底。
- **解释器与编码**：直接用系统 `python3` 运行即可，纯标准库实现，无第三方依赖。只读调用建议带 `PYTHONDONTWRITEBYTECODE=1`，避免在 `outputs/` 生成 `__pycache__`。

### 6.2 命令速查、`on/off` 方向与精确进程守卫矩阵

#### 先看清 `on/off` 的方向（最容易记反的三组）

| 命令 | 实际效果 | 当前推荐状态 | 说明 |
| --- | --- | --- | --- |
| `set-glthread off` | **加上** `mesa_glthread=false`（小写） | **推荐 `off`** | 关闭 Mesa GL 线程；`set-glthread on` 是**移除** `mesa_glthread=false` 环境变量项 |
| `set-overlay off` | 把快捷方式 `AllowOverlay` 改为 `0` | **推荐 `off`** | 关闭 Steam Overlay；`set-overlay on` 是改回 `AllowOverlay=1` |
| `set-tablet-log off` | **移除**工具管理的 `XWINTAB_LOG` 变量 | **推荐 `off`**（平时关） | 只在排查数位板问题时临时 `on`；`off` 只删 `%command%` 前工具管理段里的该项，**不会删你自己手写在 `%command%` 后面的 `XWINTAB_LOG=1`** |
| `set-refresh-client-area default` | 移除 `QT_WINDOWS_GL_REFRESH_CLIENT_AREA` | **推荐 `default`** | 见 4.6：该变量盲开有副作用，保持 Qt 默认 |
| `set-draw-type 0` | 不创建目标哨兵，只清理非目标的 **0 字节普通**哨兵 | **基线 `0`** | 仅在第 4.7 节单变量 A/B 时临时切 `3` / `2` / `1`，测完回 `0` |

注意：Mesa 的 `mesa_glthread` 认**小写 `false`**；大写环境变量名 `MESA_GLTHREAD=0` 或 `mesa_glthread=0` 都不是推荐写法，工具统一写 `mesa_glthread=false`。

#### 命令清单（写操作前请完全退出 Steam 与画世界）

下面命令块里，`status` 和 `diag` 是只读/不改配置的（`diag` 只在输出目录写诊断包），其余全部是**写操作**。为了最稳妥，建议执行任何写操作前：**正常退出画世界 → 在 Steam 托盘菜单完全退出 Steam（不是只关窗口）→ 确认 `status` 里 `steam_pids=[]`、`hsjpro_pids=[]`、`prefix_wineservers=[]`**。

```bash
# 以下 PYTHON/目录路径均为绝对路径，可直接复制
PY=/usr/bin/python3
D="/home/<user>/Documents/Codex/2026-12-23/x20-steam-proton-huashijie-pro-gg/outputs"

# 1) 只读查看状态（随时可跑，不改任何文件）
PYTHONDONTWRITEBYTECODE=1 "$PY" "$D/hsj_tool.py" status
bash "$D/画世界-状态与切换.sh"

# 2) 以下写操作执行前：先正常退出画世界，并完全退出 Steam
# 默认回滚（5 项：wintab + launchoptions + overlay + draw-type + ini-api）
bash "$D/画世界-一键回滚.sh"
# 只强制刷回两个补丁 DLL 备份（不动 LaunchOptions / Overlay / INI）
bash "$D/画世界-一键回滚.sh" --only wintab --force
# 只回滚启动项 / 只回滚 ini api
bash "$D/画世界-状态与切换.sh" rollback --only launchoptions
bash "$D/画世界-状态与切换.sh" rollback --only ini-api

# 从备份恢复补丁二进制（只恢复两个 DLL，不改 LO / user.reg / mscms）
PYTHONDONTWRITEBYTECODE=1 "$PY" "$D/hsj_tool.py" reapply

# pc_draw_type 单变量切换（先退净 Steam 和画世界，重启画世界后再看日志）
bash "$D/画世界-状态与切换.sh" set-draw-type 3
bash "$D/画世界-状态与切换.sh" set-draw-type 0

# glthread / Overlay / 自检日志 / 客户区刷新
bash "$D/画世界-状态与切换.sh" set-glthread off
bash "$D/画世界-状态与切换.sh" set-glthread on
bash "$D/画世界-状态与切换.sh" set-overlay off
bash "$D/画世界-状态与切换.sh" set-tablet-log on
bash "$D/画世界-状态与切换.sh" set-tablet-log off
bash "$D/画世界-状态与切换.sh" set-refresh-client-area default

# 收集诊断信息（只读配置与日志，输出到家目录；也可在最后加一个输出目录绝对路径）
bash "$D/画世界-收集诊断信息.sh"
bash "$D/画世界-收集诊断信息.sh" "/home/<user>"
```

#### 精确进程守卫矩阵（按最终代码逐行核对）

工具的进程守卫函数有三个粒度：`require_steam_closed()`（`:168`，检查 `steam_running()` `:88`）、`require_app_closed(check_wineserver=...)`（`:174`，检查 `app_running()` `:110`；`check_wineserver=True` 时同时检查 `prefix_wineservers()` `:148`，后者按 `/proc/<pid>/environ` 匹配当前 `compatdata/4071422257` 或 prefix 路径，不会误伤其他游戏的 wineserver）。**所有守卫都在第一次写盘之前执行**，触发时抛 `SystemExit`（`rc=1`）并打印 `[拒绝执行] 检测到 ... 正在运行`，受保护文件零改动。

| 子命令 | Steam 运行中 | 画世界主进程运行中 | 仅本 prefix wineserver 残留 | 代码位置 |
| --- | --- | --- | --- | --- |
| `status` | 允许（只读） | 允许（只读） | 允许（只读） | `:682` 起，无任何写盘 |
| `diag` | 允许（不改配置） | 允许（不改配置） | 允许（不改配置） | `cmd_diag` `:1014–1131` |
| `set-draw-type` | **拒绝** | **拒绝** | **拒绝** | `:472–473` 同时 `require_steam_closed()` + `require_app_closed(check_wineserver=True)` |
| `set-glthread` / `set-overlay` / `set-tablet-log` / `set-refresh-client-area` | **拒绝** | **拒绝** | **拒绝** | `main` `:1197/1205/1210/1217` 先 `require_app_closed(check_wineserver=True)`，再进 `update_shortcut`（`:412`）默认 `check_steam=True` 在 `:415` 调 `require_steam_closed()`，最后才在 `:447` `atomic_write_bytes` |
| `reapply` | **拒绝** | **拒绝** | **拒绝** | `:1138–1139` 同时两项全查 |
| `rollback`（默认全量 5 项） | **拒绝** | **拒绝** | **拒绝** | `:857–862` 三类条件全部命中 |
| `rollback --only wintab` 或 `--only ini-api`（或两者） | 允许（不查 Steam） | **拒绝** | **拒绝** | `:857–858` `selected & {"wintab", "ini-api"}` → `check_wineserver=True` |
| `rollback --only draw-type` | 允许（不查 Steam） | **拒绝** | 允许（不查 wineserver） | `:859–860` `require_app_closed(check_wineserver=False)` |
| `rollback --only launchoptions` / `--only overlay`（或两者） | **拒绝** | 允许（不查 app） | 允许（不查 wineserver） | `:861–862` `require_steam_closed()` |

`--only` 的项目白名单是 `ALLOWED_ROLLBACK_ITEMS = {"wintab", "launchoptions", "overlay", "draw-type", "ini-api"}`（`:774`），默认全量集合见 `:850`。只要含未知项或拆分后为空集，在 `:851–853` 直接 `SystemExit`，不会静默忽略拼错的名称（L2 修复）。

为什么 `rollback --only` 故意按资源粒度守卫？因为它只改该项资源：改 `launchoptions` 只写 `shortcuts.vdf`（Steam 退出才不会把 VDF 覆写回去），改 `wintab` 只换 prefix 里的 DLL（画世界和 wineserver 退出才不会占用/覆盖）。但**人工操作时统一先退净 Steam 和画世界最不容易出错**，也不需要记上面这张子集表。

### 6.3 `app_running()` 真机盲点修复与最终版相对 A3 补丁的增量

#### 1. `Mb108UiThread` 导致旧进程检测漏检（主控实测抓出并已修，【实锤】）

- **问题**：Qt/引擎启动后会把画世界主进程的 `/proc/<pid>/comm` 从 `hsjpro.exe` 改成 **`Mb108UiThread`**。A3 中间修复版（`3a88cf01…`）的 `app_running()` 只查 `comm == "hsjpro.exe"`，在画世界真正运行起来后反而会漏判——也就是说画世界开着时跑 `rollback` / `reapply` 仍可能放行。
- **修法（`hsj_tool.py:110–145`）**：
  1. 保留原有 `comm == "hsjpro.exe"` 快速命中；
  2. 其余进程排除 `pid == os.getpid()`（防止工具自身 cmdline 含 `hsjpro` 自匹配）后，要求候选满足 `cmdline`（小写）含 `hsjpro` **或** `comm == "Mb108UiThread"`；
  3. 并且必须进一步核实 `/proc/<pid>/maps` 中存在 `hsjpro.exe` 映射行，**或** `/proc/<pid>/exe` 软链接目标以 `hsjpro.exe` 结尾，才认定为主进程。
  - 这保证了「仅仅命令行里带 `hsjpro` 字样的 shell 脚本」「仅仅 `comm` 被改成 `Mb108UiThread` 的无映射桩进程」都不会误报，同时真正运行中的 Wine PE 主进程即使 `comm` 改名也能被抓到。
- **验证结果**：
  - 单元与桩测试 `app_running_fix_test.json`：`all_pass=True`。`Mb108UiThread` + memfd 映射命中、`comm` 任意但 cmdline+maps 命中、纯 `comm=Mb108UiThread` 无映射**不误报**、`bash -c` 命令行带 `hsjpro` **不误报**、老版 `comm=hsjpro.exe` 仍命中，5 类预期集合完全相等。活着的桩进程让 `set-draw-type 2` 返回 `rc=1` 且零文件改动、哨兵未创建；桩退出后 `rc=0` 正常创建哨兵。
  - 真机进程实测（此前隔离冒烟在 Xvfb 中启动真实画世界期间）：`hsj_tool_app_running_detects_real_prod=True`，抓到活进程 PID 且该进程 `comm` 确实已是 `Mb108UiThread`。

#### 2. 最终 `399e0953…` 在 A3 `3a88cf01…` 之上额外合入的改动（逐 diff 核对）

A3 的 `fixed/hsj_tool.py` 并不是交付终点。主控在其上又合入了以下增强，全部包含在最终 `outputs/hsj_tool.py` 中：

（注：本节标题的「最终 `399e0953…`」指 20:36 之前的合并阶段；20:36 又在 `399e0953…` 之上做了 8 行等行号的引号与 `status` 修复得到现行 `5689bd40…`，见下文 8.4 节与 [附录 G](审计附录/附录G-Steam启动分号截断与mscms兜底修复.md)。）

- **补齐 `set-draw-type` 的 Steam 与 wineserver 守卫**（`:472–473`）：A3 版这里只有 `require_app_closed()`（不含 wineserver、不含 Steam），最终版改为 `require_steam_closed()` + `require_app_closed(check_wineserver=True)`。
- **给四个 VDF `set-*` 显式加 `require_app_closed(check_wineserver=True)`**（`:1197/1205/1210/1217`），在读取与合并 token 前就拦住运行中的画世界。
- **给 `reapply` 补上 `require_steam_closed()`**（`:1138`）。
- **`status` 三项只读信息增强**（`:698–766` 区间）：
  - DLL 行明确打印 `普通文件` / `符号链接(非普通文件!)`，悬空软链单独提示；
  - 新增「既有兼容补丁自检」行，按 `manifest.preserved_compat_patches` 核对 `mscms.dll`、`icuuc.dll` 的 sha256 与 `WINE_SIMULATE_WRITECOPY` 是否为 `'1'`；
  - 新增 `user.reg` 中 `hsjpro.exe` 的 `wintab32` override 只读显示（正则匹配 `[Software\\Wine\\AppDefaults\\hsjpro.exe\\DllOverrides]` 段）。
- **L1 两项在最终版均已闭环**：附录 F 正文 L1 末尾「DLL 符号链接标注小注未加」对应 A3 当时的中间补丁版；最终版 `:699` 已加上符号链接/普通文件标注，且 `status`（`:690`）与 `update_shortcut`（`:451–453`）打印 `LaunchOptions` 前都已过 `redact_bytes` 脱敏。所以最终版 L1 无遗留缺口。

### 6.4 各子命令逐项行为解读

#### `status`（`:682` 起，完全只读）

本轮真实运行 stdout 共 15 行（完整逐字节文本已夹逼比对两次一致），逐行含义如下：

| 输出行（当前实测值） | 含义与判读 |
| --- | --- |
| `prefix: .../compatdata/4071422257/pfx` | 目标 Steam 兼容前缀路径 |
| `目标快捷方式: 键='1' AppName=HuashijiePro appid=-223545039 AllowOverlay=0` | `shortcuts.vdf` 中本地快捷方式键 `'1'`（对应画世界 Pro）及其 Overlay 开关；不会动键 `'0'` |
| `LaunchOptions: 'WINEDLLOVERRIDES=mscms=n;wintab32=n,b WINE_SIMULATE_WRITECOPY=1 mesa_glthread=false %command%'` | 当前启动参数（打印前已过 `redact_bytes`） |
| `[警告] LaunchOptions 含未加双引号的分号(;)环境变量赋值，经 Steam /bin/sh -c 会被截断（如 WINEDLLOVERRIDES 丢失）；请改为 NAME="a;b" 形式。` | **20:36 起新增提示**：只在检测到未加单/双引号的分号赋值 token 时出现。当前 VDF 尚未手动清理，故会出现这行警告——属预期提醒，因 `user.reg` 已有 `mscms=native` 兜底而不影响启动；按附录 G §6.2 清理 LO 后即消失 |
| `mesa_glthread=false 生效项: 'false'（小写才有效）` | 从 LO 解析出的 `mesa_glthread` 值；小写 `'false'` 才是 Mesa 识别的关闭值 |
| `XWINTAB_LOG 自检日志开关: None` | **仅检查 `%command%` 之前工具管理段**里的 `XWINTAB_LOG`。若你自己在 `%command%` 后手写 `XWINTAB_LOG=1`，这一行仍可能显示 `None` |
| `QT_WINDOWS_GL_REFRESH_CLIENT_AREA: None` | 未设置该变量（推荐保持 None / default） |
| `pc_draw_type 哨兵: 0（目录 .../AppData/Local/HuashijiePro）` | 哨兵检查目录是 `AppData/Local/HuashijiePro`（**不是** `config/` 子目录）；`0` 表示当前没有 `1/2/3` 档哨兵 |
| `hsjpro.ini [tabletInput] api = '1'（应保持 '1'，不要切 0）` | INI 的 tablet 输入后端保持 WinTab（`1`） |
| `wintab32.dll: 普通文件 size=249142 sha256=e9e10140…`、`XWinTabHelper.dll.so: 普通文件 size=101688 sha256=e8c5382b…` | 两个生产补丁均为普通非链接文件，尺寸和完整 sha 与 v2 / v4 一致 |
| `补丁识别（依据 .../manifest.json）: wintab32=补丁版, helper=补丁版` | 对照 manifest `deployed_sha256` 识别；若被换成第三方或原版会显示对应标签 |
| `既有兼容补丁自检...: mscms.dll=原兼容补丁完好; icuuc.dll=原兼容补丁完好; WINE_SIMULATE_WRITECOPY='1'（期望 '1'）` | 确认部署前你已有的三项兼容修复没有被覆盖或洗掉 |
| `user.reg 中 hsjpro.exe 的 wintab32 DLL override: 'native'，mscms DLL override: 'native'（wintab/mscms 补丁模式均应为 'native'；user.reg 的 mscms=native 可在 LO 分号失效时兜底）` | 同时显示两个 `AppDefaults\hsjpro.exe` override（20:36 起含 `mscms`）。注意本工具 `rollback` 与 `reapply` **都不改 `user.reg`**：默认回滚到 `.orig`（XWinTab v0.5.0 原版）后 `wintab32` override 仍是 `'native'`，含义是「以 native（即 `.orig` 的 XWinTab）加载」，**不是回滚失败**；`"mscms"="native"` 也会一直保留 |
| `Proton runner version: 1797844437 experimental-11.0-20261221-x86_64` | 当前 Proton Experimental 的 `version` 文件内容（20:11:38 前基线快照为 `1796831738 experimental-11.0-20261209-x86_64`） |
| `进程状态: steam_pids=[], hsjpro_pids=[], prefix_wineservers=[]` | 三类相关进程快照；写操作前看一眼是否为空最直观 |

只读性实测：在本轮不同时刻做两次「前后快照夹逼」（跑 `python3 outputs/hsj_tool.py status` 与 `bash outputs/画世界-状态与切换.sh`），两者 `rc=0`、stdout 逐字节完全一致，10 个受保护文件（`shortcuts.vdf`、生产 2 补丁、`mscms.dll`、`icuuc.dll`、`user.reg`、`hsjpro.ini`、`settings.ini`、`manifest.json`、manifest 指针）的 `sha256`/`size`/`mtime_ns` 变化数均为 **0**，且 stdout 不包含 `hsjpro.ini` 中 `user=` 的真实值。

#### `set-draw-type`（`:469–509`）写范围与哨兵保护

- 不只写目录哨兵，还会写一个**状态文件**：先 `ensure_state_dir()`（`0700`）确保 `STATE_DIR`（默认 `~/.local/share/huashijie-pro-tools`，`:32`）存在，再更新其中 `state_file()` JSON 的 `managed_sentinels` 列表（`save_state` `:527`）。这个列表用来区分「工具自己管理的哨兵」和「用户原本就有的文件」。
- **先全量扫描再决定删什么**（`:478–491`）：扫描 `SENTINEL_NAMES`（`:47–51`，即 `pc_draw_type_1/2/3` 各自的无后缀与 `.txt` 共 **6 个名字**）。任何一个是符号链接或非普通文件、或大小非 0 字节，都会**在删除任何文件之前** `raise SystemExit` 保留全部现场。只有确认为 **0 字节普通文件**且目标档位 `!= n` 的才进入待删列表（`:493–495` 用 Python `unlink` 删除文件本身，不跟随链接）。
- 目标为 `1/2/3` 时创建 `pc_draw_type_N.txt`（`atomic_write_bytes`，`0o664`，0 字节，`:497–502`）；`n=0` 不创建任何新哨兵。它**不修改 `hsjpro.ini` 的 `api`、不写 `settings.ini`**。切换后必须**重启画世界并新建/打开画布**才会在日志看到 `opengl pc_draw_type=N`（见 4.5）。

#### `rollback`（`:847–972`）精确回滚范围、保护条件与退出码

默认 `rollback`（不带 `--only`）只处理以下 **5 项**：

| 回滚项 | 做什么 | 关键保护逻辑 |
| --- | --- | --- |
| `wintab` | 把生产 `wintab32.dll` 和 `XWinTabHelper.dll.so` 恢复为 `B` 下的 `.orig` 备份（**sha `80d415cb…` / `359a26ba…`，即任务前已安装的 XWinTab v0.5.0 原版，不是 Proton 自带 builtin**） | 先核对 manifest 备份文件名安全、备份存在且 `is_file()`、备份 sha256 == manifest `sha256`（`:869–881`；源字节读入内存校验，写回走 `mkstemp`+`os.replace` 原子替换目标本身，不写穿目标链接），任一不符在写盘前中止；当前已是原版 sha 则跳过；当前 sha 不是 `deployed_sha256`（即被第三方改过或缺失）且未加 `--force` 时**保护性跳过并记入 `skipped`**（`:887–892`） |
| `launchoptions` | 恢复 `manifest.original_LaunchOptions`（当前为 `'WINEDLLOVERRIDES=mscms=n WINE_SIMULATE_WRITECOPY=1 %command%'`） | 非 `--force` 走 `_plan_rollback_lo_ov`（`:777`）字段级合并，保留用户后来自己加的 env 与 `FOO` 等项、去掉补丁部署项，且不产生重复 `WINEDLLOVERRIDES`、不把 env 放到包装器后面；若 LO 缺少 `%command%` 等非 `--force` 无法安全定位命令的情况会拒绝并提示（见 6.6 第 3 项） |
| `overlay` | 恢复 `manifest.original_AllowOverlay`（当前为 `1`） | 非 `--force` 只回这一项 VDF 字段；`--force` 会把 LO 一并强制对齐原版，可能连带把用户后来改的 `mesa_glthread=true` 改回 `false`（M6 已知语义，见下） |
| `ini-api` | 把 `hsjpro.ini [tabletInput]` 的 `api` 收敛到 `original_hsjpro_api`（当前 manifest 中字符串 `'1'`） | 若 manifest 里是 `'0'`，忽略该桩值并强制收敛为 `'1'`（`:911–918`）；`set_ini_api` 本身也拒绝写 `'0'`（`:616–617`）。**绝不整份覆盖 `.orig` INI**、不动 `user=` 行；已是目标值打印 `[无需修改]` |
| `draw-type` | 清理非 `preexisting_sentinels` 的哨兵 | 尊重 `manifest.preexisting_sentinels`（任务前就存在的哨兵不碰）；只删路径未越界、**非符号链接、普通文件且 0 字节**的哨兵，非空文件或符号链接一律保留（`:923–945`） |

**明确不碰的东西**：`user.reg`（所以 `"wintab32"="native"` 保留，回滚后配合 LO 或 override 仍会以 native 加载 `.orig` XWinTab 原版）、`mscms.dll`、`icuuc.dll`、`settings.ini`、`hsjpro.ini` 的 `user=` 与其他节、`drafts/`、`shortcuts.vdf` 里非 `'1'` 的快捷方式（如键 `'0'`）。

原子性、备份与返回码（【实锤】）：

- **输入类预检全在首个写盘动作之前完成**：manifest 定位与 `--only` 白名单（`:848–853`）、进程守卫（`:857–862`）、备份缺失/文件名越界/备份 sha 与清单不符（`:869–881`）、VDF 目标字段缺失与 `original_LaunchOptions`/`original_AllowOverlay` 非法及 token 合并后丢 `%command%`（`:782–839` 在 `:901` 内存计算）、INI 文件缺失与 `original_hsjpro_api` 非法（`:909–918`）、哨兵路径越界（`:931–932`）全部在第一个写盘循环（`:947`）之前查完，任一报错都是零文件写入（15 项回归第 3–7、9、11、12 项逐一实测 0 写入确认）。预检通过后的写入阶段顺序为：两 DLL 原子写+回读 sha（`:947–950`）→ VDF 经 `update_shortcut` 做序列化/`diff_shortcuts_only` 断言+原子写+回读（`:953–956`、`:438–450`）→ 空哨兵清理（`:960–963`）→ INI 行级原子替换（`:965–966`）。
- **VDF 字段级原子写**：`update_shortcut`（`:412–455`）深拷贝文档后只改 `changed_fields`，序列化再反序列化后用 `diff_shortcuts_only`（`:441`）断言**只有允许字段发生变化**，通过后才备份并 `atomic_write_bytes`（`:447`），写完再回读比对。`shortcuts.vdf` 改前备份在 `~/.local/share/huashijie-pro-tools/backups/shortcuts-*.vdf`，只保留最新 30 个（`:288–296`）。
- **INI 安全写**：保留原有 CRLF/LF/lone CR 行尾与 UTF-8 BOM（M3 修复），备份文件 `0600`、备份目录 `0700` 且只留最新 30 个（避免含 `user=` 的备份撑满磁盘或泄露权限）；`mkstemp` + `os.replace` 原子替换链接本身，绝不写穿符号链接指向的外部文件。
- **不谎报全成功**：只要 `skipped` 非空（例如某个 DLL 被第三方替换而保护性跳过），即使其他项已回滚，最后也在 `:970–971` 抛 `SystemExit("[部分回滚] ... 返回码非 0")`（`rc=1`），绝不打印「全部成功 rc=0」。想强制只刷回两个 DLL 备份（不动你后来改的 LO），用 `画世界-一键回滚.sh --only wintab --force`；只有明确想让 LO 也强对齐原版时，才用全局 `rollback --force`（注意 M6）。

#### `reapply`（`:1134–1163`）

- **只做一件事**：从 `B/patched-binaries/` 把补丁 `wintab32.dll`（v2）与 `XWinTabHelper.dll.so`（v4）原子恢复到生产 prefix。
- 写前检查：两个源文件存在且是普通非符号链接、manifest 里对应 `deployed_sha256` 是合法 64 位 hex、源文件 sha256 等于 `deployed_sha256`（`:1149–1156`）——全部在写第一个文件前查完。写入后 chmod `0o664` 并回读 sha 校验（`:1161`）。
- **它不改的东西**：不改 `LaunchOptions`、不改 `AllowOverlay`、不写 `user.reg`、不恢复 `mscms.dll`、不动 `hsjpro.ini`。结束后打印提示让你核对 LO 里是否有 `wintab32=n,b`。
- **CLI 没有 `set-wintab-override` 子命令**：工具不提供直接改注册表 override 的命令。当前 `user.reg` 已有 `"wintab32"="native"`，即使 LO 里 `wintab32=n,b` 丢了，只要 `system32/wintab32.dll` 是补丁普通文件，override `'native'` 也会加载它；如果两者都没了，不要整份覆盖 `user.reg` 或 `shortcuts.vdf`，找我们做字段级恢复。

#### `diag`（`cmd_diag` `:1014–1131`）

只读采集现场配置与日志尾部，打成一个 `.tar.gz`（`tarfile` 手工构造 `TarInfo`，所有成员都是固定安全文件名、普通文件，绝无 `../` 绝对路径或目录穿越）。**不读取 `drafts/` 画稿目录，不修改 `shortcuts.vdf` / `user.reg` / INI / DLL**。默认输出目录是家目录 `/home/<user>`（`Path.home()`），也可以传一个输出目录参数；同名文件已存在时自动追加 `-1`、`-2` 序号，绝不覆盖旧包（`:1018–1022`，L4 修复）。

| 包内成员 | 内容与上限 | 脱敏处理 |
| --- | --- | --- |
| `00-README.txt` | 静态判读说明（`:1112–1122`） | 纯固定文本 |
| `01-system-and-tablet.txt` | 采集时间、`uname -a`、三类进程 PID 快照、`lsusb`、`DISPLAY=:0` 的只读 `xinput list`（timeout 4s，`:1032–1034`）、sysfs 里 `idVendor=056a` 的设备型号与驱动、Proton `version` 与 acf 的 5 个版本字段 | 整体过 `redact_bytes`（`:1049`） |
| `02-launch-options.txt` | LO、`AllowOverlay`、当前 `pc_draw_type`、`api` | 整体过 `redact_bytes`（`:1059`，S1 修复点） |
| `03-dll-and-registry-hashes.txt` | 5 个 DLL（`wintab32.dll`、`XWinTabHelper.dll.so`、`mscms.dll`、`icuuc.dll`、`qwindows.dll`）的 `exists` 与 sha256；加 `user.reg` 中 `hsjpro.exe` 的 `DllOverrides`/`XWinTab` 相关段节选前 80 行 | `user.reg` 节选**单独**过 `redact_bytes`（`:1081`），合并后的 `03` 整体**不再**过 64hex 脱敏（`:1083`），因此 **5 个 DLL 的 sha256 明文保留**（L3 修复点） |
| `04-app-log-{0..2}-*.tail.txt` | 最新 3 个非符号链接 `hsjpro_*.log`（`:1086` 显式排除 `is_symlink()`）各取尾部最多 1.5MB | 每个成员过 `redact_bytes` |
| `05-keyword-summary.txt` | 最新 2 个日志尾部最多 8MB 内 11 个关键字（`pc_draw_type`、`TabletInputManager`、`StylusPressure`、`no pressure data`、`swap-failed`、`GL error`、`HANG DETECTED`、`Main thread frozen`、`HSJ_WGL_CLIENT_REFRESH`、`pickcolor-begin`、`stylus press`）的计数 + 最多 60 条匹配行 | 整体过 `redact_bytes` |
| `06-XWinTabLog.tail.txt` | `XWINTAB_LOG` 路径（`:42` 的 `PFX/drive_c/users/steamuser/XWinTabLog.txt`）存在且非符号链接时，取尾部 600KB | 过 `redact_bytes` |
| `07-steam-console-crash-lines.txt` | `~/.local/share/Steam/logs/console-linux.txt`（`:45`）尾部 4MB 里含 `tcache/assert/fatal/crash/game stopped/4071422257`（小写匹配）的最后 300 行 | 过 `redact_bytes` |

脱敏规则共 5 组正则（`:978–982`，由 `redact_bytes` `:986` 统一应用）：`user=`（双引号/单引号/无引号三种）→ `user=<REDACTED>`；`token|secret|password|passwd|dictEncryptedSecret` 键值 → 保留键名替换值为 `<REDACTED>`；JWT（`eyJ...` 两段或三段）→ `<JWT_REDACTED>`；`authorization`/`bearer`（兼容 `bearer`/`basic` 前缀）→ 保留头名替换凭据为 `<REDACTED>`；连续 64+ 位 hex → `<LONG_HEX_REDACTED>`。

**本轮对最终版跑了一次真实生产 `diag` 实测**（【实锤】，输出定向到工作区 `work/main/real-diag-check/` 留存证据，未污染家目录与 `outputs/`）：

- `rc=0`，耗时 **0.99 s**，生成压缩包 **214,971 字节（约 210 KB）**，共 **10 个成员**：`00`、`01`、`02`、`03`、3 个 `04`（`hsjpro_20261223.log`、`hsjpro_20261211.log`、`hsjpro_20261129.log`）、`05`、`06`、`07`。
- 10 个成员全部是普通文件、名字全部安全无路径穿越、**没有任何 `draft` 成员**。
- 从真实 `hsjpro.ini` 提取 `user=` 后的真实值（值长 1830 字节，整行含 `user=` 共 1835 字节；全程只取长度与做内存布尔包含比较，未打印、未写入任何 JSON/报告）：**压缩包全量字节中包含真实值的次数 = False（零泄露）**；通用扫描 `user=<非 <REDACTED> 值>` 命中 **0**；JWT 正则命中 **0**；非 `<REDACTED>` 的 Bearer token 命中 **0**。
- `03-dll-and-registry-hashes.txt` 中 **5/5 个 DLL 的实测 sha256 全部明文存在**。
- **关于 `06` 的小提醒**：`status` 显示 `XWINTAB_LOG ...: None` 只代表下次启动的环境变量开关是关的，**不代表磁盘上的旧日志文件已被删除**。实测当前磁盘上就存在 `XWinTabLog.txt`（426,081 B，最后修改时间 2026-12-23 19:23:37，是此前隔离冒烟时开启日志留下的，文件头含 `Using device: 10`，之后未再增长）。只要这个文件还在，跑 `diag` 就会带上它的尾部 600KB 作为 `06`；`set-tablet-log off` 不会删它。所以关日志后跑 `diag` 看到 `06` 里有旧记录是正常的，对照文件内记录时间判断是否为本次复现即可。
- 性能与容量边界：真实包约 210KB；沙盒压测 200MB 稀疏日志 0.542s 出 ~8KB gz，2×200MB 高熵最坏输入 2.278s 出 11.85MB gz，理论未压缩读取量上限约 28MB（1.5MB×3 + 8MB×2 内只取尾部，不会整读超大日志进内存）。
- 隐私提示：`diag` 已脱敏 token/`user=`/密钥/DLL 外的长 hex，但**保留 `uname`（含主机名）与 `lsusb` 设备信息**。发回给我本地分析完全没问题；如果你要发到公开社区，建议先解开看一眼 `01` 里的主机名。

### 6.5 安全审计 15 项（S1/S2、M1–M8、L1–L5）修复结论

审计基线为 1008 行原版 `hsj_tool.py`（短 sha `da85405f…`）。下表逐项给出**原版风险 → 最终交付版（`399e0953…`）状态**。完整复现命令、原始实测输出与 A3 中间补丁位置见 [附录 F 工具安全审计报告](审计附录/附录F-工具安全审计报告.md) 及顶部说明。

| 编号 | 原版问题（附录 F 标题口径） | 最终交付版状态（【实锤】） |
| --- | --- | --- |
| **S1（严重）** | `diag` 脱敏漏引号包裹的 `user="..."`、JWT、非 hex 型 `Authorization`、短密码，`02-launch-options.txt` 完全未脱敏，且完成提示谎报「不含账号 token」；原版 6 组高熵金丝雀漏 5 组 | **已修**。5 组正则覆盖单/双引号与无引号 `user=`、`token/secret/password/passwd/dictEncryptedSecret`、`eyJ...` JWT、`authorization/bearer/basic` 与 64+ hex（`:978–982`）；`00`–`07` 除 `03` 的 sha 明文行与固定 README 外全部过 `redact_bytes`。15 项回归第 14 项（带引号 `user`、裸 `Authorization`、JWT、短密码、LO 里的 secret 全部不漏、DLL sha 保留、无 `drafts`）PASS；本轮另跑 7 组金丝雀自测 `total_canary_hits=0`、`draft_leaked=False`；**本轮真实生产 `diag` 包实测真实 `user` 值零泄露**。补充缓解事实：审计时现网最新 3 个日志里的 4 处 `user=` 本来就是空值，但当时 LO/其他环境变量一旦带 token 仍会泄，现已从根上封住 |
| **S2（严重）** | `LaunchOptions` 裸 `.split()` 分词破坏带引号值与双空格；`set-*`/`rollback` 把 env 插到 `gamemoderun` 等包装器之后变成包装器参数；缺 `%command%` 仍返回 `rc=0`；重复 `WINEDLLOVERRIDES` | **已修**。改用 `get_launch_tokens`（`shlex` 语义）与 `set_env_token` 合并，包装器/`%command%` 位置受控，`WINEDLLOVERRIDES` 用 map 合并（`mscms` 保留在最前）不重复键；缺 `%command%` 且非 `--force` 时在 `:825–827` 写前拒绝。15 项回归第 1–3 项 PASS（含保留 `FOO`/`winemenubuilder`/`mesa=true`、不污染 `gamemoderun`、保留 `"hello  world"` 内双空格、缺 `%command%` 干净报错零写入） |
| **M1** | 半途回滚：`rollback`/`reapply`/`update_shortcut` 校验与写入交错，中途报错留下半回滚状态 | **已修核心风险**。输入类预检（路径、sha、白名单、必填字段、token 合并、路径越界）全部前置到首个写盘前，回归第 3–7、9、11、12 项实测异常输入 **0 文件改动**；每个单文件写入都是 `mkstemp`+`os.replace` 原子替换并回读校验。多文件之间不做「跨文件事务回滚」，但若出现保护跳过会走 `skipped` 非零退出而不是掩盖（设计取舍见 6.4） |
| **M2** | 误导 `rc=0`：第三方 DLL 跳过仍报完成、缺 `.orig` 备份只回滚 LO 也报成功、BOM 头或 `api = 0` 未改却打印「api 已是 1」 | **已修**。第三方修改跳过记入 `skipped` 并最终 `rc=1`（`:970–971`）；缺备份/备份 sha 不符写前中止；BOM 与 `api = 0` 行尾空格/重复 `api` 键正确处理，已是 `'1'` 才打印 `[无需修改]`。回归第 8、10 项 PASS，`repro` `m2` 各子项 `rc` 与行为均符合预期 |
| **M3** | `set_ini_api` 依赖 `assert`（`PYTHONOPTIMIZE=1` 下失效）、丢 lone CR 行尾导致 `api=1user=` 粘连、不拒绝 `api=0`、含 `user=` 的备份 `0664` 且无限累积 | **已修**。全部改为显式 `if ...: raise SystemExit`；逐行保留原始行尾（含 lone CR）与 BOM；显式拒绝 `api=0` 与非数字目标（`:616–617`）；备份权限 `0600`、目录 `0700`、仅保留最新 30 个。回归第 10 项 PASS（覆盖 `api=0` 收敛、BOM、`0600/0700`、lone CR）；另经静态核查最终 `hsj_tool.py` 中 `assert` 语句为 **0 处**，不依赖 `-O` 下会被剥离的 `assert` |
| **M4** | `rollback` 的 `draw-type` 忽略 `preexisting_sentinels`，误删用户原本就有的空 `.txt` 哨兵 | **已修**。`:924` 读取 `preexisting_sentinels` 并在 `:939–940` 跳过；非空文件与符号链接只打印保留不删；`set-draw-type` 同样在删除前全量拒绝非空/非普通文件。回归第 12 项 PASS |
| **M5** | `--manifest` 指向不存在文件静默换用别的 manifest、`reapply --bogus` 位置参数被吞回退默认、指针同时含 `manifest_path`/`manifest_dir` 时忽略前者、备份目录搬迁后仍读旧绝对路径、`info["file"]` 未限纯文件名 | **已修**。`find_manifest`（`:552`）对显式 `--manifest` 不存在直接报错；`reapply` 只接受空参或 `--manifest PATH`（`:1242–1247`），其他参数直接拒绝；指针优先且正确跟随 `manifest_path`；搬迁后按 `manifest` 所在目录解析邻居 `.orig`/`patched-binaries`；`rollback` 校验 `Path(file).name == file`（`:872–874`）。回归第 11、13 项 PASS |
| **M6** | `--force` 作用域过大：想强刷第三方 DLL 的 `--force` 顺手把用户后来改的 `mesa_glthread=true` 覆盖回 `false` | **有意保留的全局语义 + 提供精确替代入口**。代码层面 `rollback --force` 仍表示「连 LO/overlay 也强制对齐原版」（`:798`）；因此报告与工具输出明确指引：**只想强刷 DLL 时请用 `画世界-一键回滚.sh --only wintab --force`**（`--only wintab` 不进入 `:899` 的 LO/overlay 分支，绝不会碰 `mesa_glthread`）。默认不带 `--force` 的 `rollback` 会保留用户后改的 `mesa_glthread`（`:800–801` 打印 `[保留用户后续修改]`） |
| **M7** | 严格进程守卫口径不一致：原版 21 组「命令 × 外部进程」测试里有 11 组在指定进程运行时仍写入（仅 10 组拒绝）；A3 中间版部分 `set-*` 只查 app 不查 wineserver | **默认命令 21/21 拒绝，`--only` 子集按资源粒度（设计如此）**。`process_matrix_post_commfix.json`（36 行 = 12 条命令 × 3 种进程场景）实测见下方矩阵表。M7 口径精确化：附录 F 顶部说明已写明「21/21」指 7 条默认写命令 × 3 类外部进程，不是 `--only` 全排列 |
| **M8** | `.sh` 调同目录 `hsj_tool.py` 的部署约束：`outputs/` 缺 `hsj_tool.py` 时单独拷 `.sh` 出问题；仓库内裸跑脚本无指针时默认 `BACKUP_ROOT` 找不到 `outputs/backup-*` | **交付侧已闭环**。`outputs/` 4 文件已同目录放齐且权限 `0755`；单独拷 `.sh` 缺 `.py` 时实测 `rc=2` 安全失败零改动（`m8` 验证）；本机 `~/.local/share/huashijie-pro-tools/latest-manifest.json` 指针已就位并指向有效 `manifest.json` |
| **L1** | `status`/`update_shortcut` 原样打印 LO（用户若在 LO 放 token 会回显）；`status` 不标注 DLL 是否为符号链接 | **最终版已全修**（注意 F 正文 L1 小注对应中间版）：LO 两处回显均过 `redact_bytes`（`:690`、`:451`），`status` DLL 行已标注 `普通文件` / `符号链接(非普通文件!)`（`:699`） |
| **L2** | `--only` 拼错静默 `rc=0`；`--manifest`/`--only` 缺值抛裸 `IndexError` | **已修**。`ALLOWED_ROLLBACK_ITEMS` 白名单拦截未知项或空集（`:851–853`，`rc=1`）；`--manifest`/`--only` 缺值在 `:1227–1233` 给清晰 `SystemExit`；`reapply` 参数严格校验。15 项回归第 11 项覆盖不存在的 `--manifest` 与 `reapply --bogus`；本轮另对真实 CLI 实测 5 个坏参数（`rollback --only typo-item`、`rollback --only wintab,typo-item`、`rollback --only`、`rollback --manifest`、`reapply --bogus`）**全部 `rc=1`、无 Traceback、10 个受保护文件前后 0 改动**（`work/main/tools-final/l2_cli_real_readonly_abort.json`） |
| **L3** | `diag` 把 5 个 DLL 自身 sha256 也误脱敏成 `<LONG_HEX_REDACTED>` 导致无法核对；`04` 收集日志跟随符号链接 | **已修**。`03` 的 5 个 DLL sha256 明文保留、`user.reg` 节选单独脱敏（`:1070–1083`）；`04` 过滤 `not p.is_symlink()`（`:1086`），`06`/`07` 同样检查 `not is_symlink()`。真实 `diag` 实测 `03` 五个 sha 全在 |
| **L4** | 同一秒内连续两次 `diag` 静默覆盖前一个压缩包 | **已修**。`:1019–1022` `while out_path.exists()` 自动追加 `-1`、`-2` 序号。权威回归第 15 项通过固定 `now_stamp` 的模块级测试断言两次返回路径不同且两个文件都在，实测 PASS |
| **L5** | 拒绝符号链接时提示语「不是普通文件或符号链接」语义写反；`steam_running` 子串匹配理论误拒面（fail-closed 方向） | **文案已修**：`:484` 已改为「不是普通文件（或为符号链接），保留不动，请手动检查。」`steam_running` 子串匹配属 fail-closed（宁可多拦一次也不冒 Steam 覆写 VDF 风险），方向安全，保留现状 |

M7 的 36 组最终实测矩阵（`process_matrix_post_commfix.json`，沙盒进程桩 + `AUDIT_ISOLATE_PROCS=1` 隔离，不碰真实桌面与真实进程）：

| 命令（每组跑 `steam_running` / `app_running` / `wineserver_running` 三场景） | 符合严格预期组数 | 三场景 `rc`（按 steam / app / wineserver 顺序） | 三场景零改动（含 mtime） |
| --- | --- | --- | --- |
| `rollback`（默认 5 项） | 3 / 3 | `1 / 1 / 1` | 是 / 是 / 是 |
| `reapply` | 3 / 3 | `1 / 1 / 1` | 是 / 是 / 是 |
| `set-draw-type 2` | 3 / 3 | `1 / 1 / 1` | 是 / 是 / 是 |
| `set-glthread on` | 3 / 3 | `1 / 1 / 1` | 是 / 是 / 是 |
| `set-overlay on` | 3 / 3 | `1 / 1 / 1` | 是 / 是 / 是 |
| `set-tablet-log on` | 3 / 3 | `1 / 1 / 1` | 是 / 是 / 是 |
| `set-refresh-client-area 0` | 3 / 3 | `1 / 1 / 1` | 是 / 是 / 是 |
| **默认写命令小计** | **21 / 21** | — | **21 / 21 全部零改动** |
| `rollback --only wintab` | 2 / 3 | `0 / 1 / 1` | Steam 场景仅原子替换磁盘 DLL（不动 VDF/进程内存）属资源粒度预期；app/wineserver 场景零改动 |
| `rollback --only ini-api` | 2 / 3 | `0 / 1 / 1` | Steam 场景改 INI 属资源粒度预期；app/wineserver 场景零改动 |
| `rollback --only draw-type` | 1 / 3 | `0 / 1 / 0` | app 场景拒绝并零改动；Steam/wineserver 场景只清理 0 字节空哨兵 |
| `rollback --only launchoptions` | 1 / 3 | `1 / 0 / 0` | Steam 场景拒绝并零改动；app/wineserver 场景只改 LO 字段 |
| `rollback --only overlay` | 1 / 3 | `1 / 0 / 0` | Steam 场景拒绝并零改动；app/wineserver 场景只改 `AllowOverlay` |

注：JSON 里的 `passes_strict_prompt_expectation` 字段对全部 36 行统一按「只要任一外部进程在跑就必须拒绝且零改动」的严格全拒口径计算：7 条默认写命令 **21/21 全为 `True`**；5 条 `rollback --only` 子集只在「该子集自己声明守卫的进程场景」拒绝（故 `strict=True` 分别为 2、2、1、1、1 行），在「不持有该资源的其他进程场景」允许写盘并返回 `rc=0`（`strict=False`）。按**资源粒度设计预期**衡量，36 行行为与代码守卫设计 **36/36 一致**；这里如实保留两种口径的数字，不混为一谈。

### 6.6 合并后回归与交叉验证证据汇总

所有原始 JSON 与日志都保留在工作区 `work/`（不在交付目录 `outputs/` 内，避免混淆），这里列出文件名、关键指标与异常项的诚实解释：

> **20:36 工具版本与 A/B 子断言口径补充**：本节第 1–5 项记录的是 `399e0953…` 阶段的测试产物（原文件仍保留在 `work/main/tools-final/hsj_tool.py`）。20:36 生成现行 `5689bd40…` 后已重跑：权威 15 项回归 **15/15 PASS**（`work/main/lo_mscms_fix/fix-verification-new.json`、`final_tool_regression_summary.json`），A–D 套件差集对比除已说明的 `suite_c` `8-wrappers-runtime` 目录布局项外 `newly_failed_ids` 全为空（`work/main/lo_mscms_fix/suite_differential_vs_399e0953.json`）。另需明确：下面所说「与 A3 `results_*_strict.json` `checks` 0 差异 / `rc=0`」**不代表所有子断言为 `True`**——A3 的 `results_a_strict.json` 与 `results_b_strict.json` 本身就分别有 **10 组**（如非标准 LO 包装器/删移 `%command%`、`--force` 语义、部分回滚提示文案）和 **3 组**（迟到 wineserver 提示文案、极端裸 `\r` INI 行尾、`--manifest`/`reapply --bogus` 严格参数拒绝）记录含 `False` 子项；`399e0953…` 与 `5689bd40…` 均完整保持同一失败子项集合（新增失败 0）。这 13 组的精确 ID 与使用边界逐条列在 [附录 G](审计附录/附录G-Steam启动分号截断与mscms兜底修复.md) §4.4，日常写操作遵守 6.2 规范即可避开这些非标准用法。

1. **A3 四套安全审计套件在最终 `399e0953…`（含 `app_running` 修复与新增守卫）上重跑**：
   - 结果文件：`work/agent-tool-audit/results_a_post_commfix.json`、`results_b_post_commfix.json`、`results_c_post_commfix.json`、`results_d_post_commfix.json`（**原 A3 基线 JSON 未覆盖**，另存 `_post_commfix` 后缀；沙盒跑完已清理，`work/agent-tool-audit/sandboxes/` 当前为空目录）。
   - 四个套件均 `rc=0`。与 A3 基线（`results_a_strict.json` 等，以及 `results_a_final.json` 等）逐项 diff：
     - `a`、`b`、`d`（含 `d_extra`）：`checks` **0 差异**。
     - `c` 仅 2 处预期差异，且都是「交付布局更完整」带来的变化：
       - `8-current-real-outputs-dir` 的 `outputs_currently_has_wrappers_and_py_ready_to_run_directly`：`False → True`（审计当时 `outputs/` 还没放齐 4 个工具文件，现已放齐，所以变 True）。
       - `8-wrappers-runtime` 的 `repo_script_default_BACKUP_ROOT_is_script_dir_not_outputs`：`True → False`（该项检查的是「直接在仓库 `work/` 里裸跑 `.sh` 且无 manifest 指针时的默认 BACKUP_ROOT」；现在家目录已有正式指针 `latest-manifest.json`，工具优先跟随指针指向 `outputs/backup-20261223-153226`，不再回退到脚本旁边的默认 `backup-*` 猜测路径——这正是 M5 期望的指针优先行为）。

2. **15 项修复专项回归（`_run_verify_fix.py`）**：**15/15 PASS**（最终 `fix-verification.json` 15 项 `pass=True`，与修复前 pre-commfix 快照 `fix-verification_pre_commfix.json` 的 `pass` 结论 0 差异）。
   - **诚实披露一次中途 `rc=1` 的真实原因**（不掩盖 `commfix_regression_summary.json` 里的 `verify_fix_rc: 1` 记录）：`commfix_regression_summary.json` 生成时调用的是 `work/agent-tool-audit/verify_fix_summary.py`。该脚本第 10 行写死了路径断言 `assert TOOL == AUDIT_DIR / 'fixed/hsj_tool.py'`（即强制只能测 A3 中间修复版 `3a88cf01…`）。当它被指向含 `app_running` 修复与增强守卫的最终版 `tools-final/hsj_tool.py`（`399e0953…`）时，**在第 10 行就抛 `AssertionError` 退出（`rc=1`），根本没进入任何功能测试**。对应日志 `work/main/tools-final/verify_fix_summary_post_commfix.log` 完整记录了这个 AssertionError，属于**测试夹具锁路径**，不是功能失败。
   - 改用与 `tools-final` 配套的 `_run_verify_fix.py`（第 10 行断言目标等于 `work/main/tools-final/hsj_tool.py`，且该文件与 `outputs/hsj_tool.py` sha256 完全相同）后：首次合并后运行即 15/15 PASS；**本轮在最终生产 manifest 已指向 helper v4（`e8c5382b…`）和 PE v2（`e9e10140…`）的真实状态下又完整复跑一次**，命令为 `PYTHONDONTWRITEBYTECODE=1 PYTHONPATH=<work/agent-tool-audit> AUDIT_TOOL_UNDER_TEST=<work/main/tools-final/hsj_tool.py> AUDIT_ISOLATE_PROCS=1 python3 <work/main/tools-final>/_run_verify_fix.py`，结果 `rc=0`、`FIXED REGRESSION SUMMARY: 15/15 passed`，日志留存于 `work/main/tools-final/verify_fix_v4_manifest.log`，`fix-verification.json` 同步刷新为 15 项全 `pass=True`。

3. **`app_running()` 专项测试**：`work/main/tools-final/app_running_fix_test.json` `all_pass=True`，字段含工具 sha `399e0953…` 与旧版 sha `ecbff44d…`，既验证新识别能力也验证不误伤无关进程（详见 6.3）。

4. **诊断包金丝雀与真实生产诊断双重验证**：
   - 合成金丝雀 `diag_canary_selftest.py`（`xinput` 用桩替代，未触碰真实 `:0`）：`diag_canary_selftest.json` 记录 `tool_sha256=399e0953…`、`rc=0`、7 组高熵 token/`user`/JWT/密码金丝雀 `total_canary_hits=0`、`draft_leaked=False`、`dll_sha256_plaintext_in_03_file=True`、`xinput_stub_used_not_real_display=True`。
   - 本轮真实生产 `diag`（见 6.4 末尾）：`rc=0`、0.99s、214,971 B、10 个普通文件成员、真实 `user` 值与 JWT/Bearer 零泄露、5/5 DLL sha 明文、无 `drafts` 成员。

5. **`repro.py --all` 全量复跑差异的严格归因**（`work/main/tools-final/repro_all_commfix.json` 对比基线 `repro_all_final.json` 与 `repro_all_ref_strict_now.json`）：
   - 顶层 `tool_under_test` 从 `work/main/tools-final/hsj_tool.py` 变为本次测试指向的 `outputs/hsj_tool.py`（两者 sha 相同）。
   - 对 `results` 做逐叶子字段递归比较，把路径里的随机沙盒目录名（`repro-mXx-<8位随机>`）和 INI 备份名时间戳（`hsjpro-YYYYMMDD-HHMMSS-xxxxxx.ini`）归一化后，**全字典只剩 4 个叶子字段不同**，其余所有测试项（含 `m2`、`m5`、`m8` 的返回码、布尔判定、文件改动结果）**100% 完全一致**：
     - `pos-diag-size-and-drafts` 的 `archive_gz_bytes`（2027 → 2029，gzip 头时间戳与 deflate 块的 2 字节正常波动，未压缩总字节数 6026 完全不变）和 `elapsed_seconds`（0.143s → 0.194s，耗时抖动）。
     - `l4-diag-same-second-overwrite` 的 `same_path`（`False → True`）与 `first_archive_overwritten`（`True → False`）：**这是 `repro.py` 测试脚本自身的取文件方式缺陷，不是工具覆盖文件**。`repro.py:513` 用 `next(outd.glob(...))` 取第一个文件记为 `arc1`，第二次跑完又在 `:519–520` 用**未排序**的 `list(outd.glob(...))[0]` 取 `arc2` 读内容——`glob` 返回顺序不保证稳定，一旦两次取到的顺序不同，`arc2` 可能指向 `-1` 新包（里面当然是 `second version`，于是错误算出 `first_archive_overwritten=True`），也可能指回原文件（算出 `False`）。**两次 JSON 里的真实硬指标 `archive_count_on_disk` 都是 `2`、`rc_pair` 都是 `[0, 0]`**，证明磁盘上确实生成了两个并存文件、没有覆盖；再加上权威 `_run_verify_fix.py` 第 15 项用固定时间戳直接断言 `str(p1) != str(p2) and p1.exists() and p2.exists()` 稳定 PASS，L4 不覆盖结论是可靠的。

---

## 7. 3 分钟真机验收清单

这一章需要你在真实桌面亲自操作画世界和 Wacom 板子完成——本任务全程严守红线，**没有在你的真实桌面 `:0` 上落笔、移动光标、注入按键或拔插 USB**，所以「真机物理手写体感和数小时稳定性」标为【待验证】。按下面顺序走一遍，正常情况 3 分钟左右就能确认核心链路。

### 7.1 前置确认（10 秒，只读）

补丁**已经部署到生产 prefix**，你不需要手动复制任何 DLL。

- 刚才实测你的数位板当前就在线：`lsusb` 有 `ID 056a:037a Wacom Co., Ltd CTL-472 [One by Wacom (S)]`（sysfs 端口 `5-1.3`）。如果线松了，先插好。
- 运行只读 `status`：

```bash
PYTHONDONTWRITEBYTECODE=1 /usr/bin/python3 "/home/<user>/Documents/Codex/2026-12-23/x20-steam-proton-huashijie-pro-gg/outputs/hsj_tool.py" status
```

对照这 7 点（【实锤】当前已满足）：

1. 两个补丁 sha 分别是 `e9e10140…`（`wintab32.dll`）和 `e8c5382b…`（`XWinTabHelper.dll.so`），且下一行显示 `wintab32=补丁版, helper=补丁版`。
2. `LaunchOptions` 含 `wintab32=n,b`、`mscms=n`、小写 `mesa_glthread=false`，且 `AllowOverlay=0`。
3. `hsjpro.ini [tabletInput] api = '1'`。
4. `user.reg` override 为 `'native'`。
5. `mscms.dll=原兼容补丁完好; icuuc.dll=原兼容补丁完好; WINE_SIMULATE_WRITECOPY='1'`。
6. `XWINTAB_LOG 自检日志开关: None`（平时关）和 `pc_draw_type 哨兵: 0`（基线不建哨兵）。
7. 初始未开软件时 `进程状态` 三个列表都是 `[]`。

> **不要手动去 Steam 属性界面里点 Overlay 开关做测试**：在 Steam 界面改属性可能整体重写 `shortcuts.vdf`（把不在界面里展示的手写环境变量格式重排，甚至覆盖 LO）。要测 Overlay 开关请用工具的 `set-overlay on/off`。如果你已经在 Steam 界面动过属性，重新跑一次上面的 `status` 核对第 2 点即可。

### 7.2 正常启动（15 秒）

- 正常打开 Steam 客户端，在库里找到 **HuashijiePro（画世界 Pro）** 点「开始」。
- 确认 Steam「属性 → 兼容性」仍是默认 **Proton Experimental**，**不要手动切旧版 Proton 或 GE-Proton**（原因见第 5 章与 7.5 禁忌）。
- 本次从 Steam 真实 UI 点击启动的端到端链路本身标【待验证】（我们此前的隔离冒烟是脚本直接拉起 Proton/wine 启动链验证的，生产 prefix 下 17/17 检查全过，真机只读 `:0` 也验证过 v4 选中 stylus `id=10`）。

### 7.3 画布内 6 组体感测试（约 2 分钟）

> 建议在画世界里**新建一张测试草稿**来画，不要直接拿重要原稿做拔 USB 等测试（虽然补丁不改草稿文件，但画稿保存习惯最重要）。日志文件在 `P/drive_c/users/steamuser/AppData/Local/HuashijiePro/log/` 下的 `hsjpro_*.log`。

| 序号 | 操作（每项约 15–20 秒） | 预期正常表现 | 若异常，对应哪条链路 |
| --- | --- | --- | --- |
| ① 压感与断墨 | 连续做 20 次「轻触落笔 → 逐渐加力画短线 → 抬笔」，再交替重轻各 5 次 | 线条粗细随力度连续变化；抬笔后立刻断墨，不出现收笔后还拖出一条线、或 `no pressure data` 导致的全程无压感/压感恒满 | 问题 1 形态 B（包流压感映射 / `pkButtons` 判断 / `scalePressure`） |
| ② 快速运笔与笔刷同步 | 快速甩折线、急转弯、画圈各 10 次，笔尖快移时穿插悬停急停 | 无瞬移回左上角、无莫名跳点、无「笔停在线条还在飞」；落笔位置跟笔尖尖端正下方一致 | PE v2 的 `item.syncCursor` / 光标同步全局标志修复（问题 1 跳点/鼠标模式混用） |
| ③ 悬停突触首笔精度（20px 判据） | 把笔尖悬停在画布某点上方不动约 1 秒，然后突然快速轻点一下（20 次），换不同位置重复 | 每一次落笔起点都精确落在笔尖正下方，不因「光标位置与包坐标距离 > 20px」被 Qt 误判进 `MouseMode` 而用鼠标位置代替 | Qt `m_absoluteRange=20` / `PenDown` 时 `mouseLocation` 偏离触发 `MouseMode`（3.4 节） |
| ④ 侧键保守策略验证 | **按住笔尖不松画一条长线，中途按住/松开笔侧键 5 次**，继续画完抬笔；再在悬停状态单独按一下侧键观察 | 画长线中途按侧键：**不会触发右键吸色**（日志无 `pickcolor-begin right=true`），**笔画不会被截断成两段**（PE 层只保留笔尖 bit0，压感不被侧键打断）。悬停单独按侧键：核心路径仍可能走 X11 鼠标按钮事件，可能有系统默认行为，这属于保留的兼容边界（3.6 节） | 若长线中途右键吸色或断笔，说明有非 WinTab 路径的鼠标事件混入，取证查 `05` 里 `鼠标按下 RightButton` / `pickcolor` |
| ⑤ 安全拔插恢复（关键「看脸/断连」项） | 在测试画布确认正在正常画后，**拔掉板子 USB 线，等 3 秒，再插回原 USB 口**。插回后**等约 2 秒，不要重启软件**，直接落笔连续画 | 拔线期间软件不崩溃、不卡死冻结；插回后约 1–2 秒内（helper 断连检出 + 2s 活性探测 + worker 重新 `WTOpen` HCTX）笔触自动恢复压感与坐标，无需重启画世界 | 断连状态机与重开 context 链路（3.3 节） |
| ⑥ 花屏首轮快筛（10–15 分钟，可延长到日常时长） | 连续正常画画 10–15 分钟；期间穿插几次**最小化再恢复**、**最大化/还原切换窗口尺寸**（若你平时会这样操作） | 画布与笔刷预览区不出现纯色块、花块、脏矩形残影、局部撕裂或长时间不刷新 | 问题 2（几何/呈现重入与提交时序，见第 4 章；日常数小时才偶发的问题，10–15 分钟没出只能算首轮通过，不算根因已实锤治愈） |

补充说明第 ⑤ 项：如果拔插后第一次落笔没反应，**多等 1 秒再画第二笔**看是否恢复；若超过 10 秒仍完全无压感或无笔迹，按 7.4 流程取证（先记准确拔插和恢复的时间点）。

### 7.4 一旦异常，按这两套流程取证（别先乱改配置）

#### A. 触控/数位板异常（看脸没笔、变鼠标、无压感、拔插不恢复）

1. **先记下三样东西**：异常发生的准确时间（精确到分即可）、刚才做了什么动作（刚启动？刚拔插？刚按侧键？）、异常形态属于哪一种：
   - **形态 A（笔变鼠标）**：画出来像鼠标左键涂抹或右键吸色，压感没了/固定，日志多见 `鼠标按下` / `pickcolor-begin` 而无 `stylus press`。
   - **形态 B（有 stylus 但无压感/压感不对）**：笔能画出线但粗细不跟手，日志有 `no pressure data` 或 `StylusPressure` 异常。
2. **趁现场还在，先跑一遍诊断收集**（只读配置与日志，安全）：

```bash
bash "/home/<user>/Documents/Codex/2026-12-23/x20-steam-proton-huashijie-pro-gg/outputs/画世界-收集诊断信息.sh"
```

   它会打印一个 `/home/<user>/huashijie-proton-diag-*.tar.gz` 路径（同秒重跑会自动加 `-1`，不覆盖）。这个包里有当时的 USB/`xinput` 状态、DLL sha、最近 3 个应用日志尾部和关键字汇总。
3. **再抓一次带 XWinTab 自检日志的复现**（写 LO 前必须先退净软件与 Steam）：
   - 在画世界里正常保存并退出，然后在 Steam 托盘菜单选「退出」，等 10 秒让 wineserver 退净。
   - 开启日志开关：

```bash
bash "/home/<user>/Documents/Codex/2026-12-23/x20-steam-proton-huashijie-pro-gg/outputs/画世界-状态与切换.sh" set-tablet-log on
```

   - 重新打开 Steam，启动画世界，把刚才的触控异常**复现一次**（记下大概时间），然后正常退出画世界、完全退出 Steam。
   - **把开关关回去**（自检日志平时不建议常开，体积会长）：

```bash
bash "/home/<user>/Documents/Codex/2026-12-23/x20-steam-proton-huashijie-pro-gg/outputs/画世界-状态与切换.sh" set-tablet-log off
```

   - 确认已关掉并再收集一次新诊断包（这次包里的 `06-XWinTabLog.tail.txt` 尾部就包含刚复现的日志；注意 `06` 是累积文件尾部，前面也可能混有历史旧记录，按时间看最后一段）：

```bash
PYTHONDONTWRITEBYTECODE=1 /usr/bin/python3 "/home/<user>/Documents/Codex/2026-12-23/x20-steam-proton-huashijie-pro-gg/outputs/hsj_tool.py" status
bash "/home/<user>/Documents/Codex/2026-12-23/x20-steam-proton-huashijie-pro-gg/outputs/画世界-收集诊断信息.sh"
```

   - 确认 `status` 里 `XWINTAB_LOG 自检日志开关: None`。把最新那个 `.tar.gz` 的绝对路径发给我，连同「形态 A / 形态 B、复现时间、拔插时间点」一句话说明即可。若 `status` 里 `XWINTAB_LOG` 仍不是 `None`，多半是 Steam LO 里 `%command%` 后面有你手写残留的 `XWINTAB_LOG=1`（工具只管理 `%command%` 前的部分），在 Steam 启动选项里把那段手写的删掉即可。

#### B. 花屏/色块/残影异常

1. 记一下异常出现前 1 分钟内做过什么：最小化恢复？最大化/拖窗口边缘改尺寸？切出全屏游戏再切回？换笔刷大小/切换画布标签？连续画了多久？
2. 跑 `画世界-收集诊断信息.sh` 拿到诊断包。
3. 把诊断包路径和「窗口动作 + 时间」发给我。我会按第 4.7 节决策树判读（这里你也可以先自己粗看）：
   - 日志里 `HSJ_WGL_CLIENT_REFRESH` / 几何刷新频率异常飙高、`y` 坐标在 `40 ↔ 0` 来回跳或出现负坐标持续漂移（哪怕 `geometry` 峰值没到 200 次/秒），走**分支 A**（窗口几何/呈现重入链，`AllowOverlay=0`、窗口管理器合成状态方向）。
   - 没有几何风暴而是伴随 `swap-failed`（GL `1282`）、`tcache` 崩溃或纯画布像素脏块，走**分支 B**（`pc_draw_type` 单变量阶梯）。
   - 如果你愿意自己先做最小 A/B，严格**一次只改一个变量**（不要在同一时间既换 Proton 又切 draw_type 又开 Overlay）：
     先退净 Steam 与画世界 → 跑 `画世界-状态与切换.sh set-draw-type 3` → 重启画世界并**重新打开画布**画到复现（或满 15 分钟）→ 若没改善再退净后依次试 `set-draw-type 2`、短期 `set-draw-type 1`（`1` 用 `glFinish`，只作短时诊断，可能掉帧，**不建议长期常驻**）→ **测完务必 `set-draw-type 0` 收尾回到基线**。
   - 每次切换后重启画世界开画布，日志里应看到 `opengl pc_draw_type=N`（`diag` 的 `05` 和 `00-README` 都会帮你确认它有没有真的生效）。

### 7.5 验收期间这几件事先别做（避免污染变量）

- **不要设 `XWINTAB_DEVICE`**：除非某个特定机器同时插了两块 Wacom 板需要指定设备。本机自动选择已实测选对 stylus（`Using device: 10`）；且设备 ID 在重插或重启 X 服务后可能变化，硬写死反而更容易造成「看脸」失败。
- **不要把 `.orig` 备份 INI 写回当前 `hsjpro.ini`**，**不要把 `api` 改成 `0`**（`api=0` 是未实现的桩路径，工具也会拒绝写 0），不要动 `user=` 行。
- **不要加这些环境变量**：`MESA_GLTHREAD=0`（大写变量名无效）、`LIBGL_ALWAYS_SOFTWARE=1`（强制 llvmpipe 软件渲染，会把你现在正常的 radeonsi 硬件 GL 4.6 变成真的软件渲染，又卡又掩盖问题）、`QT_WINDOWS_GL_GEOMETRY_TRACE=0` / `QT_WINDOWS_GL_REFRESH_CLIENT_AREA=1`（未证实收益或副作用未清，保持默认）。
- **不要在 Steam 里手动切旧版 Proton 或 GE-Proton 试触控**（会触发跨 `major.minor` 降级清 `tracked_files`，删 `user.reg`、`mscms.dll`、`wintab32.dll`，见 5.3/5.4）。
- **不要手动把 `.orig` DLL 拷进 `system32`**（那是 XWinTab v0.5.0 原版；要临时回原版用一键回滚脚本走校验和原子替换）。

---

## 8. 回滚 / A-B / 排障速查与附录索引

### 8.1 立刻还原（默认一键回滚）

先**正常保存并退出画世界**，再在 **Steam 托盘菜单退出 Steam**（确保 `status` 里三类进程列表为空），然后运行：

```bash
bash "/home/<user>/Documents/Codex/2026-12-23/x20-steam-proton-huashijie-pro-gg/outputs/画世界-一键回滚.sh"
```

- **默认不需要加 `--force`**：当前生产两个 DLL 的 sha256 正好等于 manifest 里的 `deployed_sha256`（PE v2 `e9e10140…`、helper v4 `e8c5382b…`），预检会直接通过并原子替换。
- **默认 5 项回滚后你实际得到的状态**（【实锤】按代码与 manifest 值）：

| 项目 | 回滚后的值 | 说明 |
| --- | --- | --- |
| `wintab`（两个二进制） | `wintab32.dll` sha `80d415cb…`（444,330 B）、`XWinTabHelper.dll.so` sha `359a26ba…`（96,424 B） | **这是 XWinTab v0.5.0 官方原版**（任务开始前你 prefix 里就已经装的版本），**不是 Proton 自带的 builtin `db35e6fe…`** |
| `LaunchOptions` | `WINEDLLOVERRIDES=mscms=n WINE_SIMULATE_WRITECOPY=1 %command%`（若你后来自己加过其他 env，非 `--force` 会保留你的改动，仅把 `mesa_glthread` 与 `wintab32` override 项收敛回原值） | `original_LaunchOptions` 来自 manifest |
| `AllowOverlay` | 回到 `1` | `original_AllowOverlay` 来自 manifest |
| `pc_draw_type` 哨兵 | 清理非 `preexisting_sentinels` 的 0 字节普通文件哨兵（本次 `preexisting_sentinels` 为空） | 非空文件或符号链接不碰 |
| `hsjpro.ini` `api` | 确保为 `'1'` | 本次 `original_hsjpro_api` 就是 `'1'`；即便 manifest 里误写 `'0'` 也会收敛成 `'1'` |

- **回滚明确不改的东西**（重要）：
  - **`user.reg` 不改**：`"wintab32"="native"` override 会继续保留。所以回滚后 Wine 仍然以 `native` 方式加载 `system32/wintab32.dll`——此时加载到的是刚恢复回去的 **`.orig`（XWinTab v0.5.0 原版）**，不会自动退回 Proton builtin 无压感包。`status` 里 `user.reg ... override: 'native'` 后那句「原版应为 None 或 ...」只是工具通用提示文案，这里 `'native'` 正是回滚后的正常状态。
  - `mscms.dll`（你的原兼容补丁 `68c9e587…`）、`icuuc.dll`（`3cbf90e9…`）不动；`WINE_SIMULATE_WRITECOPY=1` 保留在 LO 里不动。
  - `settings.ini`、`hsjpro.ini` 的 `user=` 及其他设置、`drafts/` 画稿、`shortcuts.vdf` 里其他快捷方式（键 `'0'` 等）都不动。
- **如果提示 `[保护跳过]` 或 `[部分回滚]` 且返回码非 0**：说明某个 DLL 当前哈希既不是补丁部署版也不是 `.orig`（可能被第三方工具换过），工具为了不覆盖别人的文件而主动跳过。只想把这两个 DLL 强刷回 `.orig` 备份（不动 LO/Overlay/INI），运行：
  ```bash
  bash "/home/<user>/Documents/Codex/2026-12-23/x20-steam-proton-huashijie-pro-gg/outputs/画世界-一键回滚.sh" --only wintab --force
  ```
  不要在只想刷 DLL 时使用全局 `rollback --force`，后者还会连带覆盖你后来改过的 `mesa_glthread` 等启动项（M6）。
- **回滚后后悔了想恢复补丁**：
  - 恢复两个补丁二进制：运行 `reapply`（`python3 "/home/<user>/Documents/Codex/2026-12-23/x20-steam-proton-huashijie-pro-gg/outputs/hsj_tool.py" reapply`），前提是当前 `user.reg` 的 `native` override 还在或 LO 里还有 `wintab32=n,b`。
  - 恢复 `AllowOverlay=0` 与 `mesa_glthread=false`：分别运行 `画世界-状态与切换.sh set-overlay off` 与 `set-glthread off`。
  - 如果 LO 里的 `wintab32=n,b` 被你手动删了、`user.reg` 的 `native` override 也没了：不要整份覆盖 `user.reg` 或 `shortcuts.vdf`，告诉我，我用字段级合并帮你补回。
- **连 XWinTab v0.5.0 都想撤掉、回到 Proton 自带无补丁包**：不在一键回滚范围内（一键回滚的 `.orig` 基准就是 XWinTab v0.5.0 原版）。那会退回 Proton builtin `createFail`/`rc=2` 或老无压感路径，如确有需要先单独评估，不要手动删文件或去改共享 Proton 目录。

### 8.2 常见排障速查表

| 现象 | 先查什么（安全只读） | 处理方向 |
| --- | --- | --- |
| 启动看脸识别不到笔 / 完全没压感 | 跑 `画世界-收集诊断信息.sh`：看 `01` 里 `lsusb` 有没有 `056a:037a`、`xinput list` 有没有 `xwayland-tablet stylus`（或内核/USB 拔插状态）；看 `03` 里 `wintab32.dll`/`XWinTabHelper.dll.so` 的 sha 是否还是 `e9e10140…` / `e8c5382b…`；看 `05` 是否出现 `no pressure data` | 若 `lsusb` 没有板子：USB 线/接口/Hub 供电问题，换 USB 口重插后再看。若 `lsusb` 有但 `xinput` 没有 stylus：XWayland/libinput 设备识别问题，退出画世界重新插板再启动。若 sha 不对或补丁被洗成链接：先退净 Steam 与画世界跑 `reapply` 并核对 LO 有 `wintab32=n,b` |
| 笔画变成鼠标涂抹 / 右键吸色（形态 A） | 诊断包 `05` 是否有 `鼠标按下 LeftButton/RightButton` 与 `pickcolor-begin` 而无 `stylus press`；`user.reg` override 是否为 `'native'` | 先按 7.4 A 抓 `set-tablet-log on` 复现包发回；不要自己切 `api=0`（会让情况更糟） |
| 有笔触但压力恒 0/恒 1（形态 B） | `05` 里 `no pressure data`、`StylusPressure` 计数与样本行；确认 `hsjpro.ini` `api='1'` | 同样按 7.4 A 取证；核对是否刚拔插过（先等 2 秒再落一笔） |
| `status` 报 `mscms.dll=异常` 或 `icuuc.dll=异常`，或启动报缺 `mscms`/颜色异常 | 是否刚做过 Proton 版本切换/降级；对照 `manifest.preserved_compat_patches` | 严格走 **5.4 完整恢复 SOP**（尤其 `mscms.dll` 先核对当前不是 symlink 再用原子脚本恢复并校验 sha `68c9e587…`，绝不写穿 Proton 共享文件） |
| Steam 点「启动」后约 20 秒闪退/进不去，`console-linux.txt` 有 `WcsCreateIccProfile` abort，画世界日志有 `no screens available` | 跑只读 `status` 看是否提示「未加双引号的分号(;)」、`user.reg` 的 `mscms DLL override` 是否为 `'native'` | **本机 20:12 两次失败即此原因，已于 20:28 修复**：`user.reg` 已加 `"mscms"="native"` 兜底，现在直接点「启动」即可（不用退 Steam、不用改 VDF）。想消除 `status` 的分号警告，按 8.4 或 [附录 G](审计附录/附录G-Steam启动分号截断与mscms兜底修复.md) §6.2 在 Steam 属性里粘贴带双引号的 LO |
| `api` 不是 `'1'`（如被外部改成 `0`） | 确认画世界与 Steam 已退出 | 运行 `画世界-状态与切换.sh rollback --only ini-api`（只改 `[tabletInput]` 的 `api`，不动 `user=`） |
| 工具报 `[拒绝执行] 检测到 Steam / 画世界 ... 正在运行` | 跑 `status` 看 `steam_pids`、`hsjpro_pids`、`prefix_wineservers` 的具体 PID；用 `ps -p <PID> -o pid,comm,args` 或读 `/proc/<PID>/cmdline` 核实是谁 | 这是守卫正常工作！正常关闭画世界、在 Steam 托盘退出 Steam；若 `prefix_wineservers` 还有残留，等十几秒让它自己退，或用系统监视器确认该 PID 确实属于 `compatdata/4071422257` 后再结束它。**不要盲目 `kill -9` 别人的进程**（尤其真实画世界 `comm` 叫 `Mb108UiThread`，工具已能正确识别） |
| `XWINTAB_LOG` 关了还显示开启 / 日志还在涨 | 检查 `status` 的 `LaunchOptions` 里 `%command%` **后面**是否有手写 `XWINTAB_LOG=1`；看 `XWinTabLog.txt` 的 mtime 是否还在更新 | 工具只管理 `%command%` 前的变量；手写残留需在 Steam 启动选项里手动删掉。注意刚关开关后 `XWinTabLog.txt` 文件本身还在，`diag` 仍会收它的尾部（见 6.4 `06` 说明），看修改时间和内容时间戳区分新旧 |
| Proton Experimental 更新后（尤其计划更新后） | 跑一次只读 `status` | 同 `11.0` 普通更新通常保留补丁普通文件；核对两个补丁 sha 仍识别为 `补丁版`、`mscms`/`icuuc` 完好、`AllowOverlay=0`、LO 仍带 `mesa_glthread=false` 与 `wintab32=n,b` 即可。若某项异常按 5.4 对应步骤字段级恢复，**不要**直接切旧版本 |
| 花屏/脏块/色块 | 跑 `diag` 看 `05` 里的 `HSJ_WGL_CLIENT_REFRESH`、`swap-failed`、`GL error`、`HANG DETECTED`、`pc_draw_type` | 按 **4.7 决策树**走分支 A 或分支 B，严格单变量测试，测完 `set-draw-type 0` 收尾 |

### 8.3 附录、备份、源码与可复现构建索引

以下所有链接均指向 `outputs/` 交付目录下的真实文件（中间测试日志与沙盒证据保留在工作区 `work/` 中，不在交付清单内，也没有在交付目录里留 `work/` 链接）。

#### 审计附录（A–F + 总索引 README）

- [审计附录总索引 README（含全量 sha256 对照表、构建摘要与权限说明）](审计附录/README.md)
- [附录 A：原生 Helper 测试与内存安全验证](审计附录/附录A-原生Helper测试与内存安全验证.md)（helper v1→v4 版本链、`rem`/QDS/OpenDevice 线级与 fuzz 验证；顶部有主控交叉验证与真机验证边界纠偏）
- [附录 B：历史日志与触控异常时间线审计](审计附录/附录B-历史日志与触控异常时间线审计.md)（`activeApi success` 不等于选到笔、历史日志与触控异常形态梳理）
- [附录 C：Proton / Wine / WinTab 与兼容补丁审计](审计附录/附录C-Proton-Wine-WinTab与兼容补丁审计.md)（builtin 判定、`tracked_files`、`copy_pfx`/`remove_tracked_files` 源码机制；顶部说明已标明「复制 runner 到 `compatibilitytools.d`」建议未采纳）
- [附录 D：WinTab 与 Qt 状态机场景验证报告](审计附录/附录D-WinTab与Qt状态机场景验证报告.md)（PE v1/v2 包流、压感、按键、20px 判据与矩阵场景测试）
- [附录 E：qwindows 渲染几何风暴与 pc_draw_type 审计](审计附录/附录E-qwindows渲染几何风暴与pc_draw_type审计.md)（`pc_draw_type` 四档反汇编、几何风暴日志证据、GL/刷新变量审计）
- [附录 F：工具安全审计报告](审计附录/附录F-工具安全审计报告.md)（S1/S2、M1–M8、L1–L5 原始复现与补丁说明；顶部说明已精确化 M7 21/21 与 `--only` 粒度口径）
- [附录 G：Steam 启动分号截断与 mscms 兜底修复](审计附录/附录G-Steam启动分号截断与mscms兜底修复.md)（20:11 Proton 自动更新后 Steam 启动失败的完整时间线、`/bin/sh -c` 分号截断根因、T1/T2/T3 探针与真实 `hsjpro.exe` 57 秒端到端证据、`user.reg` 单行兜底与可选 LO 清理、A/B 套件既有未通过子断言清单）

#### 生产备份、清单与已部署补丁副本（均在 `backup-20261223-153226`）

- [manifest.json（部署清单与原始值记录）](backup-20261223-153226/manifest.json)
- [历史有缺陷版本归档说明 README.txt（`history-v1-rem-bug`，目录权限 `0700`，仅审计用）](backup-20261223-153226/history-v1-rem-bug/README.txt)
  - 目录内仅作历史留证、**切勿部署回生产**：PE v1（`b00ec1ce…`）与 helper v1（`295f0c2a…`，`rem` bug）、helper v2（`ac7d42ea…`）、helper v3（`b8ccdda7…`）。完整文件名见该 README 与附录 A 顶部说明。
- [原兼容补丁 mscms.dll 额外备份（公开仓说明）](backup-20261223-153226/compat-patches-backup/mscms.dll-未收录说明.md)（sha `68c9e587…`，权限 `0600`）及其 [README.txt](backup-20261223-153226/compat-patches-backup/README.txt)
- [当前部署的补丁 PE v2 副本 wintab32.dll](../../dist/wintab32.dll)（`reapply` 的源文件之一）
- [当前部署的补丁 helper v4 副本 XWinTabHelper.dll.so](../../dist/XWinTabHelper.dll.so)（`reapply` 的源文件之一）

#### 源码、补丁差异与可复现构建说明（两份副本内容一致）

- `BUILDING.md` 构建与可复现性说明：
  - [备份目录副本 BUILDING.md](../../src/xwintab-hardened/BUILDING.md)
  - [审计附录副本 BUILDING.md](../../src/xwintab-hardened/BUILDING.md)
- `rebuild.sh` 一键重建脚本（权限 `0755`，sha `3b450f974e03ec16fddf0a46ba90b59d73c3ce30debc92c4ad3b05d53964e974`）：
  - [备份目录副本 rebuild.sh](../../src/xwintab-hardened/rebuild.sh)
  - [审计附录副本 rebuild.sh](../../src/xwintab-hardened/rebuild.sh)
- 对应生产二进制的核心源码 sha256（完整值）：
  - `WinTab.c`（PE v2）：`7da9ac87980e3c0376e732cc11dfe873a23b8af033b831121a1effabdb3bb041`
  - `XWinTabHelper.c`（helper v4）：`c2f1e7cdacd9dfa547766732a8160babe7076cbdc0ed6a183f096cd678f2bb30`
- 可复现性结论（【实锤】，详见附录 README 第 3 节与 `BUILDING.md`）：
  - **helper v4 字节级 100% 可复现**：独立构建与从交付目录直接执行 `rebuild.sh` 构建出的 `XWinTabHelper.dll.so`，与当前生产部署文件 **逐字节完全一致**（sha `e8c5382b7bc2c966b6d073f8852d47b92518b20e93e843e71ada77c48e7ad313`）。
  - **PE v2 除 PE 头时间戳字段外可复现**：两次独立构建的 `wintab32.dll` 与生产部署版仅 PE 头部时间戳等 **6 字节**差异，其余代码与数据完全一致（生产 sha `e9e101405e72974aeb9e63f268a480ba0fb80c7a9383d6b6f4987a852f2264b4`）。

### 8.4 2026-12-23 晚间 Steam 启动失败（LaunchOptions 分号未加引号）修复记录

> 详版证据、原始日志行号、实验脚本与 JSON 路径全部收录于 [附录 G](审计附录/附录G-Steam启动分号截断与mscms兜底修复.md)；本节给出速查摘要。

- **发生了什么【实锤】**：20:11:22–20:11:45 Steam 自动把 Proton Experimental 从 `20261209` 更新到 `20261221`（BuildID `27566432`）。随后你 20:11:46、20:12:19 两次从 Steam 启动画世界 Pro 均失败：`console-linux.txt` L51002、L51087 在 20:12:11 与 20:12:36 各报一次 `wine: Call from 00006FFFFFBFD927 to unimplemented function mscms.dll.WcsCreateIccProfile, aborting`；画世界日志 `hsjpro_20261223.log` L471 在 `20:12:11.162` 报 `[Fatal] Cannot create window: no screens available` 并在 Qt 屏幕初始化阶段退出（未走到数位板初始化）。
- **根因【实锤】**：不是 Proton 更新洗掉了补丁——生产 `wintab32.dll`（`e9e10140…`）、helper（`e8c5382b…`）、`mscms.dll`（`68c9e587…`）和 `user.reg` 的 `"wintab32"="native"` 全部完好。根因是我们部署的 `LaunchOptions` 写成了 `WINEDLLOVERRIDES=mscms=n;wintab32=n,b ...`（**分号未加双引号**）。Steam 经 `/bin/sh -c` 执行 LO，`;` 把命令劈成两段：第一段 `WINEDLLOVERRIDES=mscms=n` 只在 shell 内设局部变量不导出；第二段开头的 `wintab32=n,b` 是合法 shell 变量赋值，于是作为名叫 `wintab32`（值 `n,b`）的环境变量传给游戏，而 `WINE_SIMULATE_WRITECOPY=1` 与 `mesa_glthread=false` 正常导出（所以 Mesa 的 `mesa_glthread overridden` 提示仍在）。结果 `mscms` 覆盖丢失，Wine 默认加载 Proton builtin `mscms.dll`（虽然 prefix 里的补丁 `mscms.dll` 文件还在，但 Wine 选的是 builtin），调用未实现的 `WcsCreateIccProfile` 桩直接 abort，`no screens available` 是这次 abort 引发的 Qt 屏幕初始化次生失败。此前 15:32/18:24/19:23 冒烟用 Python `env=` 直接传环境字典、绕过了 `/bin/sh -c`，因此漏掉了这个 shell 引号问题。
- **已落地的修复（仅两处，其余未动）**：
  1. **生产 `user.reg` 单行兜底（已生效，20:28:02）**：确认目标 prefix 无 `wineserver` 后，先备份到 `work/main/lo_mscms_fix/user.reg.before-mscms-override-20261223-202724.bak`，在 `[Software\\Wine\\AppDefaults\\hsjpro.exe\\DllOverrides]` 节内 `"wintab32"="native"` 旁离线插入一行 `"mscms"="native"`。与纯净备份 diff **仅此 1 行**，权限 `0664` 不变（中途一次宿主 `wine reg add` 导致无关字体/locale 行被刷新的中间结果已丢弃、未保留，详见附录 G §5.1）。Wine 下次启动直接读注册表，因此**不需要修改 VDF、不需要退出 Steam**。
  2. **`hsj_tool.py` 等行号修复（20:36）**：`sha256 = 5689bd40db10373120f2f843f0a3a46a57b9b4c4b53e24010ab271a67cb47d2b`（1256 行不变，`0755`）。`set_env_token`（`:345`）对含 `;` 的值自动加双引号并转义；`status`（`:684`、`:690`、`:757–762`）检测未加引号分号并打印警告、同时显示 `mscms` override。权威 15 项回归重跑 **15/15 PASS**；A–D 套件相对前版 `399e0953…` 新增失败为 0（除已说明的 `suite_c` 目录布局项）。
- **验证强度与边界**：
  - 【实锤】探针对照：坏 LO 经 `/bin/sh -c` 且无注册表 `mscms` 时（T1），探针加载 builtin `mscms.dll` 并报出与生产**完全相同地址 `00006FFFFFBFD927`** 的 abort；**坏 LO 一字不改**、仅在 `user.reg` 加 `"mscms"="native"`（T2），`mscms` 立即变 `native`，`WcsCreateIccProfile` 正常返回 `0`。
  - 【实锤】真实 `hsjpro.exe` 端到端：在 `/dev/shm` 测试 prefix + 独立 Xvfb `:98` 上，用线上原封不动坏 LO 经 `/bin/sh -c` 启动真实画世界，56.8 秒 11 次采样全程存活并持续有可见窗口，`mscms.dll` 与 `wintab32.dll` 均以 `native` 加载，日志报 `[TabletInputManager] startup savedApi= 1 preferredApi= 1 activeApi= 1 success= true`，0 `[Fatal]`。测试进程、wineserver、Xvfb、锁文件与 `/dev/shm` 目录均已清理。测试屏里的 `llvmpipe` 与 `selected device id -1` 是无 GPU 直通/无物理板的虚拟屏正常现象。
  - 【待验证】真机点击：截至 20:42 你尚未再次点 Steam 启动（正在玩 AppID `2289650`），我没有替你在 `:0` 弹窗抢焦点。你现在直接在 Steam 点「启动」即可验收。
- **`user.reg` 这条兜底会不会被工具或 Proton 弄丢？**
  - `rollback` 与 `reapply` **都不写 `user.reg`**（源码核对 `user.reg` 只在 `status` 和 `diag` 里被只读读取），所以回滚、重打补丁都保留它。
  - 同 `11.0` 普通 Proton 更新（如本次 20:11 更新）不动 `user.reg` 的 AppDefaults。
  - **会丢掉它的情形**：手动删除/重建整个 `compatdata/4071422257` prefix、卸载重装生成全新 prefix，**或在 Steam「属性 → 兼容性」里跨 `major.minor` 强制切旧版 Proton/GE-Proton**（5.3 实锤降级会删 `user.reg` 并重建 prefix——一旦那样做，`wintab32` 与 `mscms` 的注册表 override 都会丢，须按 5.4 恢复 SOP 恢复）。
- **可选清理 VDF 里的坏引号 LO（非必须）**：当前 VDF 里 LO 仍带未加引号的分号，所以 `status` 会显示一行分号警告（不影响启动）。想让 LO 本身也干净，二选一：
  - Steam 运行中就能做（推荐）：右键库里的 `HuashijiePro` →「属性」→「启动选项」，整行替换为 `WINEDLLOVERRIDES="mscms=n;wintab32=n,b" WINE_SIMULATE_WRITECOPY=1 mesa_glthread=false %command%`（双引号只包 `mscms=n;wintab32=n,b`，不要包住整行），立即进 Steam 内存。
  - 或在**完全退出 Steam 后**（先确认 `status` 里 `steam_pids=[]`），运行 `update_shortcut` 写入上面同一条 LO（自动 `require_steam_closed()` 守卫、备份 VDF 并做字段级原子校验，完整命令见附录 G §6.3）。**正在玩别的 Steam 游戏时不要为这条可选项退 Steam，不改也完全能正常启动画世界。**

---

**报告完。** 当前生产环境已处于上述「已部署状态」，且今晚 Steam 启动失败已修复（`user.reg` 已加 `mscms=native` 兜底），你不需要再手动部署任何东西；直接在 Steam 里点画世界 Pro「启动」即可（第 7 章为触控/花屏长期真机验收步骤，本次启动修复细节见 8.4 与附录 G），有问题把诊断包路径和现象时间发回来即可。
