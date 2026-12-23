# 附录 G：Steam 启动失败（LaunchOptions 分号截断）与 mscms 注册表兜底修复

> **后续真机验收更新（21:08 起，已通过）**：本文第 1–8 节写于 20:44 前后，当时「真实桌面 Steam UI 点击启动」仍列为待验证项；随后作者本人于 **21:08:32 在 Steam 里直接点了「启动」**（`shortcuts.vdf` 原坏 LO 未改、Steam 未退），成功进入硬件 OpenGL 桌面并实笔绘画，运行约 **51 分钟** 后于 21:59:34 由用户正常关闭（`HsjEngine::exitEngine true`、Steam 记录根进程 `exit code 0`）。活体进程 `/proc` 环境变量与映射 DLL 哈希完整证实了「坏 LO 确实被 shell 截断 + `user.reg` 双 `native` override 确实兜底生效」——完整数据见本文末尾 **第 9 节** 与 [live_steam_acceptance_20261223.json](../evidence/live_steam_acceptance_20261223.json)。

> **【主控记录】** 本附录记录 **2026-12-23 20:11–20:42** 期间新发的「Steam 点启动进不去画世界 Pro」故障根因、受控复现、生产修复与验证。它**不是**附录 A–F 的旧审计基线内容，也不改变主报告对「问题 1：启动看脸触控异常」和「问题 2：久用花屏」的既有结论。
>
> - **一句话结论【实锤】**：今晚 Steam 启动失败**不是**数位板补丁或 `mscms.dll` 补丁文件丢了（它们经哈希核对全部完好），而是我们部署的 `LaunchOptions` 里 `WINEDLLOVERRIDES=mscms=n;wintab32=n,b` **分号没有加双引号**，被 Steam 调用游戏的 `/bin/sh -c` 从分号处劈成两段：`mscms=n` 只成了不导出的 shell 局部变量，后半段 `wintab32=n,b` 被当成普通环境变量名传给游戏，结果 `WINEDLLOVERRIDES` 里 `mscms` 丢失，Wine 改加载 Proton 未打补丁的 builtin `mscms.dll`，在 `WcsCreateIccProfile` 未实现桩上直接 abort，随后 Qt 报 `Cannot create window: no screens available` 退出。
> - **当前状态【实锤】**：已在生产 prefix 的 `user.reg` 给 `hsjpro.exe` 加上 `"mscms"="native"` 注册表兜底（与原有 `"wintab32"="native"` 并列），并修好了 `hsj_tool.py` 的引号生成和 `status` 检查。**即使 Steam 里当前那条未加引号的启动选项原封不动，现在也能正常启动**（已用线上原封不动坏 LO 经 `/bin/sh -c` 在隔离环境跑真实 `hsjpro.exe` 57 秒验证通过）。因为检测到你正在 Steam 里玩另一款游戏（AppID `2289650`），我们**没有关闭 Steam、没有写 `shortcuts.vdf`、没有在你的真实桌面弹窗或注入输入**。
> - **标签口径**：沿用 [主报告](../画世界Pro-Proton问题优化报告.md) 的 **【实锤】/【机制推断】/【待验证】** 三级标签。本文中的 `work/...` 路径均为代码格式的离线证据路径，不作为交付链接；所有 Markdown 链接均指向 `outputs/` 下真实存在的文件。

---

## 1. 已落地的两处修改（先看改了什么）

记：
- `P = /home/<user>/.local/share/Steam/steamapps/compatdata/4071422257/pfx`
- 工作区证据目录 `D = work/main/lo_mscms_fix`（相对本仓库根目录，仅作代码格式溯源路径）

| 修改对象 | 精确改动 | 当前值 / 哈希 | 边界与持久性 |
| --- | --- | --- | --- |
| 生产 `P/user.reg`（下次启动即被 Wine 读取） | 在已有节 `[Software\\Wine\\AppDefaults\\hsjpro.exe\\DllOverrides]` 内、与 `"wintab32"="native"` 并列处，**离线单行插入** `"mscms"="native"`，其余字节与插入前纯净备份 100% 一致 | 与备份 diff 仅 `+"mscms"="native"` 一行（`@@ -779,0 +780 @@`）；权限 `0664` 不变；插入时 sha 前缀 `8c4af7be…`（完整值记录在 `work/main/lo_mscms_fix/prod_user_reg_mscms_update.json`） | **不依赖 `LaunchOptions` 是否传进 `mscms=n`**。工具 `rollback` / `reapply` **均不修改 `user.reg`**（见 §5.1 源码核实），因此日常回滚/重打补丁不会洗掉这条兜底；Proton 同 `11.0` 普通更新也不动它。只有手动删除/重建整个 prefix、或在 Steam 里跨 `major.minor` 强制降级 Proton 触发重建 prefix 才会丢（见 §5.1） |
| 交付工具 [hsj_tool.py](../../../tools/hsj_tool.py) | **等行号**仅改 8 行：`:345`、`:684`、`:690`、`:757`、`:759–762`。`set_env_token` 遇到值含 `;` 等字符时自动输出 `NAME="value"`；`status` 新增未加引号分号警告并同时显示 `mscms` override | 完整 sha256 `5689bd40db10373120f2f843f0a3a46a57b9b4c4b53e24010ab271a67cb47d2b`；共 **1256 行**（不变），权限 `0755` | 与 `399e0953…` 的 diff 全为单行等行替换（所有 diff hunk 行数不变），因此主报告第 6 章引用的全部行号继续指向原语句。`399e0953…` 原文件保留在 `work/main/tools-final/hsj_tool.py` 供差集复核 |

**刻意未动的对象**：
- `~/.local/share/Steam/userdata/<目录号>/config/shortcuts.vdf`：**未写入**。当前文件 sha 前缀 `46ba915f…`（mtime `20:12:19`，由 Steam 自己回写），目标键 `'1'` 的 `LaunchOptions` 仍是那条未加引号分号的 LO，`AllowOverlay` 仍为 `0`。
- 共享 Proton runner 目录：未写入任何补丁文件（20:11 的共享 `wintab32.dll` 变化来自 Steam 官方更新，见 §2）。
- 生产 `wintab32.dll`、`XWinTabHelper.dll.so`、`mscms.dll`、`icuuc.dll`、`hsjpro.ini`、`settings.ini`、`drafts/`：本次修复全程未改。

---

## 2. 现象与时间线（【实锤】原始日志）

| 时间（2026-12-23，CST） | 事件与原始证据位置 |
| --- | --- |
| 11-15 至 12-11（历史） | `console_log.txt` 历史记录显示，此前所有 Steam 启动的 `LaunchOptions` 都是 `WINEDLLOVERRIDES=mscms=n WINE_SIMULATE_WRITECOPY=1`（或含 `%command%`，**不含分号 `;`**），不存在分号截断问题 |
| 15:32、18:24、19:23 | 此前几轮隔离冒烟测试均通过，但测试脚本（如 `work/main/smoke_v3.py`）是用 Python `subprocess(..., env=...)` **直接把 `WINEDLLOVERRIDES` 放进环境字典**传给子进程，**绕过了 Steam 的 `/bin/sh -c` 字符串解析**，因此没能暴露 LO 文本里的分号问题 |
| 20:11:22–20:11:45 | Steam 自动执行 Proton Experimental 更新。`~/.local/share/Steam/logs/content_log.txt`：L25453 `20:11:22 AppID 1493710 scheduler update` → L25484 `20:11:44 starting commit ... : 1669 updated, 1 moved, 0 deleted files` → L25486 `20:11:45 finished update, 2 mounted depots (BuildID 27566432)` → L25491 `removed from schedule (result No Error...)` |
| 20:11:38（文件落盘） | runner `version` 文件由 `1796831738 experimental-11.0-20261209-x86_64` 变为 **`1797844437 experimental-11.0-20261221-x86_64`**；`appmanifest_1493710.acf` 变为 `buildid=27566432`、`StateFlags=4`、`ScheduledAutoUpdate=0`（主报告写作时记录的 12-25 计划更新已提前执行完成）。共享 builtin `wintab32.dll` 变为 sha256 `7c35360aaf3ed10868924e947d51bc18040099e2e38419698620fe8653b3e033`（113,413 B，`0555`，mtime `20:11:38`；更新前为 `db35e6fe…`，同为 113,413 B） |
| 20:11:46、20:12:19 | 用户两次从 Steam 启动画世界 Pro（`console_log.txt`：`GameAction [AppID 4071422257, ...]`）。`console_log.txt` **L39965** 记录第二次启动的真实进程参数含：`... steam-runtime-supervisor ... -- /bin/sh\0-c\0WINEDLLOVERRIDES=mscms=n;wintab32=n,b WINE_SIMULATE_WRITECOPY=1 mesa_glthread=false  .../steam-launch-wrapper ... proton waitforexitandrun ".../hsjpro.exe"` |
| 20:12:08、20:12:11 前后 | `~/.local/share/Steam/logs/console-linux.txt` **L50993** 出现 `ATTENTION: default value of option mesa_glthread overridden by environment.`（证明 `mesa_glthread=false` 成功传入了游戏侧），**L51002** 紧接出现 `[2026-12-23 20:12:11] wine: Call from 00006FFFFFBFD927 to unimplemented function mscms.dll.WcsCreateIccProfile, aborting` |
| 20:12:11.162 | 画世界自身日志 `P/drive_c/users/steamuser/AppData/Local/HuashijiePro/log/hsjpro_20261223.log` **L449–L473** 记录新会话启动，**L471** 报 `2026/12/23 20:12:11.162[Fatal][316]:Cannot create window: no screens available`，L473 报 `QObject::connect: Cannot connect (nullptr)::destroyed(QObject*) to QOffscreenSurface::screenDestroyed(QObject*)`；日志在到达 `TabletInputManager` 初始化之前就终止 |
| 20:12:19、20:12:36 | 第二次启动同样在 `20:12:36` 失败：`console-linux.txt` **L51087** 再次出现 `wine: Call from 00006FFFFFBFD927 to unimplemented function mscms.dll.WcsCreateIccProfile, aborting`（地址与第一次逐位相同）；`hsjpro_20261223.log` L474–L497 记录第二次会话在 Qt 屏幕对象初始化阶段停止（最后一条为 `QOffscreenSurface::screenDestroyed` 空指针警告，未进入数位板初始化）。Steam 于 `20:12:11`、`20:12:36` 记录 `Game process removed: AppID 4071422257` |
| 20:12:19（VDF 回写） | Steam 重写 `shortcuts.vdf`，sha 由部署时的 `2ace0d0f…` 变为 `46ba915f…`。用工具 `ShortcutsDoc` 解析后与部署前原版 `outputs/backup-20261223-153226/shortcuts.vdf.orig` 逐字段比对（结果存 `work/main/lo_mscms_fix/vdf_non_target_check.json`）：快捷方式键集合完全一致，**仅目标键 `'1'` 有字段差异**：`AllowOverlay`（`1→0`，部署改动）、`LaunchOptions`（部署改动，值与部署后一致）、`LastPlayTime`（`1796994868 → 1798027939`，即 `2026-12-23 20:12:19`）；**非目标快捷方式全部未变** |
| 20:27:24–20:28:02 | 在确认目标 prefix 无 `wineserver` 进程后，对生产 `user.reg` 做备份与离线单行插入 `+"mscms"="native"`（详见 §5.1） |
| 20:29:09–20:30:21 | 在 `/dev/shm` 测试 prefix + 隔离 Xvfb `:98` 上，用**线上原封不动未加引号坏 LO** 经 `/bin/sh -c` 启动真实 `hsjpro.exe`，持续存活观察 56.8 秒、正常出窗口、`mscms`/`wintab32` 均为 `native`、数位板 `activeApi=1 success=true`（详见 §4.3） |
| 20:35:57–20:36:22 | 完成 `hsj_tool.py` 等行号修复并重跑权威 15 项回归（15/15 PASS）与 A–D 套件差集对比（详见 §4.4） |
| 20:38–20:42（收尾只读核查） | `hsjpro_20261223.log` mtime 仍停留在 `20:12:36`、`gameprocess_log.txt` 中 `4071422257` 最后记录仍停留在 `20:12:19`：即截至本次收尾核查，用户尚未再次从 Steam 点击画世界启动（正在运行 AppID `2289650`）。真机 Steam UI 点击验收状态标为 **【待验证】** |

### 2.1 为什么 Proton 更新是「时间上的背景」，而不是补丁被洗掉或根因本身【实锤】

- 20:11 更新后实测生产 prefix 内的补丁普通文件**一个都没丢、哈希全未变**：
  - `P/drive_c/windows/system32/wintab32.dll`：`e9e101405e72974aeb9e63f268a480ba0fb80c7a9383d6b6f4987a852f2264b4`（249,142 B，`status` 识别为「补丁版」）；
  - `P/drive_c/windows/system32/XWinTabHelper.dll.so`：`e8c5382b7bc2c966b6d073f8852d47b92518b20e93e843e71ada77c48e7ad313`（101,688 B，`status` 识别为「补丁版」）；
  - `P/drive_c/windows/system32/mscms.dll`：`68c9e587468c3e82f072ece3869fe6a50f1f215a3c8c0be1c9181eb8c3c50083`（649,121 B，`status` 显示「原兼容补丁完好」）；
  - `P/drive_c/Program Files/HuashijiePro/icuuc.dll`：`3cbf90e9370ee8a010e6181931a4d2110573f480e28c88b0914a6a02cd63111c`（6,127 B，完好）。
  - prefix 版本文件 `compatdata/4071422257/version` 与 `config_info` 首行仍为 `11.0-100`（同 `11.0` 普通更新，未发生跨大版本 `remove_tracked_files()` 洗文件）。
- **真正根因是我们部署的 LO 引入了未加引号的分号**：从 `WINEDLLOVERRIDES=mscms=n WINE_SIMULATE_WRITECOPY=1 ...`（无分号）改成 `WINEDLLOVERRIDES=mscms=n;wintab32=n,b ...`（含未加引号分号）后，这条字符串只在「被 `/bin/sh -c` 解析」时才出错。15:32/18:24/19:23 的冒烟绕开了 `/bin/sh -c`，所以从部署后到 20:11 第一次真正点 Steam「启动」之前，这个缺陷一直处于潜伏状态。
- **诚实归属**：这次启动失败的主因是我们的启动项字符串拼接遗漏了双引号，叠加冒烟测试只测了 Python `env=` 直传环境、漏测了 `/bin/sh -c` 真实 shell 解析路径；不能把它归咎于 Proton 更新或用户操作。

---

## 3. 根因链逐步拆解（为什么没加引号的 `;` 会精确弄丢 `mscms`）

### 3.1 `/bin/sh -c` 把一条 LO 拆成两条独立命令

Steam 启动非 Steam 快捷方式时（`console_log.txt` L39965 实测），会把 `LaunchOptions` 中的 `%command%` 替换为真实启动命令，然后把整串文本作为参数交给 `/bin/sh -c` 执行。以当前 VDF 的 LO 为例（换行仅为展示缩进，实际是一行字符串）：

```text
WINEDLLOVERRIDES=mscms=n;wintab32=n,b WINE_SIMULATE_WRITECOPY=1 mesa_glthread=false <真实启动命令...>
```

POSIX shell（Ubuntu/Steam runtime 的 `/bin/sh`）中，未加引号的 `;` 是**命令分隔符**（优先级高于变量赋值前缀），不是「环境变量值的一部分」。于是 shell 把它当成两条先后执行的命令：

1. **第一段命令**：`WINEDLLOVERRIDES=mscms=n`
   - 这是一条「只含赋值、后面没有任何外部命令」的简单命令。按 POSIX shell 规则，它只在当前 shell 进程里设置变量 `WINEDLLOVERRIDES=mscms=n`，**不会 export 给后续命令或子进程**（执行完即留在局部，且后续命令的前缀赋值环境也不会自动带上它）。
   - 该命令退出码为 `0`，静默成功，没有任何报错。
2. **第二段命令**：`wintab32=n,b WINE_SIMULATE_WRITECOPY=1 mesa_glthread=false <真实启动命令...>`
   - 命令名前面的 `wintab32=n,b`、`WINE_SIMULATE_WRITECOPY=1`、`mesa_glthread=false` 被 shell 识别为这条命令的**临时环境变量赋值前缀**，全部导出给 `<真实启动命令...>` 进程。
   - **`wintab32=n,b` 为什么不报错？** 因为 `wintab32` 完全满足 shell 变量名规则（字母/下划线开头，后接字母数字下划线），而 `n,b` 作为值也不需要引号。shell 不会怀疑「用户是不是想写 `WINEDLLOVERRIDES` 的第二条规则」，而是合法地创建了一个名叫 **`wintab32`**、值为 **`n,b`** 的环境变量传给游戏！
   - 最终 `<真实启动命令...>` 进程看到的环境是：
     - `WINEDLLOVERRIDES`：**不存在**（丢失）；
     - `wintab32`：**`'n,b'`**（多出这个无意义的环境变量）；
     - `WINE_SIMULATE_WRITECOPY`：`'1'`（正常传入，所以 `status` 和日志里它看着像没问题）；
     - `mesa_glthread`：`'false'`（正常传入，所以 `console-linux.txt` L50993 有 `mesa_glthread overridden by environment` 提示）。
   - 整条 `/bin/sh -c` 的退出码就是第二段真实命令的退出码；Wine abort 退出时游戏进程退出码非 0，而前半段赋值永远 `rc=0` 且无任何 stderr——所以 Steam 日志里看不到 `syntax error` 或 `not found`，只看到游戏跑了约 20 秒后「游戏进程移除」。

### 3.2 `WINEDLLOVERRIDES` 丢了以后，为什么 prefix 里的补丁 `mscms.dll` 没被用上？

1. **Proton 合并环境变量后，`mscms=n` 与 `wintab32=n,b` 双双消失**【实锤】：Proton 的 `Session.init_session()` 会读取 `os.environ` 中的 `WINEDLLOVERRIDES` 并拼入它自己的默认覆盖项再传给 Wine。我们在探针实验中直接调用 Proton 模块读取 `g_session.env`（`work/main/lo_mscms_fix/probe_lo_and_reg_results.json`）：
   - 加引号正常传入时：`Proton_WINEDLLOVERRIDES` 开头为 `mscms=n;wintab32=n,b;steam.exe=b;...`；
   - 坏 LO 经 `/bin/sh -c` 后：shell 层 `WINEDLLOVERRIDES=None`、`wintab32='n,b'`，Proton 生成的 `Proton_WINEDLLOVERRIDES` 只剩 `steam.exe=b;dotnetfx35.exe=b;...;opencl=n,d`——**里面既没有 `mscms`，也没有 `wintab32`**。
2. **Wine 的 DLL 覆盖决策顺序**：Wine 同时参考 `WINEDLLOVERRIDES` 环境变量和注册表 `HKCU\Software\Wine\AppDefaults\<exe名>\DllOverrides`（及全局 `DllOverrides`）。当 `mscms` 从 `WINEDLLOVERRIDES` 中丢失、而此前 `user.reg` 的 `hsjpro.exe\DllOverrides` 里又**只有 `"wintab32"="native"`、没有 `mscms`** 时，`mscms` 回到 Wine 默认加载策略，被解析为 **builtin**（`loaddll` 日志实测：`Loaded L"C:\\windows\\system32\\mscms.dll" at 00006FFFFE220000: builtin`）。
   - 注意一个容易误解的点：**prefix `system32\mscms.dll` 文件明明还是补丁版 `68c9e587…`，Wine 却加载了 builtin**——因为 Wine 的 `loaddll` 日志里显示的 `C:\windows\system32\mscms.dll` 是模块逻辑路径，`builtin` 后缀表示实际映射的是 Proton 内置的 ELF/PE builtin 实现，而不是从该路径加载 native PE 文件。我们的探针也直接打印了 `GetModuleFileNameW` 返回 `MODULE_PATH=C:\windows\system32\mscms.dll` 与函数入口机器码，证明「路径一样、实际实现不同」。
3. **builtin `mscms.dll` 的 `WcsCreateIccProfile` 是致命桩函数**【实锤】：加载 builtin `mscms.dll` 本身能成功，`GetProcAddress("WcsCreateIccProfile")` 也能拿到地址，但该函数在 Wine 中未实现，一旦被调用就执行 `wine: Call from ... to unimplemented function mscms.dll.WcsCreateIccProfile, aborting` 并终止进程。探针实测入口偏移 `PROC_OFFSET=0x12e8`、前 6 字节机器码 `BYTES=4883ec28488d`（Wine stub 序言），调用即崩在 `00006FFFFFBFD927`——**与生产 `console-linux.txt` L51002、L51087 的崩溃地址一字不差**。
4. **Qt `no screens available` 是次生现象，不是显示器/桌面坏了**：生产日志里 Wine `WcsCreateIccProfile` abort（`20:12:11`）与画世界 `[Fatal] Cannot create window: no screens available`（`20:12:11.162`）在同一毫秒内相继发生，且 20:12:36 第二次复现同一 abort 模式。`mscms`（Microsoft Color Management System）参与 Qt 窗口/屏幕色彩配置初始化链；在 `mscms` 走未实现桩 abort 的环境下，Qt 无法建立可用屏幕对象（随后 `QOffscreenSurface` 的 `screenDestroyed` 信号因屏幕对象为空报 `Cannot connect (nullptr)`）。
   - 严谨边界说明：探针单独调用 `WcsCreateIccProfile` 已【实锤】复现与生产完全相同地址的致命 abort；「`WcsCreateIccProfile` abort 直接导致 Qt 报 `no screens available`」在应用日志与 Wine 日志上有同秒先后因果链支撑（高强度【机制推断】），且反向证据充分——修复 `mscms` 加载为 `native` 后（见 §4.2、§4.3），同一台机器、同一个 Xvfb 显示、同一条坏 LO，`WcsCreateIccProfile` 正常返回 `0`、`no screens available` 完全消失、窗口正常创建并稳定存活。这排除了「Xvfb/显示器配置本身导致 no screens」的可能。
5. **为什么数位板 `wintab32.dll` 在这次故障里反而一直是 `native`？** 因为此前已经在 `user.reg` 的 `hsjpro.exe\DllOverrides` 写了 `"wintab32"="native"`（而 `mscms` 当年只靠 LO 里的 `mscms=n`，没写进注册表）。这正解释了为什么 `WINEDLLOVERRIDES` 整个丢失后 `wintab32` 依然加载补丁版，也直接启发了本次修复：**把 `mscms=native` 也写进同一个 `user.reg` 注册表节，让两条关键 DLL 覆盖都不依赖容易受 shell 引号影响的环境变量**。

---

## 4. 验证实验（全部在 `/dev/shm` tmpfs + 自建隔离 Xvfb `:98`，测完已清干净）

> 测试红线遵守情况：未在 `:0`/`:1` 真实桌面弹窗或注入输入；测试显示全部用自建 `Xvfb :98`（启动前确认 `/tmp/.X98-lock` 与 `/tmp/.X11-unix/X98` 均不存在）；测试 prefix 全部建在内存盘 `/dev/shm` 下（避免占用仅剩约 2.7 GB 的 `/home`）；测试结束后 wineserver、测试进程、Xvfb、X98 锁/套接字、`/dev/shm` 测试目录均已清理。收尾复查 `/dev/shm` 无任何 `hsj_lo*` 残留、无 Xvfb 进程、目标 prefix `prefix_wineservers=[]`（详见 §8 现场清理核验）。

### 4.1 实验一：shell 子进程环境实测（坏 LO vs 加引号 LO）【实锤】

脚本 `work/main/lo_mscms_fix/run_shm_probe.py` 把环境变量原样交给 `/bin/sh -c '<LO> exec python3 child.py ...'`，在子进程内读取 `os.environ` 与 Proton `Session` 合并后的环境（结果存 `work/main/lo_mscms_fix/probe_lo_and_reg_results.json`；另有独立 `envdump` 小样本见 `work/main/lo_mscms_fix/retest_clean/` 与 `work/main/lo_mscms_fix/test_runs/`）：

| 环境键 | 坏 LO（`WINEDLLOVERRIDES=mscms=n;wintab32=n,b ...`）经 `/bin/sh -c` | 加引号 LO（`WINEDLLOVERRIDES="mscms=n;wintab32=n,b" ...`）经 `/bin/sh -c` |
| --- | --- | --- |
| shell `os.environ['WINEDLLOVERRIDES']` | **`None`（未导出，完全丢失）** | `'mscms=n;wintab32=n,b'` |
| shell `os.environ['wintab32']`（多出来的变量） | **`'n,b'`** | `None` |
| `WINE_SIMULATE_WRITECOPY` | `'1'` | `'1'` |
| `mesa_glthread` | `'false'` | `'false'` |
| Proton `g_session.env['WINEDLLOVERRIDES']`（合并后传给 Wine） | `steam.exe=b;dotnetfx35.exe=b;...;opencl=n,d`（**无 `mscms`、无 `wintab32`**） | `mscms=n;wintab32=n,b;steam.exe=b;...;opencl=n,d`（**两者都在**） |

### 4.2 实验二：Wine 探针 T1 / T2 / T3 对照（证明 `user.reg` `mscms=native` 单点兜底有效）【实锤】

脚本 `work/main/lo_mscms_fix/run_shm_probe.py`（结果 `work/main/lo_mscms_fix/probe_lo_and_reg_results.json`）：

- 测试 prefix 建在 `/dev/shm/hsj_lo_test/compat/pfx`（已删除）；从生产 prefix 拷入补丁 `mscms.dll`、`wintab32.dll`、`XWinTabHelper.dll.so`。
- 用 `x86_64-w64-mingw32-gcc` 编译探针并命名为 `C:\hsjpro_probe\hsjpro.exe`（故意命名为 `hsjpro.exe` 以命中 `AppDefaults\hsjpro.exe` 节），探针执行 `LoadLibraryW("mscms.dll")` → `GetProcAddress("WcsCreateIccProfile")` → 打印路径/偏移/前 6 字节机器码 → 实际调用 `WcsCreateIccProfile(NULL, NULL, 0, NULL)`。
- 初始 `user.reg` 不含 `mscms` override，跑 **T1**；随后仅在测试 prefix 注册表 `HKCU\Software\Wine\AppDefaults\hsjpro.exe\DllOverrides` 加入 `mscms=native`（和 `wintab32=native`），跑 **T2**（**LO 保持坏 LO 一字不改**）与 **T3**（加引号 LO）：

| 组别 | `LaunchOptions` 环境前缀（经 `/bin/sh -c`） | `user.reg` `hsjpro.exe` `mscms` override | `loaddll` 实测 `mscms.dll` 类型 | `WcsCreateIccProfile` 机器码 `BYTES` / 行为 | 探针 `rc` |
| --- | --- | --- | --- | --- | --- |
| **T1** `t1_bad_lo_no_reg` | 坏 LO（未加引号） | 无 | **`builtin`** | `BYTES=4883ec28488d`；调用后 **`wine: Call from 00006FFFFFBFD927 to unimplemented function mscms.dll.WcsCreateIccProfile, aborting`**（与生产地址完全一致） | **`1`** |
| **T2** `t2_bad_lo_with_reg` | **同一条坏 LO 不变** | **`native`** | **`native`** | `BYTES=31c0c328488d`（补丁实现机器码），**`CALL_RETURNED=0`** 正常返回、无 abort | **`0`** |
| **T3** `t3_quoted_lo_with_reg` | 加引号 LO | `native` | `native` | `BYTES=31c0c328488d`，`CALL_RETURNED=0` 正常返回 | `0` |

- **结论**：T1 完整复现生产崩溃；T2 证明**即使 Steam 里的坏 LO 完全不改，只要 `user.reg` 有 `"mscms"="native"`，Wine 也会忽略丢失的 `mscms` 环境变量覆盖、直接按注册表加载补丁版 `mscms.dll` 并正常执行 `WcsCreateIccProfile`**。T1 的 abort 地址 `00006FFFFFBFD927` 与生产两次崩溃逐位相同，是因为同一 Proton 版本下 builtin `mscms.dll` 映射基址固定，构成一一对应的故障指纹。

### 4.3 实验三：真实 `hsjpro.exe` + 线上原封不动坏 LO 端到端复测（56.8 秒）【实锤】

脚本 `work/main/lo_mscms_fix/run_shm_app_e2e.py`（结果 `work/main/lo_mscms_fix/e2e_bad_lo_result.json`）：

- **测试环境隔离构造**（全部在 `/dev/shm/hsj_lo_app_test`，测完已 `shutil.rmtree`）：
  - 新建测试 compatdata `compat/pfx`；从生产拷入补丁 `wintab32.dll`（先 unlink 目标再复制普通文件，绝不写穿 symlink）、`mscms.dll`、`XWinTabHelper.dll.so`；
  - 应用目录 `Program Files/HuashijiePro` 以 symlink 指向生产目录仅作只读执行；仅拷贝 7 个小型配置文件（`hsjpro.ini`、`settings.ini`、`brush_shortcut.json`、`quick_menu.json`、`shortcut.json`、`shortcut_presets.json`、`toolbar.json`），不拷画稿；
  - 测试 prefix `user.reg` 写入 `mscms=native`、`wintab32=native`（对应本次生产落地后的真实状态）；
  - **LO 一字不改取自当时线上真实 `shortcuts.vdf`**：`vdf_lo` 实测为 `WINEDLLOVERRIDES=mscms=n;wintab32=n,b WINE_SIMULATE_WRITECOPY=1 mesa_glthread=false %command%`，`AllowOverlay=0`；只把 `%command%` 替换为 SLR4 `_v2-entry-point --verb=waitforexitandrun -- '<Proton - Experimental>'/proton waitforexitandrun '<测试hsjpro.exe>'`，整串交 **`/bin/sh -c`** 执行，并开启 `PROTON_LOG=1`、`XWINTAB_LOG=1`。
- **实测结果（11 次间隔 5 秒采样，`t=5.2s` 至 `t=56.8s`）**：
  - 进程存活：`launcher_rc` 全程为 `null`（未退出）；11 次采样全部抓到 `hsjpro.exe` 进程（PID `846303`），且每次 `comm` 均为真实画世界主线程名 **`Mb108UiThread`**。
  - 窗口创建：从 `t=10.3s` 到 `t=56.8s` 的 10 次采样中，`:98` 上每次都有 **1 个可见窗口**（`WM_CLASS` 为 `"steam_app_4071422257", "steam_app_4071422257"`）。
  - 内存映射（`/proc/<pid>/maps`）：11 次全部显示测试 prefix 的补丁 `wintab32.dll` 已映射（`test_wintab_mapped=true`）、补丁 `XWinTabHelper.dll.so` 已映射（`test_helper_mapped=true`），Proton 共享 builtin `wintab32.dll` 未映射（`builtin_wintab_mapped=false`）。
  - Proton `loaddll` 日志确认 DLL 加载模式：
    - `Loaded L"C:\\windows\\system32\\mscms.dll" ...: native`
    - `Loaded L"C:\\windows\\system32\\wintab32.dll" ...: native`
    - `Loaded L"C:\\windows\\system32\\XWinTabHelper.dll" ...: builtin`（这是 Wine 把原生 `.so` helper 作为内置 Unix 模块加载的标准日志写法；XWinTab 自身日志进一步确认实际加载的是 hardened 补丁 helper）
    - `proton_log_unimplemented_mscms = []`（0 条未实现 mscms 报错），`proton_log_pagefault_or_unhandled = []`（0 条 page fault / unhandled），`launcher_log_mscms_abort = []`。
  - XWinTab 日志（`xwt_log_tail`）原文：

    ```text
    ==== XWinTab hardened build session start ====
    Loaded XWinTabHelper.dll.so exports (hardened build)
    probe_device_now: selected device id -1
    WTOpenW: called (enable=1)
    WTOpenW: opened handle 0000000000000080
    event thread: started
    ```

  - 画世界应用日志（测试 prefix 自己的 `hsjpro_20261223.log`，117 行）：
    - `fatal_non_crashprompt = []`（**0 条非 CrashPrompt 的 `[Fatal]`**；没有 `no screens available`）；
    - 数位板初始化：`'2026/12/23 20:29:18.080[Info][TabletInputManager.cpp:52][316]:[TabletInputManager] startup savedApi= 1 preferredApi= 1 activeApi= 1 success= true error= ""'`；
    - OpenGL 上下文成功创建并打印 `[HSJ_GL_GEOMETRY v3]` 两行，renderer 为 `llvmpipe (LLVM 20.1.2, 256 bits)`——这是 **Xvfb 虚拟显示无 GPU 直通**的正常现象，与主报告附录 E / 1.3 说明一致，不代表你真实桌面（`radeonsi` 780M）会变成软件渲染；同理 `probe_device_now: selected device id -1` 是因为隔离 Xvfb 没有物理数位板，真机 `:0` 识别由附录 A 的只读探针（选中 `id=10`）另行验证。
  - **测试后清理与生产无损核对**（JSON 原字段）：`post_all_hsj_pids = []`、`post_x98_lock = False`、`prod_shas_unchanged_by_test = True`（测试前后生产 `wintab32.dll`、helper、`mscms.dll`、`user.reg`、`shortcuts.vdf` sha 均未因测试改变）。

### 4.4 实验四：`hsj_tool.py` 引号修复的回归与差集验证【实锤】

证据文件均在 `work/main/lo_mscms_fix/`（`final_tool_regression_summary.json`、`fix-verification-new.json`、`run_verify_fix_new.py`、`suite_differential_vs_399e0953.json`、`retest_clean/*.json`、`test_runs/envout_*.json`）：

- **权威 15 项修复回归**：`run_verify_fix_new.py`（修正了旧脚本写死只能测 A3 目录工具路径断言的权威副本）对最终 `5689bd40…` 完整执行：**`rc=0`，`15/15 PASS`**，`failed_names=[]`。
- **三组 `/bin/sh -c` 子进程环境检查全过**：
  - `mscms=n;wintab32=n,b` → 子进程 `WINEDLLOVERRIDES='mscms=n;wintab32=n,b'`、`wintab32=None`、`mesa_glthread='false'`；
  - 单条 `mscms=n`（安全字符集内）→ 保持 `WINEDLLOVERRIDES='mscms=n'`（不加多余引号）；
  - 三条 `mscms=n;wintab32=n,b;winemenubuilder=d` → 子进程完整拿到整条带分号字符串，`wintab32` 环境变量不再误生成。
- **含特殊字符值的注入防护同步验证**：`test_runs/envout_2.json`、`retest_fixed/out_2.json` 等测试值含 `$(touch ...)`、反引号 `` `id` `` 时，双引号生成路径正确转义 `\`、`"`、`$`、反引号，子进程只收到原样字符串值，未执行命令替换（canary 文件未创建）。
- **部署/回滚 LO 格式实测**：
  - 多条覆盖生成格式：`WINEDLLOVERRIDES="mscms=n;wintab32=n,b" WINE_SIMULATE_WRITECOPY=1 mesa_glthread=false %command%`（`deploy_lo_pass=True`）；
  - 移除多余 DLL 后回退为单条无分号格式：`WINEDLLOVERRIDES=mscms=n ...`（`rollback_lo_pass=True`），自然不存在分号问题。
- **A/B/C/D 安全套件差集对比（诚实披露，不夸大「全绿」，也不把既有未通过子断言伪装成通过）**：`suite_differential_vs_399e0953.json` 对同一套测试逻辑比较前版 `399e0953…` 与新版 `5689bd40…`（原始结果分别存于 `suite_results_baseline399e/` 与 `suite_results/`）。注意：这些套件脚本进程本身返回 `rc=0`，但 JSON 的 `checks` 字典里有 `False` 子断言。逐条核对结果如下：
  - **`suite_a.py`（37 组记录）**：前版有 10 组含未通过子断言，新版也是**完全相同的 10 组、逐子项 `equal=True`**（`newly_failed_ids=[]`、`newly_fixed_ids=[]`）。这 10 组与未通过子断言是：`1c-cmd_deleted`（`rc0`、`command_placeholder_present` 等 4 项）、`1c-cmd_moved_front_env_after`（`no_stale_wintab_override_anywhere`）、`1c-quoted_cmd_token`（2 项）、`1c-wrapper_gamemoderun_after_env` 与 `1c-user_added_gamemoderun_front`（均为 `no_env_assignments_after_wrapper_before_cmd`）、`1d-edge`（`off_handles_or_warns_post_cmd_token_honestly`）、`3-force-scope`（`user_mesa_true_kept_even_with_force`，即 6.1 已披露的 M6 `--force` 语义保留）、`3-missing-live-helper`（`not_half_rolled_back_on_error`）、`3-missing-backup-file`（`clear_warning_printed`）、`4-symlinks`（`rollback_default_skips_unknown_link_safely`）。
  - **`suite_b.py`（18 组记录）**：前版与新版均为**完全相同的 3 组、逐子项 `equal=True`**：`5-toctou-late-wineserver`（`clean_system_exit_message`）、`6-lone-cr-user-adjacent`（`file_not_corrupted_on_disk`，极端裸 `\r` 行尾 INI 场景）、`manifest-pointer-explicit`（`reapply_bogus_rejected_not_treated_as_manifest_fallback`）。
  - **与 A3 原始基线的三方核对【实锤】**：上述 10 组 + 3 组的失败子项集合，不仅与 `399e0953…` 完全相同，而且与 A3 自己留下的 `work/agent-tool-audit/results_a_strict.json`、`results_b_strict.json`（以及主报告 6.6 引用的 `results_a_post_commfix.json`、`results_b_post_commfix.json`）中的失败集合**也完全相同（`equal_to_new=True`）**。这正是主报告 6.6 写「与 A3 `results_*_strict.json` 逐项 diff：`a`、`b`、`d` 的 `checks` **0 差异**」、A3 报告写「15/15 修复回归组全过，套件 A–D **无 harness 异常**」的准确含义——**它们从未声称这 13 组里的特定子断言为 True**。这些属于 A3 原始严格测试脚本相对 `fixed-strict` 交付基线就存在的既有未达标子断言（多集中在 LO 手工塞 `gamemoderun` 包装器/挪动或删除 `%command%` 等非标准写法、`--force` 全局语义、特定半途失败提示文案、极端裸 `\r` INI 编辑与显式 `--manifest`/`reapply --bogus` 严格参数拒绝）。本次只修分号引号与 `status`，没有改动这些回滚/INI/参数解析逻辑，因此它们**未新增、未恶化、也未被本次顺带改写**；日常写操作仍请遵守主报告 6.2 规范（先退 Steam 与画世界、不手改非标准 LO 结构）。
  - **`suite_d_extra.py`**：前版与新版均 0 失败（`suite_results/results_d_quote_fix.json` 与 `suite_results_baseline399e/results_d_baseline399e.json` 对比，`newly_failed_ids=[]`）。
  - **`suite_c.py`**：唯一差异为 `8-wrappers-runtime`——因为测试直接加载 `outputs/hsj_tool.py` 运行时，其同目录下存在交付备份目录 `backup-20261223-153226/`（含 `manifest.json`），命中了该测试自己注释说明的「脚本旁存在 `backup-*` 清单」分支（见 `final_tool_regression_summary.json` 的 `status_diff_note`）。现网正式指针 `latest-manifest.json` 也优先指向这同一主清单，正常指向 `outputs/` 时行为一致。

---

## 5. 生产修改精确细节与边界说明

### 5.1 `user.reg` 单行插入（含一次已丢弃中间结果的诚实披露）

- **插入位置**：`P/user.reg` 第 778 行节头 `[Software\\Wine\\AppDefaults\\hsjpro.exe\\DllOverrides]` 下，原有 `"wintab32"="native"` 之后插入一行 `"mscms"="native"`：

  ```text
  [Software\\Wine\\AppDefaults\\hsjpro.exe\\DllOverrides]
  "wintab32"="native"
  "mscms"="native"
  ```

  （上方省略了节头行尾的 Unix 时间戳整数与 `#time=` 行；实际文件这两行完整保留未动。）
- **备份与 diff 证据**：
  - 纯净备份文件：`work/main/lo_mscms_fix/user.reg.before-mscms-override-20261223-202724.bak`（权限 `0664`，sha256 前缀 `a39540b7…`，完整值见 `prod_user_reg_mscms_update.json` 的 `pristine_before_sha256`）。
  - 正式结果与备份 `unified_diff` 只有 `@@ -779,0 +780 @@` / `+"mscms"="native"`，JSON 字段 `only_one_line_added: true`，权限保持 `0664`。
  - **诚实披露**：正式落盘前曾尝试过一次在生产 prefix 上直接调宿主机 `wine reg add` 在线写，发现 wineserver 退出回写注册表时顺带按宿主机环境刷新了若干容器内字体路径/locale 行（中间 sha 前缀 `77ef0032…`）。该中间结果**未保留**：已丢弃它并回到纯净备份，确认目标 prefix 无 wineserver 后重新做**离线纯文本单行插入**，确保除 `"mscms"="native"` 外连字体路径、locale、字节顺序都与原生产文件 100% 一致。被丢弃的中间 sha 也如实记录在 `prod_user_reg_mscms_update.json` 的 `host_reg_add_intermediate_sha256_discarded_from_output` 字段中。
- **sha 变化预期说明**：`user.reg` 是 Wine 注册表 hive 文件，今后每次该 prefix 的 wineserver 退出把内存注册表写回磁盘时，文件 sha256 都可能变化（`LastWriteTime` 时间戳字段更新等），**这是 Wine 正常行为**；节内的 `"mscms"="native"` 与 `"wintab32"="native"` 键值会持久保留。因此本文只用短前缀 `8c4af7be…` 标记 20:28:02 落盘时刻，避免把会被 Wine 正常重写的文件当成静态哈希。
- **`rollback` / `reapply` 是否会删掉这条兜底？——不会【实锤，源码核对】**：
  - 在 `hsj_tool.py` 中，`user.reg` 仅出现在两处读取逻辑：`cmd_status` 只读显示 override（`hsj_tool.py:751–766`）和 `cmd_diag` 只读提取脱敏后的节选（`:1071–1082`）。
  - `reapply`（`:1134–1163`）只原子恢复 `wintab32.dll` 和 `XWinTabHelper.dll.so` 两个补丁二进制，不碰 `user.reg`、不碰 `LaunchOptions`。
  - `rollback` 允许的项目集合 `ALLOWED_ROLLBACK_ITEMS`（`:774`）仅为 `{"wintab", "launchoptions", "overlay", "draw-type", "ini-api"}`，没有 `user.reg` 或注册表 override 项。因此**无论一键回滚还是 `reapply` 重打补丁，这条 `mscms=native` 都会保留**。
  - 会丢失它的情形：手动删除/重建整个 `compatdata/4071422257` prefix、卸载后重装生成全新 prefix，**或在 Steam「属性 → 兼容性」里跨 `major.minor` 强制切到旧版 Proton / GE-Proton**（主报告 5.3 实锤跨 `major.minor` 降级会触发 `remove_tracked_files()` 删掉 `user.reg` 并重建 prefix，`"wintab32"="native"` 与 `"mscms"="native"` 会一起丢，届时须按主报告 5.4 SOP 恢复）。只要不走这些操作、且 `LaunchOptions` 使用加引号写法（或单条无分号的 `mscms=n` 写法），两条防线至少有一条稳稳生效。

### 5.2 `hsj_tool.py` 等行号修改明细（`399e0953…` → `5689bd40…`）

与 `work/main/tools-final/hsj_tool.py`（sha256 前缀 `399e0953…`）逐行对比，仅以下 8 行变化，**没有任何行增删**，所以主报告第 6 章所有行号引用继续有效：

| 行号 | 函数 | 改动内容 | 效果 |
| --- | --- | --- | --- |
| `:345` | `set_env_token` | 值含 `[A-Za-z0-9_.,:+=-]` 安全集以外的字符（如 `;`、空格、`"`、`$`、反引号等）时，输出 `NAME="value"` 并对 `\`、`"`、`$`、反引号做反斜杠转义；纯安全字符值（如 `mscms=n`）保持无引号原样输出 | 所有经 `set_env_token` / `set_winedlloverride_spec` 写出的多条 `WINEDLLOVERRIDES` 自动带上合法双引号，`/bin/sh -c` 不再截断 |
| `:684`、`:690` | `cmd_status` | 用 `get_launch_tokens` 检测未加单/双引号且含 `;` 的环境变量赋值 token（`_badsemi`），命中时在 `LaunchOptions` 行后打印 `[警告] LaunchOptions 含未加双引号的分号(;)环境变量赋值，经 Steam /bin/sh -c 会被截断（如 WINEDLLOVERRIDES 丢失）；请改为 NAME="a;b" 形式。` | 当前线上 VDF 尚未清理，所以你现在跑 `status` 会看到这行警告——**这是新版工具在如实提醒旧 LO 的引号隐患，不是新故障，也不影响启动**（`user.reg` 已兜底） |
| `:757`、`:759–762` | `cmd_status` | 同一节正则扫描里同时提取 `"wintab32"` 与 `"mscms"` 两个 override，合并为一行打印 | 线上实测输出：`user.reg 中 hsjpro.exe 的 wintab32 DLL override: 'native'，mscms DLL override: 'native'（wintab/mscms 补丁模式均应为 'native'；user.reg 的 mscms=native 可在 LO 分号失效时兜底）` |

**只读性复测【实锤】**：修复后对 `outputs/hsj_tool.py status` 与 `bash outputs/画世界-状态与切换.sh` 做前后快照夹逼：两者 `rc=0`、stdout 逐字节一致，10 个受保护文件（`shortcuts.vdf`、两个生产补丁、`mscms.dll`、`icuuc.dll`、`user.reg`、`hsjpro.ini`、`settings.ini`、`manifest.json`、manifest 外部指针）的 `sha256` / `size` / `mtime_ns` 变化数为 **0**，stdout 不含 `hsjpro.ini` 中真实 `user` 值。

---

## 6. 当前 `shortcuts.vdf` 状态与可选清理方法（非必须）

### 6.1 为什么留着当前 VDF 不改也能正常启动，而我们又不在 Steam 运行时替它改盘？

- **能正常启动的依据**：§4.2 T2 与 §4.3 真实 `hsjpro.exe` 端到端都已经证明，在当前这条未加引号的 LO 下，即使 `WINEDLLOVERRIDES` 被 shell 吃掉，Wine 也会从 `user.reg` 读到 `"mscms"="native"` 和 `"wintab32"="native"`，两个补丁 DLL 都以 `native` 加载，`WINE_SIMULATE_WRITECOPY=1` 和 `mesa_glthread=false` 又本来就不受分号截断影响、能正常传进游戏（§3.1），因此启动链完整工作。
- **不在 Steam 运行时写 VDF 的原因**：Steam 客户端在运行期间持有内存中的快捷方式表，并会在启动游戏（如 20:12:19 回写 `LastPlayTime`）、退出客户端或修改快捷方式时用内存副本重写 `shortcuts.vdf`。如果我们在磁盘上改 VDF 而不重启 Steam，很可能被 Steam 下一次回写直接覆盖丢失。工具 `update_shortcut` 因此内置 `require_steam_closed()`（`hsj_tool.py:168–172`、`:412–415`）强制拦截 Steam 运行时的写 VDF 操作。
- 所以我们选择**先写 `user.reg` 即时修好启动（不用你退 Steam、不影响你正在玩的其他游戏）**，把 VDF 文本清理作为可选项交给你。

### 6.2 可选方法一：在 Steam 界面直接改启动选项（推荐，Steam 不用退、立即生效）

如果你希望 Steam 属性里那条 LO 本身也干干净净、`status` 不再打印分号警告：

1. 打开 Steam「库」，在左侧列表找到非 Steam 快捷方式 **`HuashijiePro`**，右键 →「属性」（Properties）。
2. 在「通用」（General）页找到「启动选项」（Launch Options），把框内内容**整行全选替换**为下面这一行（注意双引号只包 `"mscms=n;wintab32=n,b"`，不要把整行再包一层引号）：

   ```text
   WINEDLLOVERRIDES="mscms=n;wintab32=n,b" WINE_SIMULATE_WRITECOPY=1 mesa_glthread=false %command%
   ```

3. 关闭属性窗口即可。Steam 会立即把它保存进内存（下次点「启动」直接用新值），并在下次回写 VDF 时落盘（`user.reg` 里已有的两条 `native` override 与它完全一致，双保险不冲突）。
4. 验证（随时可跑，只读）：运行 `python3` 执行 [hsj_tool.py](../../../tools/hsj_tool.py) 的 `status` 参数，或直接运行 [画世界-状态与切换.sh](../../../tools/画世界-状态与切换.sh)：

   ```bash
   python3 "/home/<user>/Documents/Codex/2026-12-23/x20-steam-proton-huashijie-pro-gg/outputs/hsj_tool.py" status
   ```

   `status` 读取的是**磁盘上的 `shortcuts.vdf`**：Steam 把修改回写到 VDF 后（保存属性或启动一次游戏后通常会落盘），`status` 里就不会再出现 `[警告] LaunchOptions 含未加双引号的分号` 那行，其余检查项与之前一致。如果刚改完属性立刻跑 `status` 还看到旧 LO 和警告，先回 Steam 属性框确认里面已是带引号的新文本——那只是 Steam 内存已更新、磁盘 VDF 尚未回写，不影响你直接点「启动」。

> 备注：因为 `user.reg` 已经有 `"mscms"="native"` 和 `"wintab32"="native"`，其实你手动写成**不含分号**的 `WINEDLLOVERRIDES=mscms=n WINE_SIMULATE_WRITECOPY=1 mesa_glthread=false %command%` 也完全可以正常启动；上面推荐保留 `"mscms=n;wintab32=n,b"` 带引号写法，是为了让环境变量与注册表两处配置在字面上保持一致、便于以后排查。

### 6.3 可选方法二：完全退出 Steam 后，用工具字段级原子写入

**前提条件（必须满足）**：画世界 Pro 已关闭，且在 Steam 托盘图标右键「退出」**完全退出 Steam 客户端**（跑 `status` 确认 `steam_pids=[]`）。**如果你正在 Steam 里玩别的游戏（比如现在的 AppID `2289650`），请不要为了这个可选项退 Steam——方法一更简单，直接不改也完全不影响画世界启动。**

满足前提后，下面的命令只改目标快捷方式的 `LaunchOptions` 一个字段（内部强制 `require_steam_closed()`、自动备份旧 VDF 到 `~/.local/share/huashijie-pro-tools/backups/`、原子写盘并做字段级 diff 校验）：

```bash
PYTHONDONTWRITEBYTECODE=1 python3 - <<'PY'
import importlib.util
from pathlib import Path

p = Path("/home/<user>/Documents/Codex/2026-12-23/x20-steam-proton-huashijie-pro-gg/outputs/hsj_tool.py")
spec = importlib.util.spec_from_file_location("hsj_tool_clean_lo", p)
H = importlib.util.module_from_spec(spec)
spec.loader.exec_module(H)
H.update_shortcut(
    launch_options='WINEDLLOVERRIDES="mscms=n;wintab32=n,b" WINE_SIMULATE_WRITECOPY=1 mesa_glthread=false %command%',
    reason="fix-lo-semicolon-quotes",
)
PY
```

写完后可以再跑一次只读 `status` 确认分号警告消失、`wintab32` 与 `mscms` 的 override 仍为 `'native'`。

**为什么不推荐用 `rollback --only launchoptions` 来清理这条引号问题**：`rollback --only launchoptions` 的目标是把 LO 回滚到部署前原值（`mscms=n` 单条无分号形式，并处理 `managed_env_keys` 里的变量），它会去掉 `wintab32=n,b` 或改变 `mesa_glthread` 的部署配置，不是「保留当前参数、只补引号」。方法一或上面的 `update_shortcut(launch_options=...)` 才是精确保留全部目标参数、只给分号值补上双引号的做法。

---

## 7. 与主报告问题 1、问题 2 的关系及验收边界

- **本次故障发生在数位板初始化之前**：`hsjpro_20261223.log` 显示 20:12 两次会话都在 Qt 屏幕/窗口创建阶段就 `[Fatal]` 退出，根本没走到 `TabletInputManager` 初始化。因此：
  - 修好本次启动失败，恢复的是「能从 Steam 正常打开主界面」这条链路；
  - 生产 `wintab32.dll`（PE v2 `e9e10140…`）与 `XWinTabHelper.dll.so`（helper v4 `e8c5382b…`）保持原样未动，问题 1 的既有结论、补丁与验收方法不变；`mscms.dll` 文件（`68c9e587…`）也没动，只是补了注册表加载方式让它在 LO 失效时依然按 native 加载。
  - 问题 2（久用花屏）的结论与 4.7 决策树、`pc_draw_type` 默认 `0` 均未改动；本次隔离 E2E 没有打开画布长画，不对长时间花屏做超出原报告的新断言。
- **真机验收状态（诚实标注）**：
  - 【实锤】已验证：坏 LO 经 `/bin/sh -c` 的子进程环境、Proton 合并环境、Wine DLL `builtin`/`native` 选择、生产崩溃同地址复现、`user.reg` 单行兜底恢复、以及真实 `hsjpro.exe` 带线上原封不动坏 LO 在隔离环境 56.8 秒正常出窗口 + `activeApi=1 success=true`。
  - 【待验证】留给你一键确认：截至 20:42 只读核查，你尚未在 Steam UI 重新点击画世界 Pro「启动」（你在运行 AppID `2289650`）。我们刻意不在你的真实桌面 `:0` 替你弹窗或抢焦点。请你方便时直接在 Steam 点一下「启动」，正常进入主界面即完成本次真机闭环；若仍异常，直接跑 `画世界-收集诊断信息.sh` 或把现象时间发回即可。
- **后续 Proton 更新自检建议**：Proton Experimental 普通更新不会洗掉 prefix 里的补丁普通文件和 `user.reg` 覆盖（本次 20:11 更新已实证），但每次大版本自动更新后随手跑一次只读 `status` 是个好习惯：看两个补丁仍是「补丁版」、`mscms`/`icuuc` 完好、`wintab32`/`mscms` override 都是 `'native'`，就能排除环境漂移。

---

## 8. 证据文件与现场清理核验索引

### 8.1 离线证据路径（均为代码格式路径，保留在仓库 `work/` 与系统日志中）

`work/main/lo_mscms_fix/` 目录下：

| 文件 | 记录内容 |
| --- | --- |
| `probe_lo_and_reg_results.json` | 实验一/二完整结果：加引号 `init`、T1 坏 LO 无注册表、T2 坏 LO 有 `mscms`/`wintab32` 注册表 override、T3 加引号 LO 的 `os.environ`、Proton `g_session.env`、`loaddll`、探针 `BYTES`/`CALL_RETURNED`/abort 行与 `rc` |
| `run_shm_probe.py` | 生成 mingw 探针 `hsjpro.exe`、在 `/dev/shm/hsj_lo_test` + Xvfb `:98` 跑 T1/T2/T3 并自动清理的脚本 |
| `run_shm_app_e2e.py` | 在 `/dev/shm/hsj_lo_app_test` + Xvfb `:98` 用线上原封不动坏 LO 经 `/bin/sh -c` 启动真实 `hsjpro.exe` 并采样 56.8 秒的脚本 |
| `e2e_bad_lo_result.json` | 实验三完整结果：11 次进程/`comm`/maps/可见窗口采样、应用日志数位板与 GL 行、XWinTab 日志尾部、Proton `loaddll` mscms/wintab 行、0 unimplemented / 0 page fault、清理后进程与 X98 锁检查、生产 sha 未变标记 |
| `prod_user_reg_mscms_update.json` | 生产 `user.reg` 修改时间 `20:28:02`、纯净备份路径与 sha、被丢弃中间 sha、最终 sha、`unified_diff` 与 `only_one_line_added=true` |
| `user.reg.before-mscms-override-20261223-202724.bak` | 生产 `user.reg` 插入前的纯净字节备份（`0664`） |
| `final_tool_regression_summary.json` | 最终工具 sha `5689bd40…`、1256 行、改动行列表、15/15 权威回归结果、三组 shell env 检查、deploy/rollback LO 格式、`ALL_PASS: true` |
| `fix-verification-new.json` / `run_verify_fix_new.py` / `fix-verification-new.log` | 15 项权威修复回归逐项结果与执行脚本/日志 |
| `suite_differential_vs_399e0953.json` / `suite_results/` / `suite_results_baseline399e/` | 新版与 `399e0953…` 基线在 A/B/C/D 套件上的逐项差集与原始输出 |
| `retest_clean/*.json` / `retest_fixed/*.json` / `test_runs/envout_*.json` | `envdump` 在 `/bin/sh -c` 下对多组 LO 与特殊字符值的环境实测 JSON |
| `vdf_non_target_check.json` | 当前 VDF 与部署前原版 VDF 的解析后逐字段比对（证明非目标快捷方式全部未变、仅目标键 `LastPlayTime` 被 Steam 在 20:12:19 更新） |

系统与 Steam 原始日志（未修改）：
- `~/.local/share/Steam/logs/content_log.txt`：L25453、L25484、L25486、L25491（20:11:22–20:11:45 Proton Experimental BuildID `27566432` 自动更新全过程）。
- `~/.local/share/Steam/logs/console_log.txt`：L39965（20:12:19 `/bin/sh -c` 启动命令原文）及 20:11:46 / 20:12:11 / 20:12:36 的 `LaunchApp` 与 `Game process added/removed: AppID 4071422257` 记录。
- `~/.local/share/Steam/logs/console-linux.txt`：L50993（`mesa_glthread overridden by environment`）、L51002 与 L51087（两次 `mscms.dll.WcsCreateIccProfile` abort，地址 `00006FFFFFBFD927`）。
- `P/drive_c/users/steamuser/AppData/Local/HuashijiePro/log/hsjpro_20261223.log`：L449–L473（第一次 `no screens available` `[Fatal]`）、L474–L497（第二次会话启动失败尾部）。

### 8.2 收尾现场清理核验（【实锤】只读检查）

- 无遗留测试进程或虚拟屏：`/proc` 中无 `Xvfb` 进程；目标 prefix（`compatdata/4071422257`）的 `prefix_wineservers()` 返回 `[]`（用户正在玩的其他游戏 AppID `2289650` 在另一个 prefix 独立运行，不受任何影响）。
- `/tmp/.X98-lock` 与 `/tmp/.X11-unix/X98` 均不存在；历史测试用 `:93/:94/:95/:97` 等测试显示锁/套接字也均不存在。
- `/dev/shm` 下无任何 `hsj_lo*` 或其他本次测试目录残留。
- `outputs/` 下已清理 `__pycache__`，只保留交付脚本、说明文档与原有备份目录。
- 相关文档入口：[审计附录总索引 README](README.md)、[附录 C：Proton / Wine / WinTab 与兼容补丁审计](附录C-Proton-Wine-WinTab与兼容补丁审计.md)、[附录 F：工具安全审计报告](附录F-工具安全审计报告.md)。

## 9. 追加：真实桌面 Steam UI 点击启动与实笔绘画验收（21:08 起，用户本人操作，【实锤】）

本节是 20:44 本附录首次落盘后的**真实桌面验收补记**（采集时间 2026-12-23 21:47，只读采集，未移动光标、未注入输入、未改动任何生产文件）。它补上了第 4、7 节当时唯一标注「待验证」的真实 Steam UI 点击场景。

### 9.1 触发方式：带着原未加引号坏 LO 从 Steam UI 直接点「启动」

- 你于 **21:08:32** 在 Steam UI 点击了画世界 Pro 启动（`~/.local/share/Steam/logs/gameprocess_log.txt` 新增 `adding PID 904922` 记录，`AppId=4071422257`）。
- 此时 `shortcuts.vdf` 里的 `LaunchOptions` **原封不动仍是那条未加双引号的坏 LO**：`WINEDLLOVERRIDES=mscms=n;wintab32=n,b WINE_SIMULATE_WRITECOPY=1 mesa_glthread=false %command%`。没有退 Steam、没有改 VDF、没有用脚本 `env=` 绕过 shell。
- 主 GUI 进程 `PID 905200`（`comm=Mb108UiThread`）在 21:08:37 正常创建窗口并进入首页/画布，在采集时刻已持续运行 **2293.6 秒（约 38.2 分钟）且仍存活**，日志最后写入时间为 21:38:46 之后。

### 9.2 活体进程证据：shell 截断确实发生，`user.reg` 兜底也确实救活（【实锤】）

对真实运行中的 `PID 905200` 只读检查 `/proc/905200/environ`（仅白名单提取 6 个指定变量名）与 `/proc/905200/maps`：

1. **环境变量证实 `/bin/sh -c` 截断理论逐字成立**：
   - `wintab32` 环境变量 = `'n,b'`（正是分号后半段被 shell 当成赋值语句产生的那个无关环境变量）；
   - `WINE_SIMULATE_WRITECOPY` = `'1'`、`mesa_glthread` = `'false'`（后半段其余变量照常导出）；
   - `WINEDLLOVERRIDES` = `'steam.exe=b;dotnetfx35.exe=b;dotnetfx35setup.exe=b;beclient.dll=b,n;beclient_x64.dll=b,n;winebth.sys=d;opencl=n,d;d3d11=n;d3d10core=n;d3d9=n;dxgi=n;d3d12=n;d3d12core=n'`（Proton 默认列表）——**其中既没有 `mscms`，也没有 `wintab32`**。若只靠这条坏 LO，必然重蹈 20:12 的 `mscms` builtin 桩崩溃。
2. **进程地址空间证实两个补丁 DLL 都靠注册表 `native` override 加载进来了**：
   - 映射的 `mscms.dll` 来自 prefix `system32/mscms.dll`，sha256 = `68c9e587468c3e82f072ece3869fe6a50f1f215a3c8c0be1c9181eb8c3c50083`（649,121 B，补丁版，非 Proton builtin `513d013b…`）——20:28 新加的 `"mscms"="native"` 生效；
   - 映射的 `wintab32.dll` 来自 prefix `system32/wintab32.dll`，sha256 = `e9e101405e72974aeb9e63f268a480ba0fb80c7a9383d6b6f4987a852f2264b4`（249,142 B，PE v2）——原有 `"wintab32"="native"` 同样在 LO `wintab32` 项丢失时独立兜底生效；
   - 映射的 `XWinTabHelper.dll.so` sha256 = `e8c5382b7bc2c966b6d073f8852d47b92518b20e93e843e71ada77c48e7ad313`（101,688 B，helper v4）。

### 9.3 应用自报与实笔绘画计数（【实锤】日志原文）

- **OpenGL 硬件渲染**：21:08:37.582 `driver` 行自报 `vendor= AMD renderer= AMD Radeon 780M Graphics (radeonsi, phoenix, LLVM 20.1.2, DRM 3.64, 7.0.0-44-generic) version= 4.6 (Compatibility Profile)`（真机硬件 `radeonsi`，不是 `llvmpipe`）；`make-current-new` / `make-current-reused` / `swap-before` 均 `success= true`。
- **数位板初始化**：`hsjpro_20261223.log` L498 起为本会话，应用自报 `[TabletInputManager] startup savedApi= 1 preferredApi= 1 activeApi= 1 success= true error= ""`。
- **真实画布落笔**：会话日志共 **16 次** `[HsjPaintView] stylus press toolId= "TOOL_ID_Brush" toolType= 2 button= QFlags<Qt::MouseButton>(LeftButton)`（首次 L1072 于 21:09:31.597，末次 L1948 于 21:18:03.431）；`no pressure data` = **0**、`pickcolor-begin`（鼠标模式误触标志）= **0**。
- **稳定性计数**：会话内 `[Fatal]` = **0**、`GL error` = **0**、`HANG DETECTED` = **0**、`swap-failed` = **0**；`[CrashPrompt] Fatal crashes in the last hour: 0`。

### 9.4 结论与保留边界

- **启动修复（`user.reg` 双 `native` override 兜底）已在真实桌面、真实 Steam UI 点击、原坏 LO 未改的条件下验收通过**。问题 1 的补丁加载链路与 WinTab `activeApi=1` 初始化在真机同样得到实证。
- **保留边界（不夸大）**：应用日志的 `stylus press` 行不打印压力浮点数值本身，虽然 0 次 `no pressure data` 且真实落笔 16 次未退化为鼠标拾色，但**主观压感曲线手感**与**连续数小时画布绘画是否还会出现花屏/几何风暴**仍以你本人接下来实际绘画体验为准；后者请继续按主报告第 5/7 章的单变量阶梯与观察方法判断。

### 9.5 退出复核：用户正常关闭（exit code 0）且 `user.reg` 经 wineserver 回写后持久保留（【实锤】）

22:00 复查时发现主进程已退出，随即只读核对退出性质与注册表回写结果，确认**不是崩溃，而是用户正常点关闭**，且补丁配置在 Wine 完整运行并正常退出回写后依然完好：

- **会话总时长约 51.0 分钟**：21:08:32 Steam 点击启动，21:59:34.870 引擎退出（全程约 3062.9 秒）。21:59:32 曾发生一次最小化再还原（窗口从 `QRect(-32000,-32000 160x31)` 恢复为 `QRect(340,190 1350x938)`），随后 10 帧 `make-current` 与 `swap-before` 全部 `success= true`。整个会话 `make-current ... success= true` 共 170 次、`swap-before ... success= true` 共 166 次。
- **退出链路为正常退出**：21:59:34.749/34.869 收到鼠标左键按下/抬起（`message= 201` / `message= 202`，`0x0201`/`0x0202`）后，日志最后两行依次为 L2510 `【Application】程序结束！`（`main.qml:130`）与 L2511 `HsjEngine::exitEngine true`（`HsjEngine.cpp:533`）；Steam `gameprocess_log.txt` 记录 `[2026-12-23 21:59:35] AppID 17486625442055061504 no longer tracking PID 904922, exit code 0`（被跟踪根进程退出码 `0`，全部子进程于同一秒退出，无残留 wineserver）。
- **最终全 session 计数无异常**：落笔 `stylus press` **16 次**，`no pressure data` = **0**、`pickcolor-begin` = **0**、`[Fatal]` = **0**、`GL error` = **0**、`HANG DETECTED` = **0**、`swap-failed` = **0**。
- **`user.reg` 在 wineserver 退出回写后持久保留**：`[Software\\Wine\\AppDefaults\\hsjpro.exe\\DllOverrides]` 下同时存在 `"mscms"="native"` 与 `"wintab32"="native"`。与 20:27 插入前的纯净备份逐行 diff，差异**只有新增的 `+"mscms"="native"` 一行**，外加 Wine 自身对 `[Software\\Wine\\Fonts]` 的 `#time=` 时间戳刷新（字体键值未变）；这也证明该兜底不是靠手工未落盘状态维持，而是经受了真实 Wine 会话写入与关闭回写的持久配置。

机器可读采集快照（含 `/proc` 白名单环境变量、映射 DLL 哈希、日志精确行号，以及 `session_end_and_user_reg_persistence` 退出与持久化复核块）已存档为 `work/public_repo_prep/live_steam_acceptance_20261223.json`（`all_pass: true`；公开仓收录于 `docs/2026-12-23/evidence/live_steam_acceptance_20261223.json`）。主报告入口：[画世界Pro-Proton问题优化报告.md](../画世界Pro-Proton问题优化报告.md)。
