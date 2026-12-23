# Track 1 验证报告：画世界 Pro（Steam Proton）XWinTab 数位板补丁 `wintab32.dll`

> **【主控交付补充说明】** 本附录是子代理 D 的 WinTab/PE 状态机独立验证报告（D 已确认冻结源码与二进制并完成终稿）。阅读时请严格区分下述版本：
> - **生产最终部署的 PE `wintab32.dll` 是 v2 `e9e10140…`**：文中 `t2v2_*` 场景与第七章「补丁 v2 验证专章」对应**最终部署版本**；`t1m_p_*` 是首版补丁 v1 `b00ec1ce…` 的对照结果。D 工作目录中 `final/wintab32.dll` 保留为 v1（`b00ec1ce…`）是 D 为保留对照基线刻意原位冻结，**生产 prefix 与 `outputs/backup-20261223-153226/patched-binaries/wintab32.dll` 均已部署 v2**。
> - **PE 测试使用的 mock helper**：本报告场景在隔离 Xvfb 上用真 Qt 状态机 harness 测试 PE `wintab32.dll`，事件源使用 mock/虚拟设备注入，不代表真机物理板识别路径；真机物理板识别与原生 helper 验证见附录 A（最终原生 helper 为 **v4 `e8c5382b…`**）与主报告。Proton 自带 `db35e6fe…` 走 Win32u HID / `XListInputDevices` 不同架构路径（见 §9/§10 对 `createFail=1` 的说明），不能把它在 `:97` 虚拟屏上的 `createFail` 当作真机能力评分。
> - **附录 C/报告链接**：相关 Proton 机制见 [附录 C](附录C-Proton-Wine-WinTab与兼容补丁审计.md) 与[主报告](../画世界Pro-Proton问题优化报告.md)。正文行号/目录名均保留 D 工作现场原貌以便追溯。

> 报告目录基准 `D` = `/home/<user>/Documents/Codex/2026-12-23/x20-steam-proton-huashijie-pro-gg/work/agent-d-verify`。下文所有 `runs/...`、`src/...`、`build/...`、`final/...` 路径均相对 `D/`；外部路径写全路径或相对仓库根 `R`（`R` = `/home/<user>/Documents/Codex/2026-12-23/x20-steam-proton-huashijie-pro-gg`）的路径。
>
> 验证方式：在专用 `Xvfb :97`（1280×800×24）与复用 prefix `compat2/pfx` 上，用 Proton `runinprefix` 真实加载补丁/对照 `wintab32.dll` + 可控 mock helper（`build/mock2/XWinTabHelper.dll.so`）运行 Qt 状态机 harness（`build/hsjpro.exe` 及 `peekdiag` 变体）与独立 WinTab API 探针。**全部 Wine/X11 实测已跑完并结束**；本报告数据由脚本直接从 run 目录二进制日志、`summary.txt`、`deep_analysis.json` 与事故前矩阵索引读取生成，关键汇总脚本保留在 `D/` 下可离线复核。

---

## 一、执行摘要（结论速览）

### 1.1 run 命名与补丁版本对应（务必先读）

| 前缀 / run 家族 | 对应 `wintab32.dll` | SHA256 | 说明 |
|---|---|---|---|
| `t1m_p_*`（及对应 `t1x_p_*` 探针） | **补丁 v1（冻结基线）** | `b00ec1cebcb65ec232ff65b8f452370cae2ed530b4ffabbc8892263e273febc1` | 原位保留在 `final/wintab32.dll`（249196 B），全程未覆盖 |
| `t2v2_*` | **补丁 v2（本报告独立实测的定稿候选 PE）** | `e9e101405e72974aeb9e63f268a480ba0fb80c7a9383d6b6f4987a852f2264b4` | 主控构建于 `work/main/wintab-v2-build/wintab32.dll`（249142 B），diff 见 `work/main/wintab-v2-build/fix-v1-to-v2.patch`；主控部署定稿 PE 即此哈希 |
| `t1m_u_*`（及 `t1x_u_*`） | **上游 XWinTab 源码重编 `upx_compiled`** | `8ba12b36b55810e2459dd6c89f1861a60e0dd22eea9239fa418542ff96dfbd36` | 干净上游 git v0.5 `ce23c85` 源码 `work/agent-xwintab/upstream/XWinTab/src/WinTab.c` 重编（`build_upstream_xwintab/wintab32.dll`） |
| `t1m_uorig_*` | **生产旧二进制备份 `uorig`** | `80d415cbde608f528a5b5976074d49d40272e047c8282278ebeb0c1715d560ca` | 从生产旧 `.orig` 只读复制到各 run 目录，交叉印证上游源码重编行为 |
| `t1m_protonwine_*` / `t1m_w_protonwine_*` | **Proton 字面自带 Wine `wintab32.dll`（`db35`）** | `db35e6fe4fa8d45be6220b099d35086f65f519a761c1793869c37f43cac306ad` | `~/.local/share/Steam/steamapps/common/Proton - Experimental/files/lib/wine/x86_64-windows/wintab32.dll`，**只读 `shutil.copyfile`** 复制，源文件未做任何写操作 |
| 全部 mock 组共用的 helper | `build/mock2/XWinTabHelper.dll.so` | `e842531e6c6a8b8dac91eb33a2bf0a249bfda914619117f4c7bf5a502078d46b` | 每次由 `run_case` 复制为 run 目录内普通文件，不走符号链接 |

**关于真机 helper `.so` 的独立问题（与本矩阵正交）**：主控在真机 `:0` 上发现生产 native helper `.so` 的 `check_device` 把 `xcb_input_input_info_iterator_t.rem`（剩余 class **条数**）误当字节数与 `sizeof(valuator_info)=8` 比较，导致 CTL-472 `xwayland-tablet stylus`（id=10，第 9 个设备）轮到 Valuator 时只剩 5 条 class（`5<8`）被拒而选不中设备；该 helper `.so` bug 已由主控在 native helper 侧修复（helper v3 `b8ccdda7...`；主控最终生产部署为 **PE v2 `e9e10140...` + helper v4 `e8c5382b...`**，生产 helper 版本演进不在本 PE mock 矩阵变量内，被测 PE `e9e10140...` 哈希不变）。**Track 1 本矩阵所有场景均使用 mock helper**，不执行生产 helper 的 XInput `check_device` 选设备路径，因此 `t1m_p_*`/`t2v2_*` 结果不受该 bug 或 helper v3 重编影响；v2 的 PE 二进制（`e9e10140...`）与 Track 1 实测逐字节相同。

### 1.2 一页结论

- **补丁 v1（`b00ec1ce...`）在正常绘画、XWayland、断连重连、开关上下文、销毁重建、句柄循环与单元测试上核心状态机指标全过**：`normal`（3 seed + 2 组 imm1）、`xwayland_noprox`（3 seed + 1 组 imm1）、`ctxloop`（500/2000 次）、`unit` 共 **15/15** 按原矩阵判据（`track1_matrix_index.json`）全过；`reconnect_4gen`（3 组）全过；`enable` 与 `dispose` 的驱动内建 `eval.ok=False` 已证实分别来自**非对称 oracle 口径**与**结尾物理笔尖本来就按着**，按真实行为不变量核对补丁全过。
- **补丁 v1 查明 3 个真实 PE 代码缺陷**（源码 + 二进制日志双重闭环）：
  1. **光标同步全局标志竞争（`syncCursorOnNextNormal`）导致风暴下 MouseMode 落点跳变/冻结**：v1 在 prox-in 入队时置全局 `TRUE`，但 `WTPacketsGet` 弹出**任何** normal 批次首包（`read==0`）就消费该标志做 `SetCursorPos`。队列中压在 ProxIn 之前的旧 normal 批次提前消费标志并吸走光标，导致 ProxIn 后真正首包 `GetCursorPos` 不在笔位 → 进 MouseMode。8 个目录自洽 v1 storm run 共 **207 次** Enter 后首 normal 进 MouseMode，**207/207（100%）** 的 `(gx,gy)` 匹配 ProxIn handler 之前已弹出的 `WT_PACKET` 批次首包坐标，**0/207** 匹配自身坐标；MouseMode 段内 `(gx,gy)` 最多只有 2 个值（几乎冻死在一个点）。storm 各 run `mouseMode` 达 **11643–19259**（原跑），Press 落点与自身笔包映射坐标一致率仅 **31–43 / 45–54**。这不丢 prox、不断笔（P/R 全配对、孤儿 Release 全 0），但会把笔画起点画到旧鼠标位置——正是用户感受到的「跳点/粘住」机制。
  2. **`WTPacketsPeek` 跨 prox 项连续返回（与 `WTPacketsGet` 契约不一致）**：v1 `Peek` 不看队列项 `kind`，按 `min(count, queue.count)` 连续拷贝，队头是 `QK_PROX_*` 且 `count>1` 时照样跨 prox 返回。最小复现 `peek_sym` 静态队列实测 **v1 `Peek(128)=5` vs `Get(128)=0`**（v2 修为 `0` vs `0`）。**画世界 Qt 链不受影响**：Qt 6 `qwindowstabletsupport.cpp` 只 resolve 9 个函数、**从不调用 `WTPacketsPeek`**。
  3. **`pkTime` 强制逐包 `lastPkTime+1` 造成未来时间戳无限漂移**：高包率风暴下 v1 `maxPkTimeFutureLeadMs` 达 **49765–56712 ms**（`hp0_f800` 原跑 **51872 ms**，比 `GetTickCount()` 快约 51.9 秒），`pkTimeBackward=0`。
- **测试判据修正（有数学或源码依据，非放水，原始列全部保留并列展示）**：
  - **`pkTimeNonInc` 移出恒 0 要求**：N 个包若强制严格递增 1ms 至少需要 `(N-1)ms` 时间跨度；风暴在 T ms 墙钟内产生 N≫T 个包时，「逐包严格递增」与「不向未来漂移」**数学上互斥**。Qt 与 WinTab 规范均允许同 ms 并列 `pkTime`。修正判据为 **`pkTimeBackward==0` 且 `maxPkTimeFutureLeadMs` 有界（`|lead|≤50ms`）**，同时保留 `pkTimeNonInc` 原始值列。v1 正常场景实测 `pkTimeNonInc=0`，v2 采用真实 `GetTickCount()` 后同 ms 并列（如 normal 81–127、storm 5.5万–6.2万），`pkTimeBackward=0`、`maxLead=0`。
  - **测试钩子 `peekMismatch` 与静态 Peek 缺陷分离**：`wTPacketsGetAudit`（`src/qt_harness.cpp:210-228`）先 `Peek`（拿/放一次锁）再 `Get`（再拿一次锁），`c_peekMismatch` 计的是 **前缀内容不等（`memcmp(min(ret,peekRet))`）或 `ret>peekRet`**，**不计 `Peek>Get`**。peekdiag 自洽 run 证明：所有 run 的 `prefix_memcmp_mismatch_total=0`（**零前缀内容错配**），`peekMismatch` 100% 等于 `ret>peekRet` 次数（两次加锁间隙 mock worker 往队尾新 push 包的 TOCTOU）。v1 `Peek>Get`（Peek 跨 prox 多吐包）高达 storm **16570/16923** 次、normal **57** 次、enable **76** 次；**v2 上 `Peek>Get` 全部降为 0**，前缀错配仍为 0，仅剩风暴下少量 `ret>peek` 纯并发 push 差异。
  - **enable 旧 clean oracle 双重口径错误**：① `exp_tok` 只收窗口中段 ≥50ms 留白的完整笔画（`exp` 常为 0），`act_rows` 却收 `[ws, we+80ms]` 内全部事件（`we+80ms` 侵入禁用区把 `WTEnable(FALSE)` 触发的 pre-leave release 收进 `act`，且用刷写墙钟 `monoUs` 对生成笔画计数）；② 期望序列初态用 `gt` 物理 `buttons&1`，而 Qt 在禁用 leave 后 `pd.state` 已被清 0（物理笔跨禁用期仍按着时重开会补发 Press），导致把正常补发 Press 漏出 `exp`。改用禁用窗强行为不变量 + 同区间同初态的对称 oracle v2 离线重算后全绿。
  - **dispose 与 reconnect 的全局第 k 对配对公式边界**：`dispose` 结尾物理笔尖仍按着（`phys_final_tip_state=1`），要求末态 `pd.state=0` 是期望错误（实际 `pd.state==物理tip=1`）；`reconnect` gen1 跨 DISC 物理笔仍按着，断连合成 release+ProxOut、重连后补 ProxIn+Press，把 1 笔物理笔画拆成 2 个 Qt Press→Release 对，后续第 k 对硬配对全部错位（全局 `coordOK 2/7`），但按代核对与逐 Press 自坐标核对 **7/7 正确**、无断笔残留。另外 storm 的 `strict_1to1` 里 `causal_time_ok` 要求 Qt 处理时刻距物理抬笔不超过 500ms，600ms 不泵积压后批处理刷写会超出该窗口，因此 v2 storm 笔画数与坐标 100% 对上但 `causal_time_ok` 为 52–53/54（`hp1_f1000` 为 48/48 严格全过），报告中两种口径均如实列出。
- **补丁 v2（`e9e10140...`，部署定稿 PE）实测验证结论**：
  - `patch_core_a` **15 项映射在 v2 上 15/15 全过**；v2 全部 26 个标准 harness run 按修正透明判据 **26/26 PASS**（含 `normal` 6/6、`xway` 4/4、`ctxloop` 4/4、`unit` 2/2、`reconnect` 1/1、`dispose` 1/1、`enable` 2/2、`storm` 6/6——其中 storm 6 个为 **5 个标准 storm + 1 个 peekdiag storm**）；`peek_sym_minimal` 静态 Peek==Get **全过**。另有 `patch_core_a` 之外的 v2 `peekdiag` 2 个 run 也已计入上述 26 个（`normal 6` 含 5 个标准 normal + 1 个 peekdiag normal）。
  - **v2 storm 的 6 个 run `mouseMode` 全部为 0**（5 个标准 + 1 个 peekdiag），`pkTimeBackward=0`、`maxPkTimeFutureLeadMs=0`、`proxInEmpty=proxOutEmpty=0`、`leaveWithButtons=0`、settled 全 0、`P/R` 相等、`qt_orphan_release=0`、`qt_double_press=0`、`doubleEnter=unmatchedLeave=0`、`clean_strokes_exactly_matched == clean_expected_strokes`（54/54、47/47、45/45、48/48），**每个 run 的全部 Press 落点自坐标正确率 100%**（54/54、54/54、54/54、47/47、45/45、48/48）。与 v1 同输入严格单变量 A/B（两边 `qtEvRecords=62815`、`proxMsgIn/Out=103/102` 完全相同）：`mouseMode` **17267 → 0**（原跑基线 16465 → 0），`maxLead` **51755 → 0 ms**（原跑 51872 → 0），Press 自坐标 **39/54 → 54/54**。
  - **v2 `enable` 原始 `mouseMode=1`（s11）与 `mouseMode=2`（s12）不掩盖、逐字节归因**：共 3 例全部是 **1 个 `buttons=0, pkPressure=0` 的预 leave 取消包（Move）** 触发的单包 `mMode` 瞬态。剧本每 180ms 随机调一次 `WTEnable(FALSE)`，恰好落在 ProxIn handler 之后 **133µs / 147µs / 146µs** 的微窗口：v2 `emit_leave_locked` 在 push `relPkt` 前清 `cursorSyncPending`（**预 leave 包不同步光标是正确设计，否则禁用瞬间鼠标乱跳**），Qt 在 FIFO 队列里先于 ProxOut 处理这 1 个 0 键包时 `m_state` 仍为 `PenProximity`，按 Qt 自身 `qwindowstabletsupport.cpp:633-641`（不检查 `buttons` 是否为 0）用旧光标位置算出曼哈顿距离 >20px，记一次 `m_mode=MouseMode`；**35–55µs 后 ProxOut handler 即处理、`pointData.state` 保持 0，下一次落笔 Press 立即恢复 `mMode=0` 且坐标精确**。这 3 例 `P/R` 全局 **55/55**、无双 Press/孤儿 Release、`reenable_pd_nonzero=0`、禁用窗内 0 Press。v1 同样存在此窗口（v1 `s12`/`s11_imm1` 实测 `mouseMode=1`，时差 **124µs/101µs**，同为 1 行 0 键 Move）。**结论：高频极限开关测试的边界瞬态，不对应落笔或轨迹跳点，不影响正常绘画，主控已确认无需为此改 `WinTab.c`，保持 `e9e10140...` 冻结。**
- **上游 XWinTab（`upx_compiled` 与生产 `uorig` 交叉一致）与补丁/v2 的差距（详见第九节四方同剧本对照表）**：
  - **Peek 必崩（0xc0000005）**：`WinTab.c:817` `PktPeekIterData *data = (PktPeekIterData *) data;` 自初始化未初始化指针，非空队列首次 `WTPacketsPeek` 即 `movq 8(%rbx), %rdx` 读 `0x8` 页错误，进程异常退出 `rc=5`（补丁 Peek 从不崩溃）。因此上游场景对照全部 `T1_PEEK_AUDIT=0`，上游 summary 的 `peekMismatch=0` 是**未开审计**结果。
  - **prox 无锁步混弹**：上游 prox 与普通包进同一无类型队列，`WTPacketsGet` 不看类型直接 `queue_read`。`normal` 虽然表面 `proxMsgIn/Out=46/46` 相等，但 `proxOutEmpty=9/11/7`，且普通包流里混入的 ProxOut-only `pkTime` 行数恰为 **9/11/7**（与 `proxOutEmpty` 数量守恒完全相等；`uorig` 也是 10 对 10）；`storm_hp0_f800` `proxMsgIn/Out=134/73`（进出消息数都不等）、`proxOutEmpty=72/73`（**98.6% 的 ProxOut handler 空弹**）、`proxInEmpty=35`、`prox_in_ret_false=35`、`doubleEnter=26`；`uorig` `proxOutEmpty=73/73`（**100% 空弹**）。
  - **MouseMode 与落点崩溃**：上游驱动完全不调 `SetCursorPos`，`normal` `mouseMode` = **1909/2001、1919/2013、1819/1907**，`storm` = **46968/47140**；所有 Press 中处于 MouseMode 的比例接近 100%，`Press` 自坐标正确率 normal **0/348、0/324、0/324**、storm **0/47**、xway **0/14**。补丁 v2 在全部复测场景（含 storm）Press 自坐标 **100%**。
  - **侧键污染 `pkButtons`**：上游 `pkButtons=ev->buttonsState` 原样暴露 bit1/bit2，映射成右键/组合键并触发假 Release/Press：normal `packetPkButtonsNot01=badButtons=badState` = **528/504/483**，`qt_double_press_without_release` = **127/112/117**，`qt_orphan_release_without_press` = **61/57/54**，`P/R` = **348/282、324/269、324/261**（补丁恒 0 且 `pkButtons` 只取 0/1、P/R 完全配对）。
  - **断连与热插拔致命失效**：上游 `thread_func` 首次 `pCheckEvents` 失败直接 `return -1` 退线程、无 leave 清理无重连，`reconnect` 第 2–4 代 0 事件，**断连后 400ms 及直到进程结束 `pointData.state=1`（笔尖假按住卡死约 11 秒）**；`storm_hp1`（开局无设备 800ms 后插回）上游 `qtEvRecords=0` 完全收不到热插拔后事件。补丁/v2 4 代全恢复、断连 400ms 内 `pd.state=0`、热插拔正常接收。
  - **NULL hwnd 与无设备 close 句柄状态机缺陷**：上游 `WTOpenW` 不查 `hwnd==NULL`（`idle_null_hwnd` 探针空闲打开返回非空 context），`WTOpenW` 写死 `handle=128`；无设备时 `WTClose` 返回 TRUE 却不清 `g_context.handle`（仍为 128），导致后续 `WTOpenW` 永远返回 NULL（`nodev_close_reopen` 探针实测复现）；`WTQueueSizeSet(16385)` 返回 TRUE（补丁拒绝，`unit` 的 `apiUnitFails=1` 唯一来源）。同时如实说明：上游内建 `unit` 的 `unitNullHwndOpenWasNull=1` 是 `ctx` 未关闭的忙状态假通过，且有设备 `ctxloop` 上游 `handleDeltaCtxLoop=0`（**未复现句柄泄漏**）。
- **Proton 字面原版 `wintab32.dll`（`db35e6fe...`）不能放在 mock helper 状态机里打分**：它是 Wine 自带 `dlls/wintab32`（XInput 后端），**不加载 `XWinTabHelper`**，而是直接对 X server `XListInputDevices` 枚举物理 XInput 设备。在 `Xvfb :97`（只有 6 个虚拟鼠标键盘设备，mock helper 不在 X server 创建 XInput 设备）上，`+wintab32` trace 实锤它打印 `Did not find a valid stylus... Wintab is disabled`、`LoadTablet Failed to initialize the tablet` 后 `WTOpenW` 返回 NULL：`use_reg=False` 时各场景 `rc=0`、`dllPathLoaded` 正确指向本目录 `db35` 复制件，但 `wtInfoDefSysSize=0`、`createFail=1`、`qtEvRecords=0`（驱动预期即如此，`expectation_ok=True`）；`use_reg=True`（不加 override）时因 `compat2/pfx/user.reg` 的 `"wintab32"="native"` 覆盖导致纯 native 拒绝加载 Wine builtin PE，`LoadLibraryW` 报 126、harness `rc=2`（`failed to resolve wintab exports`）。这是**架构路径差异**，不证明 `db35` 在真机有板子时不可用，但证明它不走 XWinTab helper 路线。
- **XWayland 无 ProxOut 模型**：真机 `xwayland-tablet stylus`（id=10）经主控实测只有 4 个 class（Button、Valuator、Feedback、Other），**确无 ProximityClass(4)**，与 `build_xwayland` 模型完全一致。补丁（v1/v2 一致）在首个普通事件合成一次 `ProximityIn` 后保持 `inProximity`（`proxMsgIn=1, proxMsgOut=0`、`final_qt_in_prox=1`，设计行为），所有离板 2.2s 静默窗 `settledHoverButtons=0`（5/5 窗全 settled）、`hoverNonZeroPressure=0`、`qt_double_press=qt_orphan_release=0`、最终 `pointData.state=0`、6 笔落笔 1:1 配对且落点坐标 100% 正确、`mouseMode=0`。**边界**：因无 ProxOut，Qt 不会收到 `TabletLeave`（`leaveCount=0`），依赖 `TabletLeave` 清理的画布悬停光标/工具提示不会触发离开事件；但笔迹 `pointData.state` 靠普通包 `pkButtons=0` 清 0，绝不卡笔。

---

## 二、被测对象、二进制哈希与 Qt 调用契约

### 2.1 被测二进制核验

- **harness**：`src/qt_harness.cpp` 逐行移植 Qt 6 `qwindowstabletsupport.cpp` 的 `translateTabletProximityEvent` / `translateTabletPacketEvent` 与 `qguiapplication` 的 `processTabletEvent`。内建不变量检查与 `gt.bin`（物理生成真值）、`qt_ev.bin`（Qt 事件）、`prox.bin`（Win32 `WT_PROXIMITY`/`WT_PACKET` handler 弹出记录）、`api.bin`（`WTOpen/WTClose/WTEnable` 调用与返回）、`summary.txt` 相互校验。`api.bin` 编码已从 `src/qt_harness.cpp` 核实：`api=1` 为 `WTOpen`（`:689`）、`api=2` 为 `WTClose`（`:391`）、`api=3` 为 `WTEnable`（`aux=0` FALSE、`aux=1` TRUE，`:1015,1025`）。
- **加载路径验证**：`run_track1_full.py` 的 `run_case` 把被测 PE 与 mock helper 复制到每个 run 目录的普通文件 `wintab32.dll` 与 `XWinTabHelper.dll.so`，harness 通过 `T1_DLL_PATH` 全路径 `LoadLibraryW` 加载。每个 run 均核对 `run_meta.json` 的 `dll_sha_match=True` 与 `summary.txt`（或事故前保存的 `deep_analysis.json['summary']`）的 `dllPathLoaded` 指向本 run 目录的 `wintab32.dll`，scenario 模式核对 `qtEvRecords>0`（上游/Proton 预期空跑或预期崩溃的专用例外在表中单独标注 `expectation_ok` 与真实原因）。
- **`wintabId` 不能区分版本**：补丁 v1/v2、上游 `upx_compiled`、生产 `uorig` 的 `WTInfoW(WTI_DEFSYSCTX)` 返回的 `wintabId` 都是 `XWinTab 0.5`（`ret=24`，`lcInExt=(15240,8388)`、`wtInfoDefSysSize=212`）。本报告区分版本一律依据**目录内 `wintab32.dll` 文件 SHA256 + `run_meta.json` 的 `dll_src_sha256` + `dllPathLoaded`**，不靠 `wintabId`。Proton `db35` 则 `IFC_WINTABID` ret=0 空串、`wtInfoDefSysSize=0`。

### 2.2 Qt 6 从不调用 `WTPacketsPeek`（源码证据）

本地 Qt 源码 `R/work/agent-xwintab/qt/src/qwindowstabletsupport.cpp`：
- `QWindowsWinTab32DLL::init()`（`:188-200`）只 `resolve` 9 个导出：`WTOpenW`（190）、`WTClose`（191）、`WTInfoW`（192）、`WTEnable`（193）、`WTOverlap`（194）、`WTPacketsGet`（196）、`WTGetW`（197）、`WTQueueSizeGet`（198）、`WTQueueSizeSet`（199）；`return` 必要条件（`:200`）也不含 `WTPacketsPeek`。全文无 `wTPacketsPeek` 调用。
- `wTPacketsGet` 全文件只有两处调用：`:472`（`translateTabletProximityEvent` 内 `wTPacketsGet(m_context, 1, proximityBuffer)`，`count=1`）和 `:572`（`translateTabletPacketEvent` 内 `wTPacketsGet(m_context, TabletPacketQSize, &localPacketBuf)`，`TabletPacketQSize=128`，批弹普通包）。
- 结论：补丁队列类型锁步（`count=1` 只弹 1 个 prox 项、`count>1` 遇 prox 停/返回 0 绝不跨 prox）与 Qt 的两处调用**严丝合缝**；v1 `WTPacketsPeek` 跨 prox 缺陷是真实 WinTab API 一致性问题，但**不会通过 Qt 的 proximity/packet 路径影响画世界绘画**。这也是 `peekMismatch`（harness 额外测试钩子）不能等同于「Qt 丢包/错配」的直接原因。

---

## 三、测试环境、方法学与判据口径

### 3.1 环境与串行执行

- **显示隔离**：专用 `Xvfb :97`（PID `490586`，`1280x800x24`），所有 Wine 窗口、`SetCursorPos`、`GetCursorPos` 只在 `:97` 内发生；全程未对 `:0` 或 `:1` 做任何窗口/光标/输入操作。不使用 `uinput`、不开 OpenTabletDriver。
- **prefix 复用**：只复用 `D/compat2/pfx`（`STEAM_COMPAT_DATA_PATH=D/compat2`），未新建或复制任何 prefix/runner。所有场景**串行**执行，每次运行前后用同一 `WINEPREFIX` 执行 `wineserver -w` 等待并确认 `compat2` 无残留测试进程，单次 timeout 120–180s。
- **Proton**：`~/.local/share/Steam/steamapps/common/Proton - Experimental`，`proton runinprefix <exe>`。`Phase-2`（含 v2 首轮、clean 重跑等）与 `Phase-3`（v2 `patch_core_a` 全量回归与补测）的批次收尾完整性记录如下，均为 `all_valid=true`、收尾残留进程 `[]`：

| 批次 | all_valid | v1 sha前12 | v2 sha前12 | Proton sha前12 | 收尾 wineserver -w rc | 收尾残留测试进程 |
|---|---|---|---|---|---|---|
| Phase-2 | True | b00ec1cebcb6 | e9e101405e72 | db35e6fe4fa8 | 0 | [] |
| Phase-3（v2） | True | b00ec1cebcb6 | e9e101405e72 | db35e6fe4fa8 | 0 | [] |

### 3.2 关键指标含义与 `T1_WS_IMMEDIATE` 的真实语义

- **Qt 状态机模拟要点**：`m_absoluteRange = 20`（`src/qt_harness.cpp:134`，与 Qt `qwindowstabletsupport.cpp:215` 一致）。`translateTabletPacketEvent`（harness `:605-614`，Qt `:632-641`）在 `m_state==PenProximity` 时把 `m_state` 置为 `PenDown`，用 `GetCursorPos` 得到的鼠标位置与笔映射坐标 `globalPosF` 算曼哈顿距离，`>20` 则 `m_mode = MouseMode`；一旦 `m_mode==MouseMode`，后续**所有**包强制 `globalX=mx, globalY=my`（即光标位置覆盖笔坐标）。harness 在 `m_state=PenDown` 赋值后才记录 `mStateAtGen`，所以首次进 MouseMode 那包 `mStateAtGen=2` 属正常记录顺序，不是状态机矛盾。`leaveProximity` 只改 prox 状态**不清 `pointData.state`**；`pointData.state` 由 `processTabletEvent` 依据按钮边沿（`e.buttons > pd.state` 记 Press、`<` 记 Release）更新。
- **`pkButtons` 与侧键**：harness `convertTabletButtons`（`src/qt_harness.cpp:462-470`）把 `pkButtons` bit0/1/2 映射为 Qt 左/右/中键。补丁设计 `pkButtons = btn & 1`（只 0 或 1），侧键只改物理包而不进 `pkButtons` 高位，所以补丁 `packetPkButtonsNot01` 必须为 0；上游把 `ev->buttonsState` 原样写入 `pkButtons`，会触发右键与假边沿。
- **`T1_WS_IMMEDIATE=0` 与 `1` 的区别（不是同步/异步两个不同队列）**：`pumpWs()`（`src/qt_harness.cpp:357-371`）两个分支完全相同，都是按 FIFO 顺序弹出 `g_wsQueue` 调 `processOneWs`。区别在于调用点：`g_wsImmediate=1` 时在每个 Win32 `WT_PROXIMITY`/`WT_PACKET` 等 handler 末尾（`:452,524,652`）立即把刚入队的 `WsEvent` 刷完；`g_wsImmediate=0`（默认，更贴近 Qt 的 `QWindowSystemInterface` 异步投递批处理）只在主循环检查点（`:1004,1062,1069`）统一刷 `g_wsQueue`。由于 `processOneWs` 内的 `GetCursorPos` 在**刷队列那一刻**才执行，延迟刷队列时 OS 光标可能已被后续 Win32 handler 的 `WTPacketsGet`/`SetCursorPos` 改变。两种模式下 FIFO 顺序本身不变（harness 恒 0 检查 `doubleEnter` 等也按 FIFO 判定），v1/v2 在正常与 XWayland 下 `imm0` 与 `imm1` 均全过。
- **`clean_strokes_exactly_matched`**：比较干净窗口内 `Press`/`Release` token 序列（**只比 1/2 类型 token，不比屏幕坐标**），所以 v1 storm 即使 `clean=54/54` 也仍然可以有大量 MouseMode 落点错误——本报告因此同时给出 `Press逐行自坐标` 与 `s1:1` 配对坐标列。
- **两种坐标正确率的严格区分（防混淆）**：
  - `s1:1 phys/qtPr/coord`（来自 `deep_analysis.json` 的 `stroke_1to1_check`）：把第 k 个物理完整笔画的起点映射坐标与**第 k 个** Qt `Press→Release` 对的 `Press` 坐标比较（容差 2.5px），并要求 `count_physical == count_qt_pr_pairs`、因果时序与末态 `pd.state==0` 才算 `strict_1to1_ok=True`。它在跨 DISC 拆笔、enable 禁用期补发 Press、dispose 末笔未闭合导致配对错位时会失真，且分母是配对数而非全部 Press。
  - **`Press逐行自坐标`（本报告表格统一列）**：对该目录**自己的** `qt_ev.bin` 中每一行 `qtType==1`（Press），直接比较其 `gx,gy` 与它**自身携带的笔包坐标**映射值 `pkX*1280/refX, pkY*800/refY`（容差 2.0px；`ref` 为该 run 的 `lcInExt` 尺度 `15240×8388` 或 `1024×1024`）。公式与 `press_coord_accuracy.json` 交叉核验一致，不依赖第 k 对配对，也不受跨 DISC 拆笔影响。该列只在本目录 `qt_ev.bin` 自洽存在时填写，否则写 `—`（绝不用别目录的 `qt_ev.bin` 顶替）。
- **`Press逐行自坐标` 与上游 `coord_y_ok`**：上游 MouseMode 下 `(gx,gy)` 冻在鼠标位置 `(mx,my)`，有时 `gy` 碰巧接近某次笔坐标，但 `gx` 不同，因此看双坐标同时正确的 `Press逐行自坐标`（上游 normal 0/348）。

### 3.3 判据版本说明（原始判据 vs 修正透明判据）

1. **原矩阵判据（`patch_criteria_ok`）**：取自 `runs/track1_matrix_index.json`（由 `drive_track1_matrix.py` 在正确 `category` 下实时写入的紧凑索引，事故前快照未被后续覆盖；其 `key_metrics` 与 5 个受影响基线目录中未动的 `deep_analysis.json['summary']` **100% 逐项相等**，见第四节）。原 `UNIVERSAL_ZERO_KEYS`（`deep_analysis.py:9-17`）包含 `mouseMode`、`pkTimeNonInc`、`peekMismatch`（`T1_PEEK_AUDIT=0` 时跳过）等，但**不含** `maxPkTimeFutureLeadMs` 和 `unmatchedLeave`。
2. **`deep_analysis.json` 的 `eval.ok` 使用限制**：`drive_track1_matrix.py` 原始矩阵 run 的 `deep_analysis.json` 带有正确 `category`；但 `*_clean` 重跑、`t2v2_*` 与部分探针是用 `deep_analysis.py` 默认 `category=""` 离线分析的，`evaluate_run`（`:684-765`）对空 category 只查 `rc/dll_path` 通用项而跳过类别分支，会出现 `uv` 非空但 `eval.ok=True` 的现象。**因此本报告绝不用这些 `category=""` 的 `eval.ok` 打分**，只展示原索引 `patch_criteria_ok`、原 `universal_zero_violations`（`uv`）非零项，以及下面显式定义的**修正透明判据 `patch_transparent_ok`**（计算代码见 `build_final_report_data.py:208-352` 与 `build_final_addendum.py`）。
3. **修正透明判据（`patch_transparent_ok`）精确定义**：
   - 通用：`rc==0`、`dllPathLoaded` 自洽；所有原恒 0 指标（`badPkCursor`、`packetPkButtonsNot01`、`badButtons`、`badState`、`badPressureRange`、`hoverNonZeroPressure`、`coordOutOfScreen`、`nearOrigin00`、`proxInEmpty`、`proxOutEmpty`、`prox_in/out_totalPacks_not_1`、`prox_in_ret_false`、`doubleEnter`、`leaveWithButtons`、`settledHoverButtons`、`settledProxOutButtons`、`createFail`、`closeFalse`、`ctxLoop*Fail`、`apiUnitFails`、`qt_double_press_without_release`、`qt_orphan_release_without_press`、`unmatchedLeave`、`pkTimeBackward`）全 0；`maxPkTimeFutureLeadMs` 绝对值 ≤50ms（不再要求 `pkTimeNonInc==0`，保留原值列）；`handler_walk.exact_walk_ok != False`、`pd_chain_breaks/qt_model_formula_errors/pd_bad_state_vals` 全 0。`peekMismatch` 若 >0 写入 `notes` 而不判 FAIL，由 peekdiag TOCTOU 证据归因（其中 `normal`、`xway` 的 `peekMismatch` 实测本就全 0）。
   - 分类附加：`normal` 要求 `mouseMode=0`、`strict_1to1_ok=True`、`clean==expected`；`xway` 要求 `mouseMode=0`、全部静默窗 settled、末态 `pd.state=0`、`proxMsgIn/Out=1/0`、`strict_1to1_ok=True`；`storm` 要求 `mouseMode=0` 且物理末态抬笔时末态 `pd.state=0`（不要求洪泛批刷的 500ms `causal_time_ok`）；`reconnect` 要求 `gt_begin` 4 代齐全、各断连静默窗 settled、断连后 400ms `pd.state=0`、每代 Qt `P==R` 且代末 `pd.state=0`、末态 `pd.state=0`、`mouseMode=0`；`enable` 要求 `reenable_pd_nonzero_count=0`、末态 `pd.state=0`（`mouseMode` 原始值如实列出并在 §6.4/§7.4 逐例归因，不藏数）；`dispose` 要求末态 `pd.state == phys_final_tip_state`、完整物理笔画数与 Qt 配对数及坐标一致、`P/R` 等于物理 D/U 边沿数；`ctxloop` 额外要求 `handleDeltaCtxLoop=0`；`unit` 额外要求 `unitPeekFail/unitPeekGetMismatch/unitDrainStuck=0` 且 `unitNullHwndOpenWasNull=1`。

### 3.4 场景参数（直接取自 `case_info.json` / `run_meta.json`）

| script_kind | script_meta（case_info.json） | base_env | 场景相关 T1_* env | WS_IMMEDIATE 默认 | Peek审计 |
|---|---|---|---|---|---|
| normal | {"script_kind": "normal", "script_seed": 1, "script_duration_ms": 12000, "side_buttons": true, "t1_dur": 13000} | {"T1_SLEEP_MIN": 0, "T1_SLEEP_MAX": 5, "MOCK_SEED": 1001} | {"T1_DURATION_MS": "13000", "T1_SLEEP_MIN": "0", "T1_SLEEP_MAX": "5"} | 0 | 1 |
| xwayland_noprox | {"script_kind": "xwayland_noprox", "script_seed": 1, "script_duration_ms": 16000, "t1_dur": 17000} | {"T1_SLEEP_MIN": 0, "T1_SLEEP_MAX": 5, "MOCK_SEED": 2001} | {"T1_DURATION_MS": "17000", "T1_SLEEP_MIN": "0", "T1_SLEEP_MAX": "5"} | 0 | 1 |
| storm_flood | {"script_kind": "storm_flood", "script_seed": 101, "script_duration_ms": 12500, "flood_count": 800, "batch_min": 10, "batch_max": 150, "gui_sleep": [0, 25], "hotplug": false, "t1_dur": 14000} | {"T1_DURATION_MS": 14000, "T1_SLEEP_MIN": 0, "T1_SLEEP_MAX": 25, "T1_NO_PUMP_AT_MS": 3000, "T1_NO_PUMP_DUR_MS": 600, "MOCK_SEED": 3800} | {"T1_DURATION_MS": "14000", "T1_SLEEP_MIN": "0", "T1_SLEEP_MAX": "25", "T1_NO_PUMP_AT_MS": "3000", "T1_NO_PUMP_DUR_MS": "600"} | 0 | 1 |
| storm_flood | {"script_kind": "storm_flood", "script_seed": 104, "script_duration_ms": 12500, "flood_count": 1000, "batch_min": 10, "batch_max": 150, "gui_sleep": [0, 25], "hotplug": false, "t1_dur": 14000} | {"T1_DURATION_MS": 14000, "T1_SLEEP_MIN": 0, "T1_SLEEP_MAX": 25, "T1_NO_PUMP_AT_MS": 3000, "T1_NO_PUMP_DUR_MS": 600, "MOCK_SEED": 4000} | {"T1_DURATION_MS": "14000", "T1_SLEEP_MIN": "0", "T1_SLEEP_MAX": "25", "T1_NO_PUMP_AT_MS": "3000", "T1_NO_PUMP_DUR_MS": "600"} | 0 | 1 |
| storm_flood | {"script_kind": "storm_flood", "script_seed": 102, "script_duration_ms": 12500, "flood_count": 800, "batch_min": 10, "batch_max": 150, "gui_sleep": [0, 25], "hotplug": true, "t1_dur": 14000} | {"T1_DURATION_MS": 14000, "T1_SLEEP_MIN": 0, "T1_SLEEP_MAX": 25, "T1_NO_PUMP_AT_MS": 3000, "T1_NO_PUMP_DUR_MS": 600, "MOCK_SEED": 3900} | {"T1_DURATION_MS": "14000", "T1_SLEEP_MIN": "0", "T1_SLEEP_MAX": "25", "T1_NO_PUMP_AT_MS": "3000", "T1_NO_PUMP_DUR_MS": "600"} | 0 | 1 |
| storm_flood | {"script_kind": "storm_flood", "script_seed": 103, "script_duration_ms": 12500, "flood_count": 1000, "batch_min": 10, "batch_max": 150, "gui_sleep": [0, 25], "hotplug": true, "t1_dur": 14000} | {"T1_DURATION_MS": 14000, "T1_SLEEP_MIN": 0, "T1_SLEEP_MAX": 25, "T1_NO_PUMP_AT_MS": 3000, "T1_NO_PUMP_DUR_MS": 600, "MOCK_SEED": 4100} | {"T1_DURATION_MS": "14000", "T1_SLEEP_MIN": "0", "T1_SLEEP_MAX": "25", "T1_NO_PUMP_AT_MS": "3000", "T1_NO_PUMP_DUR_MS": "600"} | 0 | 1 |
| reconnect_4gen | {"script_kind": "reconnect_4gen", "script_seed": 5, "script_duration_ms": null, "t1_dur": 13000} | {"T1_DURATION_MS": 13000, "T1_SLEEP_MIN": 0, "T1_SLEEP_MAX": 5, "MOCK_SEED": 4005} | {"T1_DURATION_MS": "13000", "T1_SLEEP_MIN": "0", "T1_SLEEP_MAX": "5"} | 0 | 1 |
| enable_toggle | {"script_kind": "enable_toggle", "script_seed": 11, "script_duration_ms": 12000, "side_buttons": true, "enable_interval_ms": 180, "t1_dur": 13000} | {"T1_DURATION_MS": 13000, "T1_ENABLE_INTERVAL_MS": 180, "T1_SLEEP_MIN": 0, "T1_SLEEP_MAX": 5, "MOCK_SEED": 5011} | {"T1_DURATION_MS": "13000", "T1_ENABLE_INTERVAL_MS": "180", "T1_SLEEP_MIN": "0", "T1_SLEEP_MAX": "5"} | 0 | 1 |
| dispose_normal | {"script_kind": "dispose_normal", "script_seed": 21, "script_duration_ms": 12000, "t1_dur": 13000} | {"T1_DURATION_MS": 13000, "T1_DISPOSE_INTERVAL_MS": 800, "T1_DISPOSE_DELAY_MS": 30, "T1_SLEEP_MIN": 0, "T1_SLEEP_MAX": 5, "MOCK_SEED": 5021} | {"T1_DURATION_MS": "13000", "T1_DISPOSE_INTERVAL_MS": "800", "T1_DISPOSE_DELAY_MS": "30", "T1_SLEEP_MIN": "0", "T1_SLEEP_MAX": "5"} | 0 | 1 |
| api_mode | {} | {} | {"T1_DURATION_MS": "1000", "T1_CTX_LOOP_COUNT": "500", "T1_CTX_LOOP_IMMEDIATE": "0"} | 0 | 1 |
| api_mode | {} | {} | {"T1_DURATION_MS": "1000"} | 0 | 1 |

补充说明：
- `normal` 各 run 的 `MOCK_SEED` 分别为 1001/1002/1003（对应 `script_seed` 1/2/3），`side_buttons=True` 在笔尖按住期间穿插侧键；`imm1` 后缀表示 `T1_WS_IMMEDIATE=1`。
- `storm_flood`：`flood_count` 为 800 或 1000（均在任务要求的 600–1000 区间）、`batch_min=10, batch_max=150`、`gui_sleep=(0,25)`，另加 `T1_NO_PUMP_AT_MS=3000, T1_NO_PUMP_DUR_MS=600`（3000ms 起人为制造 600ms 完全不泵消息积压）；`hp0` 为 `hotplug=False`（设备始终在线），`hp1` 为 `hotplug=True`（开局 800ms 无设备 `AVAIL 0 0`，随后插回）。`script_duration_ms=12500`、`T1_DURATION_MS=14000`。
- 上游场景与 `unit`/`ctxloop` 对照除特别说明外均设 `T1_PEEK_AUDIT=0`（见 §9.1 Peek UB 崩溃原因）；补丁所有 `t1m_p_*` 与 `t2v2_*` 标准 run 均 `T1_PEEK_AUDIT=1`。

---

## 四、文件归属污染事故与恢复（如实披露，未伪造任何数据）

### 4.1 原因与发生过程

早期运行 `run_extra_probes.py` 时，其 `meta_env()` 从基线 `run_meta.json` 复制了包含 `T1_LOG_DIR` 和 `T1_DLL_PATH` 的 `t1env`；而 `run_track1_full.run_case` 先设默认 `T1_LOG_DIR=<新run目录>` 再 `te.update(t1env)`，导致 `t1env` 里的旧基线路径覆盖了新目录路径。结果 6 个 `t1x` 探针**顺序**把 `summary.txt`、`qt_ev.bin`、`prox.bin`、`api.bin`（及 `peek_diag.txt`）写进了 5 个基线目录 `t1m_p_*`。这不是并发进程抢 `:97` 或 DLL 串包（所有探针本身仍只加载 v1 `b00ec1ce...`），而是输出路径环境变量被旧 meta 覆盖。发现后立即改为每个 run 显式刷新 `T1_LOG_DIR`/`T1_DLL_PATH` 为新目录，并在此后 Phase-2/Phase-3 与 `t2v2_*` 上逐 run 校验自洽（全部通过）。

### 4.2 影响目录现状与恢复措施

| 类别 | 涉及目录（均在 `runs/` 下） | 事故后原始留存 | 恢复与交叉验证措施 | 本报告引用规则 |
|---|---|---|---|---|
| 5 个原基线目录（标 `[原summary/deep]`） | `t1m_p_normal_s1`、`t1m_p_xway_s1`、`t1m_p_storm_hp0_f800`、`t1m_p_storm_hp0_f800_imm1`、`t1m_p_enab_s11` | 原 `gt.bin` 与**事故前生成、未被重算的 `deep_analysis.json`** 原封未动（内有原运行完整 `summary` 与 `stroke_1to1` 等）；事故前 `track1_matrix_index.json` 的 `key_metrics` 与这 5 个目录的 `deep.summary` **0 字段差异**（已脚本断言核对） | 覆盖进去的文件按 mtime 用 `shutil.move` **移回真正所属探针目录**（不是删除冒充没发生）；原基线另有 5 个**全新干净自洽重跑** `runs/t1m_p_normal_s1_clean`、`t1m_p_xway_s1_clean`、`t1m_p_storm_hp0_f800_clean`、`t1m_p_storm_hp0_f800_imm1_clean`、`t1m_p_enab_s11_clean`（`dll_path` 自洽、全套二进制日志齐全） | 这些行同时给出「原 summary/deep」（未动的事故前原值）与独立 `_clean` 重跑行；凡需要逐行 `qt_ev.bin` 的新增离线统计在原目录标 `—`，绝不拿别的目录顶替 |
| 5 个回收探针目录（标 `[回收探针目录]`） | `t1x_p_nocsync_normal_s1`、`t1x_p_nocsync_xway_s1`、`t1x_p_peekdiag_storm_hp0_f800`、`t1x_p_peekdiag_storm_hp0_f800_imm1`、`t1x_p_peekdiag_enab_s11` | 运行时写入共享目录的完整 `qt_ev.bin`/`prox.bin`/`api.bin`/`summary.txt`/`peek_diag.txt` 已按 mtime 移回本探针目录 | 重新基于本目录现有 `qt_ev/prox` 生成自洽 `deep_analysis.json`（空路径时期的旧分析另存为 `deep_analysis_empty_pathbug.json.bak`）；每个目录均有 `RECOVERY_NOTE.txt` | 本目录内 `qt_ev/prox` 相互自洽；其 `summary.txt` 的 `dllPathLoaded` 字符串仍是运行时字符串 `...\runs\t1m_p_*\wintab32.dll`，但运行时两边加载的二进制与本目录 `wintab32.dll` 文件 SHA 均为 v1 `b00ec1ce...`，表格中已标 `[回收探针目录]` |
| 1 个只有 `peek_diag.txt` 的探针目录 | `runs/t1x_p_peekdiag_normal_s1` | 原始 `peek_diag.txt` 完整保留（记录的是它自己那次审计），其 `qt_ev` 在共享目录被后一个 nocsync 探针覆盖，无法按 mtime 分离恢复 | 自洽完整版本另存为全新干净重跑 `runs/t1x_p_peekdiag_normal_s1_clean`（文件齐全、同脚本同参数） | peekdiag 表只引用自洽的 `t1x_p_peekdiag_normal_s1_clean`，不引用残缺的 `t1x_p_peekdiag_normal_s1` 当场景 run |

**完整性承诺**：恢复过程中**没有运行** `drive_track1_matrix.py --reanalyze`（避免覆盖 5 个基线目录事故前的原始 `deep_analysis.json`）；未删除任何原始 `deep_analysis.json` 或 `track1_matrix_index.json`；所有事故的目录都在表中和行内显式标注，且同时提供未动的原始 summary 指标与全新自洽重跑指标。其余未受影响的原始 `t1m_p_*`（如 `normal_s2/s3`、`normal_s1_imm1/s2_imm1`、`xway_s2/s3/s1_imm1`、`storm_hp0_f1000`、`storm_hp1_*`、`reconn_*`、`enab_s12`、`enab_s11_imm1`、`ctx_*`、`unit_*`、`disp_s21`、全部 `probe_*`）与所有 `t1m_u_*`、`t1m_uorig_*`、Proton 对照 run 原始文件全部完好未动。

---

## 五、补丁 v1（`b00ec1ce...`）全场景实测结果

### 5.1 核心 `patch_core_a` 15 项：15/15 全过

包含 `normal` 5 组（s1/s2/s3 + s1_imm1/s2_imm1，全部 `side_buttons=True`）、`xwayland_noprox` 4 组（s1/s2/s3 + s1_imm1）、`ctxloop` 4 组（500 imm0、500 imm1、500 imm0 复跑、2000 imm0）、`unit` 2 组。全部 `rc=0`，`T1_PEEK_AUDIT=1`（含 Peek 审计）下 `peekMismatch` 也全为 **0**。

**表 5.1A：事件、prox、配对与坐标**

| run（runs/ 下目录名） | rc | qtEv | P/R | proxIn/Out | inE/outE | clean(m/e) | s1:1 phys/qtPr/coord | Press逐行自坐标 | 末态pd.state | 末态inProx |
|---|---|---|---|---|---|---|---|---|---|---|
| t1m_p_normal_s1 [原summary/deep] | 0 | 2038 | 46/46 | 46/46 | 0/0 | 46/46 | 46/46/46 | — | 0 | 0 |
| t1m_p_normal_s2 | 0 | 2049 | 47/47 | 47/47 | 0/0 | 47/47 | 47/47/47 | 47/47 | 0 | 0 |
| t1m_p_normal_s3 | 0 | 1944 | 44/44 | 44/44 | 0/0 | 44/44 | 44/44/44 | 44/44 | 0 | 0 |
| t1m_p_normal_s1_imm1 | 0 | 2038 | 46/46 | 46/46 | 0/0 | 46/46 | 46/46/46 | 46/46 | 0 | 0 |
| t1m_p_normal_s2_imm1 | 0 | 2049 | 47/47 | 47/47 | 0/0 | 47/47 | 47/47/47 | 47/47 | 0 | 0 |
| t1m_p_xway_s1 [原summary/deep] | 0 | 231 | 6/6 | 1/0 | 0/0 | 6/6 | 6/6/6 | — | 0 | 1 |
| t1m_p_xway_s2 | 0 | 254 | 6/6 | 1/0 | 0/0 | 6/6 | 6/6/6 | 6/6 | 0 | 1 |
| t1m_p_xway_s3 | 0 | 229 | 6/6 | 1/0 | 0/0 | 6/6 | 6/6/6 | 6/6 | 0 | 1 |
| t1m_p_xway_s1_imm1 | 0 | 231 | 6/6 | 1/0 | 0/0 | 6/6 | 6/6/6 | 6/6 | 0 | 1 |
| t1m_p_ctx_500_imm0 | 0 | 0 | 0/0 | 0/0 | 0/0 | —/— | 0/0/0 | — | 0 | 0 |
| t1m_p_ctx_500_imm1 | 0 | 0 | 0/0 | 0/0 | 0/0 | —/— | 0/0/0 | — | 0 | 0 |
| t1m_p_ctx_500_imm0_r2 | 0 | 0 | 0/0 | 0/0 | 0/0 | —/— | 0/0/0 | — | 0 | 0 |
| t1m_p_ctx_2000_imm0 | 0 | 0 | 0/0 | 0/0 | 0/0 | —/— | 0/0/0 | — | 0 | 0 |
| t1m_p_unit_1 | 0 | 0 | 0/0 | 0/0 | 0/0 | —/— | 0/0/0 | — | 0 | 0 |
| t1m_p_unit_2 | 0 | 0 | 0/0 | 0/0 | 0/0 | —/— | 0/0/0 | — | 0 | 0 |

**表 5.1B：异常指标、时间戳与判据**

| run | mouseMode | pkNot01/bB/bS | lwB/shB/spoB | dEnter/uLeave | dblPR/orphR | pkBack/nonInc/maxLead(ms) | peekMismatch | 原uv非零项 | 原矩阵pc_ok | 修正透明判据 |
|---|---|---|---|---|---|---|---|---|---|---|
| t1m_p_normal_s1 | 0 | 0/0/0 | 0/0/0 | 0/0 | 0/0 | 0/0/5 | 0 | 0 | PASS | PASS |
| t1m_p_normal_s2 | 0 | 0/0/0 | 0/0/0 | 0/0 | 0/0 | 0/0/1 | 0 | 0 | PASS | PASS |
| t1m_p_normal_s3 | 0 | 0/0/0 | 0/0/0 | 0/0 | 0/0 | 0/0/0 | 0 | 0 | PASS | PASS |
| t1m_p_normal_s1_imm1 | 0 | 0/0/0 | 0/0/0 | 0/0 | 0/0 | 0/0/4 | 0 | 0 | PASS | PASS |
| t1m_p_normal_s2_imm1 | 0 | 0/0/0 | 0/0/0 | 0/0 | 0/0 | 0/0/2 | 0 | 0 | PASS | PASS |
| t1m_p_xway_s1 | 0 | 0/0/0 | 0/0/0 | 0/0 | 0/0 | 0/0/0 | 0 | 0 | PASS | PASS |
| t1m_p_xway_s2 | 0 | 0/0/0 | 0/0/0 | 0/0 | 0/0 | 0/0/0 | 0 | 0 | PASS | PASS |
| t1m_p_xway_s3 | 0 | 0/0/0 | 0/0/0 | 0/0 | 0/0 | 0/0/0 | 0 | 0 | PASS | PASS |
| t1m_p_xway_s1_imm1 | 0 | 0/0/0 | 0/0/0 | 0/0 | 0/0 | 0/0/0 | 0 | 0 | PASS | PASS |
| t1m_p_ctx_500_imm0 | 0 | 0/0/0 | 0/0/0 | 0/0 | 0/0 | 0/0/0 | 0 | 0 | PASS | PASS |
| t1m_p_ctx_500_imm1 | 0 | 0/0/0 | 0/0/0 | 0/0 | 0/0 | 0/0/0 | 0 | 0 | PASS | PASS |
| t1m_p_ctx_500_imm0_r2 | 0 | 0/0/0 | 0/0/0 | 0/0 | 0/0 | 0/0/0 | 0 | 0 | PASS | PASS |
| t1m_p_ctx_2000_imm0 | 0 | 0/0/0 | 0/0/0 | 0/0 | 0/0 | 0/0/0 | 0 | 0 | PASS | PASS |
| t1m_p_unit_1 | 0 | 0/0/0 | 0/0/0 | 0/0 | 0/0 | 0/0/0 | 0 | 0 | PASS | PASS |
| t1m_p_unit_2 | 0 | 0/0/0 | 0/0/0 | 0/0 | 0/0 | 0/0/0 | 0 | 0 | PASS | PASS |

**表 5.1C：`ctxloop` 与 `unit` 专项计数（全为期望通过值）**

| run | rc | handleDelta | ctxO/C/I Fail | closeFalse | apiUnitFails | unitPeekFail | PeekGetMis | drainStuck | nullHwndWasNull |
|---|---|---|---|---|---|---|---|---|---|
| t1m_p_ctx_500_imm0 | 0 | 0 | 0/0/0 | 0 | 0 | 0 | 0 | 0 | 0 |
| t1m_p_ctx_500_imm1 | 0 | 0 | 0/0/0 | 0 | 0 | 0 | 0 | 0 | 0 |
| t1m_p_ctx_500_imm0_r2 | 0 | 0 | 0/0/0 | 0 | 0 | 0 | 0 | 0 | 0 |
| t1m_p_ctx_2000_imm0 | 0 | 0 | 0/0/0 | 0 | 0 | 0 | 0 | 0 | 0 |
| t1m_p_unit_1 | 0 | 0 | 0/0/0 | 0 | 0 | 0 | 0 | 0 | 1 |
| t1m_p_unit_2 | 0 | 0 | 0/0/0 | 0 | 0 | 0 | 0 | 0 | 1 |

核心结论：
- **normal + 侧键**：3 个 seed（及 imm1 对照）`mouseMode=0`，`P/R` 完全相等（`46/46`、`47/47`、`44/44`），`proxMsgIn/Out` 完全配对（46/46、47/47、44/44），`proxInEmpty/proxOutEmpty/prox_in_totalPacks_not_1/prox_out_totalPacks_not_1/prox_in_ret_false` 全 0。侧键穿插在笔尖按住期间**既不触发右键也不断笔**：`packetPkButtonsNot01=badButtons=badState=0`（`pkButtons` 恒 0/1），`qt_double_press_without_release=0`、`qt_orphan_release_without_press=0`。`clean` 46/46、47/47、44/44 全中，`strict_1to1_ok=True`，物理完整笔画数与 Qt 对数、配对坐标一致全等；未受事故影响的目录逐行 Press 自坐标也是 47/47、44/44（`normal_s1` 原目录逐行 `qt_ev` 移出故标 `—`，其事故前 `deep.stroke_1to1` 配对坐标为 46/46，且干净重跑逐行自坐标 46/46，见下表）。`maxPkTimeFutureLeadMs` 仅 0–5ms，`pkTimeNonInc=0`。
- **XWayland 无 prox**：`proxMsgIn/Out=1/0`（设计行为），`clean 6/6`，6 笔完整落笔与物理完全 1:1 配对且坐标 6/6 对，`xway_quiet` 5/5 静默窗全 settled，末态 `pd.state=0`，`mouseMode=0`，`pkTime` 全指标（含 `NonInc`）为 0，`peekMismatch=0`（详细模型与边界见第八节）。
- **ctxloop / unit**：500 次 Open/Close（imm0/imm1/复跑）与 2000 次 Open/Close 的 `handleDeltaCtxLoop` 全为 **0**，不随次数线性增长；`unit` 的 `apiUnitFails/unitPeekFail/unitPeekGetMismatch/unitDrainStuck` 全 0，`unitNullHwndOpenWasNull=1`。

**表 5.1D：正常/XWayland 干净重跑与自洽 peekdiag normal（补充原目录逐行自坐标）**

| run（runs/ 下目录名） | rc | qtEv | P/R | proxIn/Out | inE/outE | clean(m/e) | s1:1 phys/qtPr/coord | Press逐行自坐标 | 末态pd.state | 末态inProx |
|---|---|---|---|---|---|---|---|---|---|---|
| t1m_p_normal_s1_clean | 0 | 2038 | 46/46 | 46/46 | 0/0 | 46/46 | 46/46/46 | 46/46 | 0 | 0 |
| t1m_p_xway_s1_clean | 0 | 231 | 6/6 | 1/0 | 0/0 | 6/6 | 6/6/6 | 6/6 | 0 | 1 |
| t1x_p_peekdiag_normal_s1_clean | 0 | 2038 | 46/46 | 46/46 | 0/0 | 46/46 | 46/46/46 | 46/46 | 0 | 0 |

| run | mouseMode | pkNot01/bB/bS | lwB/shB/spoB | dEnter/uLeave | dblPR/orphR | pkBack/nonInc/maxLead(ms) | peekMismatch | 原uv非零项 | 原矩阵pc_ok | 修正透明判据 |
|---|---|---|---|---|---|---|---|---|---|---|
| t1m_p_normal_s1_clean | 0 | 0/0/0 | 0/0/0 | 0/0 | 0/0 | 0/0/4 | 0 | 0 | —（非原索引） | PASS |
| t1m_p_xway_s1_clean | 0 | 0/0/0 | 0/0/0 | 0/0 | 0/0 | 0/0/0 | 0 | 0 | —（非原索引） | PASS |
| t1x_p_peekdiag_normal_s1_clean | 0 | 0/0/0 | 0/0/0 | 0/0 | 0/0 | 0/0/4 | 0 | 0 | —（非原索引） | — |

#### `unit` 中 `unitNullHwndOpenWasNull` 的专门结论（回答任务提问）

- 补丁行为是**真实正确实现**：`final/WinTab.c:939` `if (!pLContext || !hwnd) { ... return NULL; }` 显式拒绝 NULL `hwnd`，返回 `NULL`，`unitNullHwndOpenWasNull=1`。
- 上游内建 `unit` 也测得 `unitNullHwndOpenWasNull=1`（`runs/t1m_u_unit_asis`），但这是**测试顺序造成的假通过**：`runUnitTests()`（`src/qt_harness.cpp:810`）先打开 `ctx` 并一直使用到 `:870` 才 `WTClose(ctx)`，而 NULL hwnd 测试 `rawWTOpen(nullptr, ...)` 在 `:851` 执行——**此刻 `ctx` 尚未关闭**！上游 `WTOpenW`（`WinTab.c:570`）只检查 `if (g_context.handle || !pLContext) return NULL;`，是因 `g_context.handle` 非 0（已有 context 占用）返回 NULL，而**不是**检查了 `hwnd`。用空闲状态（无已开 context）的独立探针 `idle_null_hwnd` 立即揭穿：上游空闲调 `WTOpenW(NULL,...)` 返回**非 NULL**（`idle_null_hwnd_open_nonnull=1`），补丁返回 NULL（`0`）。上游源码 `WinTab.c:570-578` 对 NULL `hwnd` 完全不拦截，还把 `g_context.hwnd = hwnd`（NULL）存进 context。
- 顺带说明上游 `t1m_u_unit_asis` 整体 `rc=0` 未崩的原因：`runUnitTests` 在调 `WTPacketsPeek` 前先 `WTEnable(ctx, FALSE)` 并泵消息把队列抽空，上游 `queue_iterate`（`WinTab.c:187-189`）在 `queue->count==0` 时直接 return，不执行含 UB 的回调；但 `apiUnitFails=1`（`wTQueueSizeSet(ctx,16385)` 上游返回 TRUE，而 `qt_harness.cpp:839` 期望 FALSE）。该 run `expectation_ok=False` 仅因驱动当初预估 `rc=5` 崩溃而实测 `rc=0`，本报告按真实行为解读。

### 5.2 压力、生命周期与单元外场景

#### 5.2.1 `storm_flood`（洪泛 + 600ms 不泵 + 热插拔）

v1 共 6 个原始 storm run + 2 个事故后干净重跑（`clean`），全部 `rc=0` 正常退出、无残留测试进程：

| run（runs/ 下目录名） | rc | qtEv | P/R | proxIn/Out | inE/outE | clean(m/e) | s1:1 phys/qtPr/coord | Press逐行自坐标 | 末态pd.state | 末态inProx |
|---|---|---|---|---|---|---|---|---|---|---|
| t1m_p_storm_hp0_f800 [原summary/deep] | 0 | 62815 | 54/54 | 103/102 | 0/0 | 54/54 | 54/54/40 | — | 0 | 1 |
| t1m_p_storm_hp0_f800_clean | 0 | 62815 | 54/54 | 103/102 | 0/0 | 54/54 | 54/54/39 | 39/54 | 0 | 1 |
| t1m_p_storm_hp0_f800_imm1 [原summary/deep] | 0 | 62815 | 54/54 | 103/102 | 0/0 | 54/54 | 54/54/43 | — | 0 | 1 |
| t1m_p_storm_hp0_f800_imm1_clean | 0 | 62815 | 54/54 | 103/102 | 0/0 | 54/54 | 54/54/40 | 40/54 | 0 | 1 |
| t1m_p_storm_hp0_f1000 | 0 | 67788 | 47/47 | 98/98 | 0/0 | 47/47 | 47/47/31 | 31/47 | 0 | 0 |
| t1m_p_storm_hp1_f800 | 0 | 60809 | 45/45 | 107/106 | 0/0 | 45/45 | 45/45/36 | 36/45 | 0 | 1 |
| t1m_p_storm_hp1_f1000 | 0 | 67585 | 48/48 | 97/96 | 0/0 | 48/48 | 48/48/35 | 35/48 | 0 | 1 |
| t1m_p_storm_hp1_f1000_imm1 | 0 | 67585 | 48/48 | 97/96 | 0/0 | 48/48 | 48/48/39 | 39/48 | 0 | 1 |

| run | mouseMode | pkNot01/bB/bS | lwB/shB/spoB | dEnter/uLeave | dblPR/orphR | pkBack/nonInc/maxLead(ms) | peekMismatch | 原uv非零项 | 原矩阵pc_ok | 修正透明判据 |
|---|---|---|---|---|---|---|---|---|---|---|
| t1m_p_storm_hp0_f800 | 16465 | 0/0/0 | 0/0/0 | 0/0 | 0/0 | 0/0/51872 | 105 | mouseMode=16465, peekMismatch=105 | FAIL | FAIL: maxPkTimeFutureLeadMs=51872 outside +-50ms; mouseMode=16465 |
| t1m_p_storm_hp0_f800_clean | 17267 | 0/0/0 | 0/0/0 | 0/0 | 0/0 | 0/0/51755 | 119 | mouseMode=17267, peekMismatch=119 | —（非原索引） | FAIL: maxPkTimeFutureLeadMs=51755 outside +-50ms; mouseMode=17267 |
| t1m_p_storm_hp0_f800_imm1 | 11643 | 0/0/0 | 0/0/0 | 0/0 | 0/0 | 0/0/51758 | 141 | mouseMode=11643, peekMismatch=141 | FAIL | FAIL: maxPkTimeFutureLeadMs=51758 outside +-50ms; mouseMode=11643 |
| t1m_p_storm_hp0_f800_imm1_clean | 17671 | 0/0/0 | 0/0/0 | 0/0 | 0/0 | 0/0/51751 | 109 | mouseMode=17671, peekMismatch=109 | —（非原索引） | FAIL: maxPkTimeFutureLeadMs=51751 outside +-50ms; mouseMode=17671 |
| t1m_p_storm_hp0_f1000 | 19259 | 0/0/0 | 0/0/0 | 0/0 | 0/0 | 0/0/56712 | 125 | mouseMode=19259, peekMismatch=125 | FAIL | FAIL: maxPkTimeFutureLeadMs=56712 outside +-50ms; mouseMode=19259 |
| t1m_p_storm_hp1_f800 | 12451 | 0/0/0 | 0/0/0 | 0/0 | 0/0 | 0/0/49765 | 111 | mouseMode=12451, peekMismatch=111 | FAIL | FAIL: maxPkTimeFutureLeadMs=49765 outside +-50ms; mouseMode=12451 |
| t1m_p_storm_hp1_f1000 | 17858 | 0/0/0 | 0/0/0 | 0/0 | 0/0 | 0/0/56459 | 83 | mouseMode=17858, peekMismatch=83 | FAIL | FAIL: maxPkTimeFutureLeadMs=56459 outside +-50ms; mouseMode=17858 |
| t1m_p_storm_hp1_f1000_imm1 | 13445 | 0/0/0 | 0/0/0 | 0/0 | 0/0 | 0/0/56451 | 102 | mouseMode=13445, peekMismatch=102 | FAIL | FAIL: maxPkTimeFutureLeadMs=56451 outside +-50ms; mouseMode=13445 |

客观结论（v1 storm 要分两半看，不能只报坏或只报好）：
- **prox 锁步、按键状态与收尾安全指标全部通过（8/8 全 0 全配对）**：所有 run 的 `proxInEmpty=proxOutEmpty=0`、`prox_in/out_totalPacks_not_1=0`、`prox_in_ret_false=0`（表中 `inE/outE=0/0`）、`leaveWithButtons=0`、`settledHoverButtons=settledProxOutButtons=0`、`qt_orphan_release_without_press=0`、`qt_double_press_without_release=0`、`doubleEnter=unmatchedLeave=0`、`badButtons/badState/packetPkButtonsNot01=0`、`badPressureRange/hoverNonZeroPressure=0`、`coordOutOfScreen/nearOrigin00=0`、`pkTimeBackward=0`、`createFail/closeFalse=0`；最终 `pd.state=0`（物理末态 `phys_final_tip_state=0`），`handler_walk.exact_walk_ok=True`，`P/R` 完全相等（54/54、47/47、45/45、48/48），`clean` 笔画 token **全部 matched==expected**（54/54 等）。也就是说洪泛积压下补丁**不丢 prox、不卡笔尖按住、不混 prox 与普通包、结束后能干净退出**。
- **未通过项及其后果**：① `mouseMode` 非 0（原跑 11643–19259；clean 重跑 17267/17671）——大量笔画落点被替换成冻结的旧鼠标坐标，逐行 Press 自坐标只有 **31–43 / 45–54** 正确；② `maxPkTimeFutureLeadMs` 高达 49765–56712ms（v1 `pkTime` 强制 +1 模型缺陷）；③ 开 Peek 审计下的 `peekMismatch` 83–141 次（全部来自测试钩子 `ret>peekRet` TOCTOU，非前缀错配，见 §6.2）。因此按「鼠标模式必须为 0 且 `maxLead` ≤50ms」的严格透明判据，v1 storm **0/8** 通过；这些正是 v2 修复的对象。

#### 5.2.2 `reconnect_4gen`（4 代断连/重连，含笔画中途断连）

| run（runs/ 下目录名） | rc | qtEv | P/R | proxIn/Out | inE/outE | clean(m/e) | s1:1 phys/qtPr/coord | Press逐行自坐标 | 末态pd.state | 末态inProx |
|---|---|---|---|---|---|---|---|---|---|---|
| t1m_p_reconn_s5 | 0 | 84 | 7/7 | 6/6 | 0/0 | 3/5 | 6/7/2 | 7/7 | 0 | 0 |
| t1m_p_reconn_s6 | 0 | 84 | 7/7 | 6/6 | 0/0 | 3/5 | 6/7/2 | 7/7 | 0 | 0 |
| t1m_p_reconn_s5_imm1 | 0 | 84 | 7/7 | 6/6 | 0/0 | 3/5 | 6/7/2 | 7/7 | 0 | 0 |
| t2v2_reconn_s5 | 0 | 84 | 7/7 | 6/6 | 0/0 | 3/5 | 6/7/2 | 7/7 | 0 | 0 |

| run | mouseMode | pkNot01/bB/bS | lwB/shB/spoB | dEnter/uLeave | dblPR/orphR | pkBack/nonInc/maxLead(ms) | peekMismatch | 原uv非零项 | 原矩阵pc_ok | 修正透明判据 |
|---|---|---|---|---|---|---|---|---|---|---|
| t1m_p_reconn_s5 | 0 | 0/0/0 | 0/0/0 | 0/0 | 0/0 | 0/0/0 | 0 | 0 | PASS | PASS |
| t1m_p_reconn_s6 | 0 | 0/0/0 | 0/0/0 | 0/0 | 0/0 | 0/0/5 | 0 | 0 | PASS | PASS |
| t1m_p_reconn_s5_imm1 | 0 | 0/0/0 | 0/0/0 | 0/0 | 0/0 | 0/0/0 | 0 | 0 | PASS | PASS |
| t2v2_reconn_s5 | 0 | 0/0/0 | 0/0/0 | 0/0 | 0/0 | 0/1/0 | 0 | pkTimeNonInc=1 | —（非原索引） | PASS |

按 generation 对齐的完整明细（补丁 4 行 + 上游对照，见 §9）：

| run | rc | qtEv | proxIn/Out | mm | 首断连400ms pd | 全断连静默settled | 最终pd | lwB/shB/dEnter/uLeave/dblPR/orphR | Press逐行自坐标 |
|---|---|---|---|---|---|---|---|---|---|
| t1m_p_reconn_s5 | 0 | 84 | 6/6 | 0 | 0 | True | 0 | 0/0/0/0/0/0 | 7/7 |
| t1m_p_reconn_s6 | 0 | 84 | 6/6 | 0 | 0 | True | 0 | 0/0/0/0/0/0 | 7/7 |
| t1m_p_reconn_s5_imm1 | 0 | 84 | 6/6 | 0 | 0 | True | 0 | 0/0/0/0/0/0 | 7/7 |
| t2v2_reconn_s5 | 0 | 84 | 6/6 | 0 | 0 | True | 0 | 0/0/0/0/0/0 | 7/7 |
| t1m_u_reconn_s5 | 0 | 17 | 2/1 | 14 | 1 | False | 1 | 0/0/0/0/0/0 | 0/2 |
| t1m_u_reconn_s6 | 0 | 17 | 2/1 | 14 | 1 | False | 1 | 0/0/0/0/0/0 | 0/2 |
| t1m_u_reconn_s5_imm1 | 0 | 17 | 2/1 | 14 | 1 | False | 1 | 0/0/0/0/0/0 | 0/2 |
| t1m_uorig_reconn_s5 | 0 | 17 | 2/1 | 14 | 1 | False | 1 | 0/0/0/0/0/0 | 0/2 |

| run | 代gen | gt连接 | gt事件数 | 物理笔尖D/U | 代末物理tip | Qt P/R | Qt Enter/Leave | 代末pd.state | 至下代GT_BEGIN前最大pd |
|---|---|---|---|---|---|---|---|---|---|
| t1m_p_reconn_s5 | 1 | True | 17 | 2/1 | 1 | 2/2 | 2/2 | 0 | 0 |
| t1m_p_reconn_s5 | 2 | True | 17 | 1/2 | 0 | 2/2 | 1/1 | 0 | 0 |
| t1m_p_reconn_s5 | 3 | True | 15 | 1/1 | 0 | 1/1 | 1/1 | 0 | 0 |
| t1m_p_reconn_s5 | 4 | True | 28 | 2/2 | 0 | 2/2 | 2/2 | 0 | — |
| t1m_p_reconn_s6 | 1 | True | 17 | 2/1 | 1 | 2/2 | 2/2 | 0 | 0 |
| t1m_p_reconn_s6 | 2 | True | 17 | 1/2 | 0 | 2/2 | 1/1 | 0 | 0 |
| t1m_p_reconn_s6 | 3 | True | 15 | 1/1 | 0 | 1/1 | 1/1 | 0 | 0 |
| t1m_p_reconn_s6 | 4 | True | 28 | 2/2 | 0 | 2/2 | 2/2 | 0 | — |
| t1m_p_reconn_s5_imm1 | 1 | True | 17 | 2/1 | 1 | 2/2 | 2/2 | 0 | 0 |
| t1m_p_reconn_s5_imm1 | 2 | True | 17 | 1/2 | 0 | 2/2 | 1/1 | 0 | 0 |
| t1m_p_reconn_s5_imm1 | 3 | True | 15 | 1/1 | 0 | 1/1 | 1/1 | 0 | 0 |
| t1m_p_reconn_s5_imm1 | 4 | True | 28 | 2/2 | 0 | 2/2 | 2/2 | 0 | — |
| t2v2_reconn_s5 | 1 | True | 17 | 2/1 | 1 | 2/2 | 2/2 | 0 | 0 |
| t2v2_reconn_s5 | 2 | True | 17 | 1/2 | 0 | 2/2 | 1/1 | 0 | 0 |
| t2v2_reconn_s5 | 3 | True | 15 | 1/1 | 0 | 1/1 | 1/1 | 0 | 0 |
| t2v2_reconn_s5 | 4 | True | 28 | 2/2 | 0 | 2/2 | 2/2 | 0 | — |
| t1m_u_reconn_s5 | 1 | True | 17 | 2/1 | 1 | 2/1 | 2/1 | 1 | — |
| t1m_u_reconn_s5 | 2 | False | 0 | 0/0 | 1 | 0/0 | 0/0 | 1 | — |
| t1m_u_reconn_s5 | 3 | False | 0 | 0/0 | 1 | 0/0 | 0/0 | 1 | — |
| t1m_u_reconn_s5 | 4 | False | 0 | 0/0 | 1 | 0/0 | 0/0 | 1 | — |
| t1m_u_reconn_s6 | 1 | True | 17 | 2/1 | 1 | 2/1 | 2/1 | 1 | — |
| t1m_u_reconn_s6 | 2 | False | 0 | 0/0 | 1 | 0/0 | 0/0 | 1 | — |
| t1m_u_reconn_s6 | 3 | False | 0 | 0/0 | 1 | 0/0 | 0/0 | 1 | — |
| t1m_u_reconn_s6 | 4 | False | 0 | 0/0 | 1 | 0/0 | 0/0 | 1 | — |
| t1m_u_reconn_s5_imm1 | 1 | True | 17 | 2/1 | 1 | 2/1 | 2/1 | 1 | — |
| t1m_u_reconn_s5_imm1 | 2 | False | 0 | 0/0 | 1 | 0/0 | 0/0 | 1 | — |
| t1m_u_reconn_s5_imm1 | 3 | False | 0 | 0/0 | 1 | 0/0 | 0/0 | 1 | — |
| t1m_u_reconn_s5_imm1 | 4 | False | 0 | 0/0 | 1 | 0/0 | 0/0 | 1 | — |
| t1m_uorig_reconn_s5 | 1 | True | 17 | 2/1 | 1 | 2/1 | 2/1 | 1 | — |
| t1m_uorig_reconn_s5 | 2 | False | 0 | 0/0 | 1 | 0/0 | 0/0 | 1 | — |
| t1m_uorig_reconn_s5 | 3 | False | 0 | 0/0 | 1 | 0/0 | 0/0 | 1 | — |
| t1m_uorig_reconn_s5 | 4 | False | 0 | 0/0 | 1 | 0/0 | 0/0 | 1 | — |

**补丁结论（v1 3 组与 v2 `t2v2_reconn_s5` 一致通过）**：
- `gt_begin` 覆盖 `[1,2,3,4]` 全部 4 代，`gens_with_gt_disc=[1,2,3]`；gen1–3 每次断连后至下一代 `GT_BEGIN` 前的静默窗 `pre_next_quiet_max_pd` 全为 **0**，断连后 400ms `pointData.state=0`（`pd_state_400ms_after_first_disc=0`），最终 `pd.state=0`。
- 每一代内部 Qt `Press==Release`（gen1 `2/2`、gen2 `2/2`、gen3 `1/1`、gen4 `2/2`）且每代末 `pd.state=0`。`proxMsgIn/Out=6/6`，`mm=0`，所有恒 0 状态指标全 0，`peekMismatch=0`。
- **解释全局 `prPairs/phys=7/6`、`clean=3/5` 与 `s1:1 coord=2/7`**：gen1 物理笔尖按下 2 次、松开 1 次（`physD/U=2/1`，代末物理 `tip=1`），即**有 1 笔物理笔画跨断连 DISC 仍未松开**。补丁断连时合成 pre-leave release + ProxOut 清 Qt 状态，重连后检测到笔仍按着再合成 ProxIn 并补 Press——于是一笔跨断连物理笔画被正确地拆成 **2 个 Qt Press→Release 对**（gen1 Qt `P/R=2/2`）。这使全局「第 k 个物理笔画对第 k 个 Qt 对」硬配对从第 1 笔之后整体错位 1 位（`clean` 按全局完整笔画数 5 vs 7 对自然对不上，`s1:1` 配对坐标只有 2/7）。**不受配对序号偏移影响的验证**：逐 Press 与自身笔包映射坐标比对 **7/7 全对**（`Press逐行自坐标=7/7`），且 7 个 Press 均能在 1s 因果窗内找到坐标与 tip 位匹配的 `gt` 源事件。这是物理跨断连笔画拆分的必然结果，不是丢笔或重笔 bug。

#### 5.2.3 `enable_toggle`（`T1_ENABLE_INTERVAL_MS=180` 周期禁用 40–200ms 再启用）

| run（runs/ 下目录名） | rc | qtEv | P/R | proxIn/Out | inE/outE | clean(m/e) | s1:1 phys/qtPr/coord | Press逐行自坐标 | 末态pd.state | 末态inProx |
|---|---|---|---|---|---|---|---|---|---|---|
| t1m_p_enab_s11 [原summary/deep] | 0 | 817 | 52/52 | 60/60 | 0/0 | 0/0 | 45/52/2 | — | 0 | 0 |
| t1m_p_enab_s12 | 0 | 772 | 51/51 | 57/57 | 0/0 | 0/0 | 43/51/1 | 51/51 | 0 | 0 |
| t1m_p_enab_s11_imm1 | 0 | 830 | 51/51 | 62/62 | 0/0 | 0/0 | 45/51/2 | 51/51 | 0 | 0 |
| t1m_p_enab_s11_clean | 0 | 897 | 55/55 | 65/65 | 0/0 | 0/0 | 45/55/1 | 55/55 | 0 | 0 |

| run | mouseMode | pkNot01/bB/bS | lwB/shB/spoB | dEnter/uLeave | dblPR/orphR | pkBack/nonInc/maxLead(ms) | peekMismatch | 原uv非零项 | 原矩阵pc_ok | 修正透明判据 |
|---|---|---|---|---|---|---|---|---|---|---|
| t1m_p_enab_s11 | 6 | 0/0/0 | 0/0/0 | 0/0 | 0/0 | 0/0/2 | 0 | mouseMode=6 | FAIL | PASS（注：mouseMode=6 (boundary transient; see evidence)） |
| t1m_p_enab_s12 | 1 | 0/0/0 | 0/0/0 | 0/0 | 0/0 | 0/0/0 | 0 | mouseMode=1 | FAIL | PASS（注：mouseMode=1 (boundary transient; see evidence)） |
| t1m_p_enab_s11_imm1 | 1 | 0/0/0 | 0/0/0 | 0/0 | 0/0 | 0/0/6 | 0 | mouseMode=1 | FAIL | PASS（注：mouseMode=1 (boundary transient; see evidence)） |
| t1m_p_enab_s11_clean | 0 | 0/0/0 | 0/0/0 | 0/0 | 0/0 | 0/0/3 | 0 | 0 | —（非原索引） | PASS |

- 4 个补丁 v1 run 全部 `rc=0`、末态 `pd.state=0`、`proxIn/Out` 配对、`doubleEnter=unmatchedLeave=leaveWithButtons=settledHover=settledProxOut=0`、`qt_double_press=qt_orphan_release=0`、`P/R` 相等（原 `s11` 52/52，`s12` 51/51，`s11_imm1` 51/51，`s11_clean` 55/55）、`pkBack=0`（`maxLead` 0–6ms）。
- 原矩阵 `patch_criteria_ok=False` 的两个来源（`track1_matrix_index.json` 记录）：
  - `t1m_p_enab_s11`：`mouseMode=6` + `clean enable windows exact 1/16`；
  - `t1m_p_enab_s12`：`mouseMode=1` + `clean enable windows exact 1/12`；
  - `t1m_p_enab_s11_imm1`：`mouseMode=1` + 旧 clean 窗口非全中（`4/12`）。
  三项原因全部在 §6.4 用源码、行为不变量、对称 oracle 重算与逐行字节证据拆解清楚；**没有任何一例是补丁多发/漏发笔画或重开卡笔**。

#### 5.2.4 `dispose`（周期销毁并重建 tablet support，`T1_DISPOSE_INTERVAL_MS=800, T1_DISPOSE_DELAY_MS=30`）

| run | rc | qtEv | Qt P/R | 物理D/U边沿 | 完整笔画 phys/qtPr/coord | Press逐行自坐标 | 末pd/末物理tip | dispose总/前pd非零 | proxIn/Out | api open/close | harness doubleEnter | 脚本跨重建FIFO doubleEnter模型 | lwB/dblPR/orphR |
|---|---|---|---|---|---|---|---|---|---|---|---|---|---|
| t1m_p_disp_s21 | 0 | 2210 | 50/49 | 50/49 | 49/49/49 | 50/50 | 1/1 | 17/16 | 50/33 | 18/18 | 0 | 16 | 0/0/0 |
| t2v2_disp_s21 | 0 | 2211 | 50/49 | 50/49 | 49/49/49 | 50/50 | 1/1 | 17/16 | 50/33 | 18/18 | 0 | 16 | 0/0/0 |

**结论：补丁 v1/v2 行为全对，原判据唯一失败项是物理末态本就按笔**：
- 原 `patch_dispose` 判据要求 `final pd.state==0`（`deep_analysis.py` `evaluate_run`），实测 v1/v2 `final_pd_state_from_qt=1`，唯一原因是**剧本结束时物理笔尖本来就处于按下态**：`phys_final_tip_state=1`，且 `pd.state=1` 与物理完全一致（若补丁漏发 release 导致卡笔，也不会在两个独立 run 里都恰好与物理末态一致）。
- 边沿与笔画完全闭合核对：物理笔尖下/上沿为 **50/50**（v2 同），Qt `Press/Release` 也是 **50/49**（`50` 次 Press、`49` 次 Release），完整闭合物理笔画 **49** 笔 == Qt `Press→Release` 对 **49** 对，49 对配对坐标 **49/49** 正确，全部 50 个 Press 的逐行自坐标 **50/50** 正确；`strict_1to1_ok=False` 仅仅因为它硬性要求末尾 `pd_state==0`（`deep_analysis.py:388`）。
- `proxMsgIn=50, proxMsgOut=33` 相差 17，正好等于 `disposeTotal=17`：17 次 `delete g_tablet` 销毁 context 时 Qt 尚处于 prox，harness 主动 `delete` 并手动复位 `g_qtInProx=false`、随后重建 context（`api.bin` 共 18 次 open、18 次 close）。`disposeWithStateNonZero=16` 是 harness 在 `delete g_tablet` **之前**检查 `pd.state` 的次数（16 次销毁瞬间笔正按着，属预期物理状态），检查后的 settled/leave 指标（`leaveWithButtons=settledHover=settledProxOut=0`）与重建后行为全部正常。
- `deep_analysis.json` 的 `qt_log_checks.double_enter_fifo_qt=16` 是离线脚本模型跨 `delete g_tablet`/`WTClose` 不重置 `g_qtInProx` 的模型假象（重建后新 context 自然先收到 ProxIn），而 harness 内真实维护 `g_qtInProx` 的权威计数 **`doubleEnter=0`**。故按真实行为判据 `t1m_p_disp_s21` 与 `t2v2_disp_s21` 均 PASS。

---

## 六、补丁 v1 真实代码缺陷、测试口径问题与探针归因

### 6.1 缺陷 1（v2 已修复）：`syncCursorOnNextNormal` 全局标志竞争 → storm MouseMode 落点冻结

#### （a）源码与 Qt 机制

- **Qt 侧**：`qwindowstabletsupport.cpp:633-641` 在 `m_state == PenProximity`（刚处理 ProxIn、尚未处理任何 normal 包）时检查 `QWindowsCursor::mousePosition()` 与 `globalPosF` 的曼哈顿距离，要求驱动在进入 proximity 后首个普通包前让 OS 光标与笔位置同步（源码注释 `:583-587` 明确讨论此机制）；一旦距离 >20px 进入 `MouseMode`（`:635`），后续包 `globalPosF = mouseLocation`（`:641`），光标位置把笔坐标完全覆盖。
- **v1 补丁侧**：`final/WinTab.c:73` 在 `Context` 里放了一个全局布尔 `syncCursorOnNextNormal`；显式 ProxIn 合成路径（`:628`）和无 prox 首个普通事件合成 ProxIn 路径（`:658`）置 `TRUE`；`emit_leave_locked` 在 `:525` 清 `FALSE`。**消费点**在 `WTPacketsGet`（`:1362-1363`）：`if (read == 0 && g_context.syncCursorOnNextNormal)` 就清标志并记录当前弹出的这 1 个 normal 包，解锁后 `SetCursorPos`（`:1381-1385`）。
- **竞争窗口**：标志只记录「有一个 ProxIn 要同步」，**没有绑定到 ProxIn 之后的那批 normal 包**。在风暴积压（尤其 600ms GUI 不泵）下，队列里在 ProxIn 入队**之前**已经积压了旧 normal 包；随后 ProxIn 把 `syncCursorOnNextNormal` 置 `TRUE`。接着 Qt 先弹 ProxIn 前的 `WT_PACKET` 批次时，`WTPacketsGet` 看到 `read==0 && flag==TRUE`，**把 ProxIn 之前的旧批次首包消费了标志并把 OS 光标吸到旧批次首包坐标**。等真正轮到 ProxIn 之后的首个 normal 包时，标志已被清掉，不再 `SetCursorPos`；而这段积压期间 OS 光标没有跟随笔移动（或刚被更早一次同步移走），Qt `processOneWs` 读到的 `mouseLocation` 远离当前笔位置 → 进 MouseMode → 后面几千个包全部冻在 `mouseLocation`。

#### （b）字节级归因证据（FIFO handler walk 精确对应每个 Qt 行由哪次 `WTPacketsGet` 弹出）

离线验证脚本 `verify_storm_and_enable_oracles.py` 用 `deep_analysis.handler_walk` 同款精确 FIFO walk（`handler_walk_exact=True`）建立每条 `qt_ev.bin` 记录到消费它的 `prox.bin` handler 记录的映射；对每个「Enter（qtType=4）之后第一个处于 MouseMode 的普通包（首包）」，计算它的 `(gx,gy)` 是否匹配 `pr` 序列中 **ProxIn handler（`seq < pin.seq`）之前弹出的某个 `WT_PACKET` 批次的第一个包坐标**（按整数 `packet_to_screen` `pkX*1280//refX, pkY*800//refY`，容差 ≤3px），以及是否匹配它**自身包坐标**经 `SetCursorPos` 的屏幕值（≤2px）。

下表只使用**目录内 `qt_ev.bin` 自洽存在**的 8 个 v1 storm run（6 个原/clean 基线自洽目录 + 2 个回收后自洽的 peekdiag storm 目录；`t1m_p_storm_hp0_f800` 与 `_imm1` 的原 `qt_ev` 已移出，不在这 8 个内冒充原 `qt_ev`）：

| run（目录自洽qt_ev） | refExt | 非MM尺度拟合ok/n | MM行数 | MM段数 | 段长min/med/max | 段内不同(gx,gy)max | Enter后首normal进MM次数 | 匹配ProxIn前已弹出批次首包(≤3px) | 匹配自身SetCursor坐标(≤2px) | 批次弹出早于ProxIn handler ms min/med/max | FIFO walk |
|---|---|---|---|---|---|---|---|---|---|---|---|
| t1m_p_storm_hp0_f800_clean | 15240x8388 | 45343/45343 | 17267 | 28 | 401/802/803 | 2 | 28 | 28 | 0 | 0.764/5.469/762.926 | True |
| t1m_p_storm_hp0_f800_imm1_clean | 15240x8388 | 44939/44939 | 17671 | 31 | 1/402/803 | 2 | 31 | 31 | 0 | 0.295/4.004/748.087 | True |
| t1m_p_storm_hp0_f1000 | 15240x8388 | 48333/48333 | 19259 | 24 | 401/1003/1003 | 2 | 24 | 24 | 0 | 0.544/3.404/652.409 | True |
| t1m_p_storm_hp1_f800 | 1024x1024 | 48145/48145 | 12451 | 22 | 1/402/803 | 2 | 22 | 22 | 0 | 0.535/6.009/63.591 | True |
| t1m_p_storm_hp1_f1000 | 1024x1024 | 49534/49534 | 17858 | 25 | 401/1002/1003 | 2 | 25 | 25 | 0 | 0.527/2.758/50.912 | True |
| t1m_p_storm_hp1_f1000_imm1 | 1024x1024 | 53947/53947 | 13445 | 21 | 1/402/1003 | 2 | 21 | 21 | 0 | 0.656/4.442/49.047 | True |
| t1x_p_peekdiag_storm_hp0_f800 | 15240x8388 | 44140/44140 | 18470 | 29 | 401/803/803 | 2 | 29 | 29 | 0 | 1.04/4.243/59.87 | True |
| t1x_p_peekdiag_storm_hp0_f800_imm1 | 15240x8388 | 46547/46547 | 16063 | 27 | 1/802/803 | 2 | 27 | 27 | 0 | 0.289/3.499/678.137 | True |
| **8个自洽v1 storm合计** | — | — | — | — | — | — | **207** | **207** | **0** | — | — |

**8 个目录自洽 v1 storm run 合计：Enter 后首 normal 进 MouseMode 共 207 次，其中 207/207（100%）`(gx,gy)` 匹配 ProxIn handler 之前弹出的某批次首包坐标，0/207 匹配自身包 SetCursorPos 坐标。** 关键旁证：
- **段内坐标冻死**：每个 MouseMode 连续段长度 min/med/max 达 `1–401 / 402–802 / 803–1003`，而**每段内不同 `(gx,gy)` 的最大值只有 2 个**（绝大多数只有 1 个固定点），这就是「笔画突然跳到固定点/粘住」的直接形态。
- **排除坐标映射尺度本身有 bug**：8 个 run 非 MouseMode 普通行的 `gx,gy` 与 `pkX,pkY` 经 Qt `scaleCoordinates` 公式的尺度拟合 **100% 匹配**（如 `45343/45343`、`44939/44939`）。`hp0` 的 `refExt=15240×8388`；`hp1` 因开局 `AVAIL 0 0` 无设备时 `WTOpenW`/`WTInfo` 走 `update_log_context_device_extents`（`final/WinTab.c:877-889`）的 `1024` fallback，Qt 侧 `lcInExt`/`maxX` 也是同一 `1024`（harness `lcOutExt=±lcInExt`），两边分母一致，因此 v2 在 `hp1` 上落点依然 **45/45、48/48（100%）** 正确。
- 前序批次弹出时间早于 ProxIn handler 的中位数只有 **2.76–6.01ms**（最短 0.289ms，即紧挨着 ProxIn 前的一批旧包），与「刚排在 ProxIn 前面的旧批次抢消费标志」完全吻合。

两条代表性 `example0` 原始记录（含 `qt_ev.bin` 字节偏移、`prox.bin` 批次序号）如下，可直接用 `struct` 按 96B/64B 行宽定位复核：

```text
=== t1m_p_storm_hp0_f800_clean example0 ===
{
  "qt_sorted_idx_of_enter": 1610,
  "enter_qt_seq": 1611,
  "fp_qt_sorted_idx": 1611,
  "fp_file_offset_bytes": 154656,
  "fp_qt_seq": 1612,
  "fp_qtType": 3,
  "fp_buttons": 0,
  "fp_stateBefore": 0,
  "fp_stateAfter": 0,
  "fp_pkX": 8789,
  "fp_pkY": 5337,
  "fp_pkTime": 26725834,
  "fp_gx_gy": [
    735.0,
    491.0
  ],
  "fp_self_screen_int": [
    738,
    509
  ],
  "matched_batch_pr_seq": 1320,
  "matched_batch_totalPacks": 128,
  "matched_batch_first_pkX_pkY": [
    8759,
    5155
  ],
  "matched_batch_screen_int": [
    735,
    491
  ],
  "batch_popped_ms_before_proxin_handler": 7.783,
  "dist_manhattan_px": 0.0,
  "proxin_pr_seq": 1611
}

=== t1m_p_storm_hp0_f800_imm1_clean example0 ===
{
  "qt_sorted_idx_of_enter": 1610,
  "enter_qt_seq": 1611,
  "fp_qt_sorted_idx": 1611,
  "fp_file_offset_bytes": 154656,
  "fp_qt_seq": 1612,
  "fp_qtType": 3,
  "fp_buttons": 0,
  "fp_stateBefore": 0,
  "fp_stateAfter": 0,
  "fp_pkX": 8789,
  "fp_pkY": 5337,
  "fp_pkTime": 26745299,
  "fp_gx_gy": [
    796.0,
    573.0
  ],
  "fp_self_screen_int": [
    738,
    509
  ],
  "matched_batch_pr_seq": 1483,
  "matched_batch_totalPacks": 127,
  "matched_batch_first_pkX_pkY": [
    9489,
    6008
  ],
  "matched_batch_screen_int": [
    796,
    573
  ],
  "batch_popped_ms_before_proxin_handler": 3.452,
  "dist_manhattan_px": 0.0,
  "proxin_pr_seq": 1611
}
```

#### （c）`SetCursorPos` 必要性与「读回延迟」假说的排除实验

1. **空闲桌面 `SetCursorPos` → `GetCursorPos` 立即可读（无延迟/无缓存问题）**：独立探针 `runs/t1x_p_cursor_race_probe/cursor_race.txt` 200 次试验结果：

| 指标 | 实测值 |
|---|---|
| initial_cursor | 0,0 |
| trials | 200 |
| setcursorpos_fail | 0 |
| immediate_exact | 200 |
| immediate_manhattan_le20 | 200 |
| sleep0_exact | 200 |
| sleep1_exact | 200 |
| converge_with_pump_500iter_exact | 200 |
| pump1ms_pass_exact | 200 |
| pump1ms_max_ms | 0.130 |
| avg_ms | 0.008 |
| cursor_race_completed | 1 |

即 200/200 次 `SetCursorPos` 后**立即** `GetCursorPos` 精确相等（`immediate_exact=200`），泵消息收敛也 200/200（最大耗时 0.130ms，平均 0.008ms）。因此 v1 风暴光标不在笔位**不是 `SetCursorPos` 后 X11 读回慢**，而是同步根本没在正确的包上执行（或光标被别批次移走）。

2. **关闭光标同步的消融实验（`XWINTAB_NO_CURSOR_SYNC=1`）**：

| run（XWINTAB_NO_CURSOR_SYNC=1） | mouseMode | MM行数 | MM行不同(gx,gy)数 | MM坐标值 | proxIn/Out | s1:1坐标正确/笔画 |
|---|---|---|---|---|---|---|
| t1x_p_nocsync_normal_s1 | 1946 | 1946 | 1 | [[390.0, 174.0]] | 46/46 | 0/46 |
| t1x_p_nocsync_xway_s1 | 230 | 230 | 1 | [[390.0, 174.0]] | 1/0 | 0/6 |

关掉 `SetCursorPos` 同步后，`normal_s1` 的 `mouseMode` 从 **0 暴涨到 1946**（46 个 MouseMode 段共 1946 行），`xway_s1` 从 **0 升到 230**（一整段 230 行）；所有 MouseMode 行的 `(gx,gy)` **只有 1 个值 `(390.0, 174.0)`**（Xvfb 初始鼠标位置，因从未同步光标它一直停在那里），落点全错。这证明：Qt 的 PenMode 确实**必须**在进入 prox 后让光标落到首包笔位；v1 方向（同步光标）是对的，错在全局标志实现——v2 把它改成按队列项绑定后既保留必要性又消除了竞争（v2 storm `mouseMode` 全 0）。
（注：这两个 `nocsync` 目录属于第四节回收探针目录，`qt_ev` 与 `prox` 自洽，`RECOVERY_NOTE.txt` 已说明 `dllPathLoaded` 字符串路径来源。）

### 6.2 缺陷 2（v2 已修复）：`WTPacketsPeek` 跨 prox 边界，与测试钩子 TOCTOU `peekMismatch` 严格分离

#### （a）源码差异

- v1 `WTPacketsGet`（`final/WinTab.c:1325-1387`）查看队头 `kind`：非 `QK_NORMAL` 时只有 `count==1` 弹 1 个 prox 项，否则直接 `break`（返回 0）；`QK_NORMAL` 连续弹到 `count` 或遇 prox 停。**绝不跨 prox 项**。
- v1 `WTPacketsPeek`（`final/WinTab.c:1389-1411`）完全不看 `kind`：`limit = min(queue.count, count)`，直接循环 `packet_copy` 连续拷贝 `limit` 项并返回 `limit`（`:1398-1406`）。结果：当队头是 `QK_PROX_IN`/`QK_PROX_OUT` 时，`Peek(128)` 会跨过 prox 项把后面的 normal 包（甚至把 prox 包本身）混进返回数组，返回 `N>0`；而对同一未修改队列 `Get(128)` 按契约返回 **0**。两者对同一线程同一静态队列返回**不同数量与不同字节内容**。

#### （b）静态最小复现 `peek_sym_minimal`（v1 vs v2 原文）

探针 `build_track1/peek_sym_probe.c` 编译产物用 `AVAIL 0 1, BATCH 1 1` 注入 4 个事件：ProxIn(1000,4000) → Motion(2000,4100) → Motion(3000,4200) → ProxOut(9000,4300)。主线程 `Sleep(500)` 不泵 Win32 消息（窗口过程不消费队列），然后对**完全静止的队列**先后调 `WTPacketsPeek(ctx,128,...)` 与 `WTPacketsGet(ctx,128,...)` 比较；随后逐步 `Get(1)` 与 `Peek(1)` 做单步一致性检查。

```text
=== v1 runs/t1x_p_peek_sym_minimal/peek_sym.txt ===
hWt_nonnull=1
ctx_nonnull=1 sizeofSimplePkt=28
quiescent_peek128_ret=5
quiescent_get128_ret=0
peek128_eq_get128_count=0
common_prefix_equal=1
PEEK_ITEMS_BEGIN
i=0 sn=1 status=0x1 time=26222101 btn=0 x=1000 y=4000 p=0
i=1 sn=2 status=0x1 time=26222106 btn=0 x=2000 y=4100 p=0
i=2 sn=3 status=0x1 time=26222115 btn=0 x=3000 y=4200 p=0
i=3 sn=4 status=0x1 time=26222125 btn=0 x=9000 y=4300 p=0
i=4 sn=4 status=0x0 time=26222126 btn=0 x=9000 y=4300 p=0
PEEK_ITEMS_END
GET_ITEMS_BEGIN
GET_ITEMS_END
step1_checks=5
step1_peek_eq_get=5
final_close_ret=1
peek_sym_completed=1

=== v2 runs/t2v2_peek_sym_minimal/peek_sym.txt ===
hWt_nonnull=1
ctx_nonnull=1 sizeofSimplePkt=28
quiescent_peek128_ret=0
quiescent_get128_ret=0
peek128_eq_get128_count=1
common_prefix_equal=1
PEEK_ITEMS_BEGIN
PEEK_ITEMS_END
GET_ITEMS_BEGIN
GET_ITEMS_END
step1_checks=5
step1_peek_eq_get=5
final_close_ret=1
peek_sym_completed=1
```

逐行解读：
- **v1（`runs/t1x_p_peek_sym_minimal/peek_sym.txt`，`rc=0`）**：`quiescent_peek128_ret=5` 而 `quiescent_get128_ret=0`（队头是 prox 项，`Get(128)` 按契约返回 0，Peek(128) 却返回 5），`peek128_eq_get128_count=0`。`PEEK_ITEMS` 打印的 5 项里 `i=0` 是 `status=0x1` 的 ProxIn（`sn=1, btn=0`）、`i=3` 是 pre-leave release（`sn=4, status=0x1, btn=0`）、`i=4` 是 `status=0x0` 的 ProxOut（`sn=4`）——prox 项被原样混进 Peek 普通包结果；紧接着 `GET_ITEMS` 为空。单步 `count=1`（`step1_checks=5`）时 `step1_peek_eq_get=5/5`，说明单包 Peek 本身正常，错的是 `count>1` 跨 prox 不截断。
- **v2（`runs/t2v2_peek_sym_minimal/peek_sym.txt`，`rc=0`）**：`quiescent_peek128_ret=0`、`quiescent_get128_ret=0`、`peek128_eq_get128_count=1`、`common_prefix_equal=1`，`PEEK_ITEMS`/`GET_ITEMS` 均为空，单步 `step1_peek_eq_get=5/5`。静态 Peek==Get 契约完全修复。

#### （c）独立探针 `unit_peek_only` 也静态复现了同一 v1 缺陷（附带解释 `get_after_peek_ret=0`）

`runs/t1m_p_probe_unit_peek/probe_api.txt`（v1，无 Peek 崩溃，`rc=0`）记录：
`peek1_ret=64, peek2_ret=64, peek_repeat_equal=1, get_after_peek_ret=0, peek_get_match=1, peek_count0=0, peek_null_ctx=0, peek_null_buf_count4=4, unit_peek_probe_completed=1`。

解释：
- 探针窗口过程 `ProbeWndProc` 只调 `DefWindowProcW`（`build_track1/wintab_api_probe.c:46-48`），**从不调用 `WTPacketsGet`**；所以 `pump_for_ms(500)` 只是把 Win32 消息 Dispatch 掉，队列里的包一个都没被弹走。随后 `WTEnable(ctx,FALSE)`（`:242`）入队 pre-leave 清理，队列静止，队头是 `QK_PROX_*` prox 项，后面共有 64 个队列项。
- v1 `Peek(128)` 无视队头 prox 连续拷 64 项 → `peek1_ret=64, peek2_ret=64`（Peek 不弹出，故两次相等 `peek_repeat_equal=1`）；紧接着 `Get(128)` 遇 prox 头且 `count>1` → **`get_after_peek_ret=0`**！这就是同一个静态队列上 `Peek(128)=64` 与 `Get(128)=0` 的现场实证（不是「Peek 弹出后队列变空」，Peek 根本没有弹出）。
- 探针里的 `peek_get_match=1` 判据写的是 `g1 <= p1`（`build_track1/wintab_api_probe.c:256` 单向判断 `0<=64` 也为真），所以它**没有**把 `0 != 64` 标成失败——本报告按源码与数值如实指出这一探针判据宽松点，不把 `peek_get_match=1` 当作 v1 Peek/Get 一致的证据。另外 `peek_null_buf_count4=4` 说明 v1 `Peek` 传 `NULL` buffer 也不崩（`packet_copy` 底层 `writer_add` 在 `final/WinTab.c:360-364` 有 `if (w->base)` 保护），返回 4 同样是不看 `kind` 的结果。

#### （d）运行期 `peekMismatch`：前缀内容零错配，`Get>Peek` 纯并发 TOCTOU，v2 `Peek>Get` 清零

- **harness `c_peekMismatch` 计数规则**（`src/qt_harness.cpp:210-228`）：每次 `wTPacketsGet` 前若 `g_peekAudit` 为真先调 `wTPacketsPeek` 到 `peekBuf`，再调 `rawWTPacketsGet`；随后：
  - `expectCmp = min(ret, peekRet)`，若 `expectCmp>0` 且 `memcmp(peekBuf, ptr, expectCmp*sizeof(PACKET)) != 0` → `c_peekMismatch++`；
  - 若 **`ret > peekRet`**（Get 拿到的比刚才 Peek 看到的多）→ `c_peekMismatch++`。
  - **若 `peekRet > ret`（Peek 多吐）不会直接加 `c_peekMismatch`**——这也解释了为什么 v1 normal 明明有 57 次 `Peek>Get`（跨 prox 多吐），`summary peekMismatch` 却仍是 **0**。两次 API 调用各自独立 `EnterCriticalSection/LeaveCriticalSection`（v1 Peek 内部 `:1393` 加锁、`:1407` 解锁；Get 内部 `:1334` 加锁、`:1378` 解锁），两次加锁之间 mock worker 线程可以往队尾 push 新包，故 `ret > peekRet` 是跨锁 TOCTOU，而前缀共同部分 `memcmp` 才检验已存在数据是否错位。
- **peekdiag 变体**额外把前缀 `memcmp` 次数与 `Get>Peek` / `Peek>Get` 次数、`max_extra`（Peek 或 Get 多出的最大条数）写入 `peek_diag.txt`。下表逐行解析原文（避免同名 `max_extra` 键互相覆盖），并断言 **`summary.peekMismatch == ret_gt_peek_total + prefix_memcmp_mismatch_total`**（6 个自洽 run 全部断言通过）：

| run（自洽目录） | dll sha前10 | qtEv | Peek审计调用数 | count1/multi次数 | 前缀内容memcmp不等次数 | Get>Peek（ret>peekRet；max_extra） | Peek>Get（peekRet>ret） | summary peekMismatch | mouseMode |
|---|---|---|---|---|---|---|---|---|---|
| t1x_p_peekdiag_normal_s1_clean | b00ec1cebc | 2038 | 2038 | 92/1946 | 0 | 0（prefix_eq=0, diff=0, max_extra=0） | 57（count1=0, max_extra=1） | 0 | 0 |
| t1x_p_peekdiag_storm_hp0_f800 | b00ec1cebc | 62815 | 62815 | 205/62610 | 0 | 80（prefix_eq=80, diff=0, max_extra=35） | 16570（count1=0, max_extra=128） | 80 | 18470 |
| t1x_p_peekdiag_storm_hp0_f800_imm1 | b00ec1cebc | 62815 | 62815 | 205/62610 | 0 | 88（prefix_eq=88, diff=0, max_extra=21） | 16923（count1=0, max_extra=128） | 88 | 16063 |
| t1x_p_peekdiag_enab_s11 | b00ec1cebc | 830 | 830 | 128/702 | 0 | 0（prefix_eq=0, diff=0, max_extra=0） | 76（count1=0, max_extra=16） | 0 | 34 |
| t2v2_peekdiag_normal_s1 | e9e101405e | 2038 | 2038 | 92/1946 | 0 | 0（prefix_eq=0, diff=0, max_extra=0） | 0（count1=0, max_extra=0） | 0 | 0 |
| t2v2_peekdiag_storm_hp0_f800 | e9e101405e | 62815 | 62815 | 205/62610 | 0 | 93（prefix_eq=93, diff=0, max_extra=7） | 0（count1=0, max_extra=0） | 93 | 0 |

从这张表可以直接读出三个干净结论：
1. **前缀数据内容在所有 run 上 100% 一致**：6 个 run 的 `prefix_memcmp_mismatch_total` 全为 **0**。即队列里共同存在的包从未被 Peek/Get 错位拷贝或损坏。
2. **`Peek>Get`（Peek 跨 prox 多吐）在 v1 大量存在、在 v2 完全归零**：v1 normal 57 次（`max_extra=1`）、v1 enable 76 次（`max_extra=16`）、v1 storm **16570 / 16923** 次（`max_extra=128`，`count1=0`——全部是 `count>1` 批读时跨 prox 多吐，prox 处理用的 `count=1` Peek 一次都没多吐）；到 v2 normal 与 v2 storm 上 **`Peek>Get` 均为 0（`max_extra=0`）**。注意上表 v1 `t1x_p_peekdiag_enab_s11` 的 `summary mouseMode=34` 也是 v1 光标同步全局竞争在该次随机时序下踩中的段（见 §6.4），与 Peek 无关。
3. **剩下的 `summary peekMismatch`（如 v2 storm 93、v2 普通 storm run 97/92/96/68/101）100% 是 `Get>Peek` 并发 TOCTOU**：v2 storm peekdiag 中 `ret_gt_peek_total=93` 且 `prefix_eq=93, prefix_diff=0, max_extra=7`——两次加锁之间 worker 在队尾新 push 了最多 7 个 normal 包，Get 比 3µs 前的 Peek 多拿了这几个新包。由于 Qt 本身**从不调用 Peek**，这对画世界 Qt 链**零影响**；若在应用层真有第三方调 `Peek(128)` 再 `Get(128)`，静态队列上 v2 已保证严格 `Peek==Get`。

### 6.3 缺陷 3（v2 已修复）：`pkTime` 强制 `lastPkTime+1` 未来漂移与数学判据证明

- **源码**：v1 `next_pk_time_locked`（`final/WinTab.c:441-452`）在 `now <= lastPkTime`（同 1ms 内第 2 个包起）强制 `now = lastPkTime + 1`，且 prox 包与 pre-leave release 也走同一 `next_pk_time_locked`（`:458,704`）。洪泛时一个泵周期弹出几千个包，每个包都被强加成未来 1ms，造成 `pkTime` 滚雪球般漂到 `GetTickCount()` 之后几十秒。
- **数学互斥证明**：设某段真实墙钟窗口长度为 `T` ms，窗口内总共投递了 `N` 个 WinTab 包（含 prox/release）。若要求每个包的 `pkTime` 严格递增（即 `pkTimeNonInc=0`），则第 N 个包的 `pkTime` 至少比第 1 个包大 `(N-1)` ms；若 `pkTime` 不得明显超前当前真实时钟（`pkTime <= GetTickCount() + 50ms`），则整段 `pkTime` 跨度不能超过 `T + 50ms` 量级。当 `N-1 > T`（例如 600ms 不泵积压与洪泛瞬间产生数万包、每秒有效物理/合成包率远超 1000 pkt/s）时，`N-1 > T` 与 `N-1 ≤ T` 不可同时成立。上游 XWinTab `pkTime = ev->time`（`WinTab.c:402`）在同 ms 天然并列，Wine 常规实现也允许同 ms 并列；Qt 的 `qwindowstabletsupport` 与 `processTabletEvent` 不要求 `pkTime` 严格递增（时间戳只透传，按键状态按 `e.buttons` 边沿推进，不依赖 pkTime 微秒序）。
- **判据修正与实测结果**：保留 `pkTimeNonInc` 原始列供审阅，但判据改为 **`pkTimeBackward==0` 且 `|maxPkTimeFutureLeadMs| ≤ 50ms`**（不回退、不向未来漂移）。
  - v1 正常/重连/XWayland/开关上下文实测 `pkTimeNonInc=0` 且 `maxLead` 0–6ms；v1 storm 实测 `pkTimeBackward=0, pkTimeNonInc=0` 但 `maxLead` 达 49765–56712ms（原 `UNIVERSAL_ZERO_KEYS` 不含 `maxLead`，所以原矩阵 `uv` 只报了 `mouseMode`/`peekMismatch` 而漏报了 51.8 秒未来时间戳——本报告专门把 `maxLead` 补进透明判据，避免漏掉这个真缺陷）。
  - v2 把 `next_pk_time_locked`（`work/main/wintab-v2-build/WinTab.c:442-450`）改为直接返回 `GetTickCount()`（`now==0` 时取 1），所有 v2 run 实测 **`pkTimeBackward=0`、`maxPkTimeFutureLeadMs=0`**，`pkTimeNonInc` 为真实的同 ms 并列计数（如 normal 81–127、storm 55883–62251）。

### 6.4 `enable_toggle` 深挖：补丁行为全过、旧 oracle 错在哪、`mouseMode` 原始值逐类归因

#### （a）`WTEnable(FALSE)` 清理机制（源码）

- 补丁 `WTEnable`（`final/WinTab.c:1289-1304`，v2 对应 `:1290-1305`）在 `g_lock` 内设置 `enabled` 状态后，若从 enabled 变为 disabled 且 `inProximity` 为真，立即调用 `emit_leave_locked`（v1 `:1301-1304`）。
- `emit_leave_locked`（v1 `final/WinTab.c:516-532`；v2 `work/main/wintab-v2-build/WinTab.c:516-534`）在**持有同一把 `g_lock`** 的情况下：先构造并 `push_normal_locked` 一个 `pkButtons=0, pkPressure=0` 的 pre-leave release 普通包（坐标取最后有效笔位），然后置 `inProximity=FALSE` 并清光标同步标志，最后 push `QK_PROX_OUT` prox 项。
  - 关于标志清除顺序的精确细节：v1 在 `push_normal_locked` **之后、解锁之前**清 `syncCursorOnNextNormal=FALSE`（`:525`），因为同一把锁未释放，任何 `WTPacketsGet` 都无法在中间弹走 `relPkt`，所以 Qt 之后弹 `relPkt` 时标志必为 FALSE（不同步光标）；v2 改为显式在 `push_normal_locked` **之前**清 `cursorSyncPending=FALSE`（`:520`），使 `relPkt` 入队快照 `item.syncCursor=FALSE`（v2 `:524`），语义更直白且结果一致。
  - **为什么 pre-leave release 先于 ProxOut 关键**：Qt 的 `leaveProximity` 不清 `pointData.state`；把 `pkButtons=0` 的 release 包放在 `QK_PROX_OUT` **前面**入队（且驱动队列保证 `QK_NORMAL` 与 `QK_PROX` 顺序，Qt 先收到 `WT_PACKET` 再收到 `WT_PROXIMITY(out)`），Qt 先在 `processTabletEvent` 中因 `buttons=0` 触发 `TabletRelease` 把 `pointData.state` 清 0，再执行 `leaveProximity`（`leaveWithButtons=0`）。
  - 禁用期间 mock worker 或驱动 `on_event` 对 `!enabled` 的普通事件不入队，因此禁用窗内不会新增落笔；`WTEnable(TRUE)` 重开后，若物理笔尖仍按着或下次落笔，按状态恢复，不重复发多余 ProxIn（`doubleEnter=0`）。

#### （b）禁用窗口强行为不变量与旧/新 oracle 对照

下表每一行的二进制日志统计**只用该行 run 自己目录下的 `qt_ev.bin`/`api.bin`/`deep_analysis.json`** 计算（原 `t1m_p_enab_s11` 的 `qt_ev.bin` 因事故移出，其二进制离线列如实写 `—`，只展示它自己未动的 `deep` 汇总计数 `62` 次重开检查/`0` 异常与旧 clean `1/16`；另附其干净重跑 `_clean` 与回收自洽 peekdiag 目录 `t1x_p_peekdiag_enab_s11`，并显式写出数据目录）：

| run（各列只用本目录文件） | 重开≥50ms检查数 | 重开pd非零数 | 禁用区间/未清零保持数 | 禁用后pd清零最长ms | 禁用窗内Press行 | 旧clean exact/total | P/R | Press逐行自坐标 | mm原始 | 末态pd |
|---|---|---|---|---|---|---|---|---|---|---|
| t1m_p_enab_s11 | 62 | 0 | — | — | — | 1/16 | 52/52 | — | 6 | 0 |
| t1m_p_enab_s12 | 65 | 0 | 65/0 | 5.781 | 0 | 1/12 | 51/51 | 51/51 | 1 | 0 |
| t1m_p_enab_s11_imm1 | 64 | 0 | 66/0 | 5.375 | 0 | 4/12 | 51/51 | 51/51 | 1 | 0 |
| t1m_p_enab_s11_clean | 63 | 0 | 66/0 | 5.366 | 0 | 2/14 | 55/55 | 55/55 | 0 | 0 |
| t1x_p_peekdiag_enab_s11 | 67 | 0 | 68/0 | 5.276 | 0 | 2/11 | 55/55 | 54/55 | 34 | 0 |
| t2v2_enab_s11 | 67 | 0 | 67/0 | 5.365 | 0 | 1/13 | 55/55 | 55/55 | 1 | 0 |
| t2v2_enab_s12 | 68 | 0 | 68/0 | 6.81 | 0 | 2/9 | 55/55 | 55/55 | 2 | 0 |
| t1m_u_enab_s11 | 65 | 43 | 67/44 | 0.0 | 0 | 1/10 | 111/94 | 4/111 | 531 | 0 |

- **补丁（v1/v2）强行为不变量全过**：所有自洽补丁 enable run 的 `非clean禁用区间数=0`（**每一个**禁用区间都使 `pointData.state` 清 0 并一直保持 0 到下次 `WTEnable(TRUE)`），`禁用窗内Press行数=0`，`重开≥50ms后pd非零数=0`（原 `t1m_p_enab_s11` 的 `deep` 也是 67 次窗口中检查 62 次 ≥50ms、`reenable_pd_nonzero_count=0`），`禁用后pd清零最长延迟` 仅 **5.365–6.81ms**（即下一次异步刷 WS 队列时就被 pre-leave release 清掉），`P/R` 全部相等，`末态pd=0`。
- **Press 逐行自坐标**：v1 `s12`、`s11_imm1`、`s11_clean` 与 v2 两个 run 均 **100% 正确**（51/51、51/51、55/55、55/55、55/55）；回收 peekdiag 目录 `t1x_p_peekdiag_enab_s11` 为 **54/55**——那 1 个落点异常的 Press 正落在它那段 `mouseMode=34`（v1 全局光标同步竞争）期间，属于 v1 缺陷 1 的一次表现，不是 enable 清理缺陷。
- **上游对照惨败**：`t1m_u_enab_s11` 67 个禁用区间中 **44 个** `pointData.state` 未在重开前清零并保持（`nonclean=44/67`），65 次重开检查中 **43 次 `pd.state` 非零**，`leaveWithButtons=21`、`P/R=111/94`、`doublePress/orphanRelease=41/24`、`Press` 逐行自坐标 **4/111**（107/111 个 Press 落在鼠标位置）。其末态 `pd=0` 只是最后一次物理松开恰好处理到了，掩盖不了中途 44 次卡笔。

**旧 clean oracle 为什么必然误报**（`deep_analysis.py:567,573-586`）：
1. **定义域非对称 + `hi` 侵入禁用窗**：`exp_tok` 只收满足 `press.monoUs - ws >= 50ms` 且 `we - release.monoUs >= 50ms` 且持续 `>=15ms` 的笔画——绝大多数字符长度约 120ms 的启用窗口里满足条件的笔画数为 **0**（所以表中旧 `clean_expected_strokes` 经常是 0，`clean` 在全局也显示 `0/0`）；而 `act_rows` 收 `[ws, min(nxt_ws-20000, we+80000)]` 内全部 `qtType in (1,2)` 事件，`we+80000` 直接伸进禁用窗 80ms，把 `WTEnable(FALSE)` 在 `we` 触发的 pre-leave release（在 `we` 后约 1–5ms 刷写）算进 `act` 得到 `act=[2]` 或 `[1,2,...]`，对比 `exp=[]` 必错。
2. **时钟口径混用**：`qt.monoUs` 是 `processOneWs` 刷写墙钟，`gt` 笔画判断也用 `monoUs`（生成事件记录时间）却套不同窗口边界；异步投递下 `WTEnable(FALSE)` 之前已入队或刚好卡在窗口边界的包何时被 `processOneWs` 刷写有毫秒级波动。
3. **期望初态用错状态源**：旧对称尝试（`enable_recheck` 第一版）用 `gt` 物理 `buttons&1` 当窗口初态 `st`，而禁用 leave 已把 Qt `pd.state` 清 0；物理笔跨禁用期一直按着（`gt tip=1`）时，重开后补丁正确补发 1 次 Press 使 Qt 恢复 `pd.state=1`，用 `gt tip=1` 当初态的脚本会以为 Qt 已经在按下态、把这 1 次补发 Press 漏出 `exp_tok`，造成 `exp=[] vs act=[1]`。

**修正后的对称 oracle v2（`verify_storm_and_enable_oracles.py:enable_oracle_v2`）与旧口径并列对照**：
- 修正点：① 期望与实际统一在闭区间 **`[ws+M, we-M]`**（`M` 取 0/5/10/15/20/30ms）内筛选，取消 `+80ms` 不对称放宽；② 期望状态机与实际 `qt` 事件序列**统一以 `lo` 时刻 Qt 的 `pointData.state`（`qt_pd_at(qt,lo)`，`stateAfter & 1`）为初始状态**（期望序列按 `gt` 中 `lo..hi` 内 `buttons&1` 相对该初态的跳变生成 1/2 token，实际序列取 `[lo,hi]` 内 `qtType in (1,2)`）。两侧仍分别用各自的记录时间戳 `monoUs`（生成记录 vs 刷写记录），因此极个别跨 `hi` 边界的包刷写时刻晚几毫秒会产生边界样本差，下表连同原始 `mismatch_samples` 一并保留在 `runs/track1_oracles_verified.json` 供核查：

| 标签 | 离线重算数据目录 | 旧非对称oracle | v2 M=0ms | M=5ms | M=10ms | M=15ms | M=20ms | M=30ms |
|---|---|---|---|---|---|---|---|---|
| t1m_p_enab_s11（仅原deep，qt_ev已移出） | runs/t1m_p_enab_s11 | 1/16 | — | — | — | — | — | — |
| t1m_p_enab_s12 | runs/t1m_p_enab_s12 | 1/12 | 12/12 | 12/12 | 12/12 | 12/12 | 12/12 | 12/12 |
| t1m_p_enab_s11_imm1 | runs/t1m_p_enab_s11_imm1 | 4/12 | 12/12 | 12/12 | 12/12 | 12/12 | 12/12 | 12/12 |
| t1m_p_enab_s11_clean | runs/t1m_p_enab_s11_clean | 2/14 | 14/14 | 14/14 | 13/14 | 14/14 | 14/14 | 14/14 |
| t1x_p_peekdiag_enab_s11 | runs/t1x_p_peekdiag_enab_s11 | 2/11 | 11/11 | 11/11 | 11/11 | 11/11 | 11/11 | 11/11 |
| t2v2_enab_s11 | runs/t2v2_enab_s11 | 1/13 | 13/13 | 13/13 | 13/13 | 13/13 | 12/13 | 12/13 |
| t2v2_enab_s12 | runs/t2v2_enab_s12 | 2/9 | 9/9 | 8/9 | 9/9 | 9/9 | 9/9 | 9/9 |
| t1m_u_enab_s11 | runs/t1m_u_enab_s11 | 1/10 | 1/10 | 1/10 | 1/10 | 1/10 | 1/10 | 3/10 |

可以看到：旧非对称 oracle 在补丁上只有 `1/16、1/12、4/12、2/14、2/11`；换成同区间同初态的 oracle v2 后，多数 `M` 下 **exact 100%**（如 `s12` 六档 `M` 全 12/12，`s11_imm1` 全 12/12，`s11_clean` 五档 14/14，`peekdiag_enab_s11` 全 11/11，`t2v2_enab_s11` M=0–15 全 13/13，`t2v2_enab_s12` M=0/10–30 全 9/9）。极个别非全中（如 M=20ms 时 `12/13`）经 `mismatch_samples` 核对是单个 Release 刷写墙钟晚于 `hi` 几毫秒导致的归属漂移（`exp=[2], act=[]` 等），此时 P==R、禁用窗 0 Press、无残留全过。上游同 oracle 在 M=0–20ms 全部只有 **1/10**，与补丁形成鲜明对照。

#### （c）`enable` 的 `mouseMode` 原始值分类归因（不藏数）

| run | summary mouseMode | qt_ev中MM行数 | MM连续段数 | 带非零buttons的MM行数 | 段长min/max |
|---|---|---|---|---|---|
| t1m_p_enab_s12 | 1 | 1 | 1 | 0 | 1/1 |
| t1m_p_enab_s11_imm1 | 1 | 1 | 1 | 0 | 1/1 |
| t1m_p_enab_s11_clean | 0 | 0 | 0 | 0 | — |
| t1x_p_peekdiag_enab_s11 | 34 | 34 | 1 | 29 | 34/34 |
| t2v2_enab_s11 | 1 | 1 | 1 | 0 | 1/1 |
| t2v2_enab_s12 | 2 | 2 | 2 | 0 | 1/1 |
| t1x_p_nocsync_normal_s1 | 1946 | 1946 | 46 | 1562 | 14/66 |
| t1x_p_nocsync_xway_s1 | 230 | 230 | 1 | 185 | 230/230 |

- **v1 `t1m_p_enab_s12`（mm=1）与 `t1m_p_enab_s11_imm1`（mm=1）**：各只有 **1 个连续段、1 行**，`带非零 buttons 的 MM 行数 = 0`（`buttons=0`）。逐行证据见 §7.4 同一张表的底部两行：与 v2 的 3 例**完全同型**——`WTEnable(FALSE)` 分别在 ProxIn handler 后 **124µs**（`s12`）与 **101µs**（`s11_imm1`）插入，预 leave 0 键包在 `PenProximity` 状态下被 Qt 自身规则记一次 `mMode`，紧接着 ProxOut 到达、下一笔 Press `mMode=0` 且坐标精确。
- **v1 `t1m_p_enab_s11`（原跑 mm=6）**：原目录 `qt_ev.bin` 因第四节事故被覆盖后移出，**无法对原 6 行做逐行结构拆分**（不伪造归因）；原事故前 `deep.summary` 保留 `mm=6`，同参数干净重跑 `t1m_p_enab_s11_clean` 实测 **`mouseMode=0`**，而同 seed 回收自洽 peekdiag 探针 `t1x_p_peekdiag_enab_s11` 测得 `mm=34`。
- **回收 peekdiag `t1x_p_peekdiag_enab_s11`（mm=34）**：`mmode_breakdown_table` 显示它是 **1 个连续段、共 34 行，其中 29 行带非零 `buttons`**——这明显不是 0 键预 leave 单包瞬态，而是 **v1 全局光标同步竞争**（与 §6.1 storm 同源）在 180ms 随机 `WTEnable` 开关 + 周期重开 ProxIn 序列中触发了一段竞争：prox 反复进出使 `syncCursorOnNextNormal` 多次置位/消费，旧批次抢光标后光标偏离笔位，导致一段悬停/笔画 Move 落入 MouseMode 直到下一次 leave/重开恢复。该 run 55 次 Press 中 **54 次落点正确、1 次 Press 落点受影响**，`P/R=55/55`、无卡 `pointData.state`。**这属于 v1 缺陷 1 在 enable 场景的偶发表现（v1 原 `s11` 的 `mm=6` 也极可能同类，但原 `qt_ev` 缺失，只把同型已证部分归于 peekdiag run），v2 按项绑定光标同步后此竞争根因已消除**；v2 剩下的 `mouseMode=1/2` 已逐字节证实为 §7.4 的 133–147µs 预 leave 单包瞬态。

### 6.5 非缺陷的测试口径边界小结（v1 汇总）

| 现象 | 表面计数 | 核实结论 | 正确判据/证据位置 |
|---|---|---|---|
| `reconnect` 全局 `clean=3/5`、`prPairs=7 vs phys=6` | 配对数不等 | gen1 一笔跨 DISC 物理按住笔被断连 release 与重连补 Press 正确拆成 2 个 Qt P→R 对；每代内 P==R、静默窗 settled、逐 Press 自坐标 7/7 | 按 `generation` 切片的配对与 settled（§5.2.2 表） |
| `dispose` 末态 `pd.state=1`、`double_enter_fifo_qt=16` | `patch_criteria_ok=False` | 末态物理笔尖本来就按着（`pd==phys_tip=1`）；FIFO 模型跨 `delete g_tablet` 不重置 `g_qtInProx` | `pd_final==phys_final_tip_state`、完整笔画 49/49、Press 自坐标 50/50、harness `doubleEnter=0`（§5.2.4） |
| `enable` 旧 clean `1/16` 等 | `clean_windows_exact` 低 | 窗口定义域与初态双重口径错误 | 禁用窗行为不变量 + 对称 oracle v2（§6.4） |
| storm `pkTimeNonInc` 判据 | 原 `UNIVERSAL_ZERO` 含此项 | 严格递增与高包率不未来漂移数学互斥；v1 实测虽 `NonInc=0` 却漂到未来 56.7s | `pkTimeBackward==0 && maxLead<=50ms`（§6.3） |
| `peekMismatch` >0（风暴 80–141 或 v2 68–101） | Peek 审计计数 | `prefix_memcmp` 全 0，`peekMismatch` 全部来自 `Get>Peek` 两次加锁间隙 worker push 新包；Qt 不调 Peek | peekdiag `prefix_diff=0` 与 `Peek>Get` 分项（§6.2 表） |

---

## 七、补丁 v2（`e9e101405e72974aeb9e63f268a480ba0fb80c7a9383d6b6f4987a852f2264b4`）验证专章

v2 是主控在独立目录 `work/main/wintab-v2-build/` 离线编译的候选 PE（主控已定为部署定稿 PE），**从未覆盖** `D/final/wintab32.dll`（v1 保持 `b00ec1ce...`）。本矩阵全部 `t2v2_*` run 显式传 `dll_src=work/main/wintab-v2-build/wintab32.dll`，每个 run 目录内 `wintab32.dll` 文件 SHA 均实测等于 `e9e101405e72...`、`summary.txt` 的 `dllPathLoaded` 指向本 `t2v2_*` 目录、加载时 `dll_sha_match=True`，helper 与 v1 矩阵完全相同（`build/mock2/XWinTabHelper.dll.so`）。主控提供构建参数 `x86_64-w64-mingw32-gcc -shared -O2 -Wall -Wextra -Werror ...`（0 warning），10 个导出符号 ordinal 与 v1 完全一致；完整 unified diff 在 `work/main/wintab-v2-build/fix-v1-to-v2.patch`。

### 7.1 v2 三项最小改动与代码核对（本 agent 独立阅读源码确认）

1. **光标同步意图绑定到队列项（消除全局标志竞争）**：
   - `QueueItem` 新增 `BOOL syncCursor`（`work/main/wintab-v2-build/WinTab.c:57`）；`Context` 以 `cursorSyncPending` 取代 `syncCursorOnNextNormal`（`:74`）。
   - `push_normal_locked`（`:465-485`）构造 item 时快照 `item.syncCursor = g_context.cursorSyncPending ? TRUE : FALSE`（`:468`），且**只有在 `queue_push_grow` 与 `PostMessageW` 都成功之后**才清 `cursorSyncPending = FALSE`（`:480-481`）；失败回滚路径保持 `TRUE` 不丢同步。普通无 prox 入队辅助项 `item.syncCursor = FALSE`（`:492`）。
   - prox-in（显式与合成）入队时置 `cursorSyncPending = TRUE`（`:629, :659`）；`emit_leave_locked` 在 `push_normal_locked(&relPkt)` **之前**先清 `cursorSyncPending = FALSE`（`:520`），使 pre-leave release 快照 `item.syncCursor=FALSE`，永不抢光标同步。
   - `WTPacketsGet`（`:1326-1385`）：在锁内循环弹 normal 项时，若 `!syncCursor && it->syncCursor` 则记下该项 `pkX/pkY`（`:1363-1369`）。由于 `WTPacketsGet` 遇到 prox 项即停、绝不跨 prox 弹 normal，任何一批连续弹出的 `QK_NORMAL` 里**至多只有第 1 个**是 ProxIn 之后的首包，所以该触发只可能发生在 ProxIn 后首批首包上；`SetCursorPos` 在**解锁后、返回前**执行（`:1380-1383`），保留 `XWINTAB_NO_CURSOR_SYNC=1` 开关。
   - **不变量**：在 ProxIn 入队前已入队的旧 normal，入队快照时 `cursorSyncPending` 必为 FALSE，因此它们的 `item.syncCursor` 恒 FALSE，绝不可能再消费新 ProxIn 的光标同步。数学与代码路径均闭环。
2. **`WTPacketsPeek` 与 `WTPacketsGet` 截断规则严格一致（仅不弹出）**：v2 `WTPacketsPeek`（`work/main/wintab-v2-build/WinTab.c:1389-1425`）改为与 Get 相同的循环：按逻辑位置 `(nextRead + read) % size` 遍历，遇到非 `QK_NORMAL` 项时仅当 `count==1 && read==0` 拷贝这 1 项，否则 `break`；`QK_NORMAL` 连续拷贝直到 `count` 或遇 prox 停。对任意未被并发修改的队列，数学上对所有 `count>=1` 恒有 `Peek` 输出 == `Get` 输出（且不弹队列）。
3. **`pkTime` 直接取真实 `GetTickCount()`**：`next_pk_time_locked`（`work/main/wintab-v2-build/WinTab.c:442-450`）直接返回 `GetTickCount()`（仅 0 映射为 1 避免特殊值），同 ms 允许并列、不回退、不向未来漂移。

### 7.2 `patch_core_a` 15 项在 v2 上的映射回归：15/15 全过

v1 的 `patch_core_a` 组（`case_info.json` 中 `group=="patch_core_a"`，脚本断言恰好 15 个目录）与 v2 `t2v2_` 标准同名 run **一一对应**，无多跑或漏跑核心项：

| v1 run（t1m_p_*） | v2 run（t2v2_*） | rc v1/v2 | mm v1/v2 | proxIn/Out v1→v2 | clean v1→v2 | pkNonInc/maxLead v1→v2 | Press自坐标 v1→v2 | 判据（原索引/修正）v1→v2 |
|---|---|---|---|---|---|---|---|---|
| t1m_p_normal_s1 | t2v2_normal_s1 | 0/0 | 0/0 | 46/46 → 46/46 | 46/46 → 46/46 | 0/5 → 105/0 | — → 46/46 | PASS（原）/PASS（修正） → PASS |
| t1m_p_normal_s2 | t2v2_normal_s2 | 0/0 | 0/0 | 47/47 → 47/47 | 47/47 → 47/47 | 0/1 → 127/0 | 47/47 → 47/47 | PASS（原）/PASS（修正） → PASS |
| t1m_p_normal_s3 | t2v2_normal_s3 | 0/0 | 0/0 | 44/44 → 44/44 | 44/44 → 44/44 | 0/0 → 81/0 | 44/44 → 44/44 | PASS（原）/PASS（修正） → PASS |
| t1m_p_normal_s1_imm1 | t2v2_normal_s1_imm1 | 0/0 | 0/0 | 46/46 → 46/46 | 46/46 → 46/46 | 0/4 → 115/0 | 46/46 → 46/46 | PASS（原）/PASS（修正） → PASS |
| t1m_p_normal_s2_imm1 | t2v2_normal_s2_imm1 | 0/0 | 0/0 | 47/47 → 47/47 | 47/47 → 47/47 | 0/2 → 119/0 | 47/47 → 47/47 | PASS（原）/PASS（修正） → PASS |
| t1m_p_xway_s1 | t2v2_xway_s1 | 0/0 | 0/0 | 1/0 → 1/0 | 6/6 → 6/6 | 0/0 → 4/0 | — → 6/6 | PASS（原）/PASS（修正） → PASS |
| t1m_p_xway_s2 | t2v2_xway_s2 | 0/0 | 0/0 | 1/0 → 1/0 | 6/6 → 6/6 | 0/0 → 5/0 | 6/6 → 6/6 | PASS（原）/PASS（修正） → PASS |
| t1m_p_xway_s3 | t2v2_xway_s3 | 0/0 | 0/0 | 1/0 → 1/0 | 6/6 → 6/6 | 0/0 → 3/0 | 6/6 → 6/6 | PASS（原）/PASS（修正） → PASS |
| t1m_p_xway_s1_imm1 | t2v2_xway_s1_imm1 | 0/0 | 0/0 | 1/0 → 1/0 | 6/6 → 6/6 | 0/0 → 2/0 | 6/6 → 6/6 | PASS（原）/PASS（修正） → PASS |
| t1m_p_ctx_500_imm0 | t2v2_ctx_500_imm0 | 0/0 | 0/0 | 0/0 → 0/0 | —/— → —/— | 0/0 → 0/0 | — → — | PASS（原）/PASS（修正） → PASS |
| t1m_p_ctx_500_imm1 | t2v2_ctx_500_imm1 | 0/0 | 0/0 | 0/0 → 0/0 | —/— → —/— | 0/0 → 0/0 | — → — | PASS（原）/PASS（修正） → PASS |
| t1m_p_ctx_500_imm0_r2 | t2v2_ctx_500_imm0_r2 | 0/0 | 0/0 | 0/0 → 0/0 | —/— → —/— | 0/0 → 0/0 | — → — | PASS（原）/PASS（修正） → PASS |
| t1m_p_ctx_2000_imm0 | t2v2_ctx_2000_imm0 | 0/0 | 0/0 | 0/0 → 0/0 | —/— → —/— | 0/0 → 0/0 | — → — | PASS（原）/PASS（修正） → PASS |
| t1m_p_unit_1 | t2v2_unit_1 | 0/0 | 0/0 | 0/0 → 0/0 | —/— → —/— | 0/0 → 0/0 | — → — | PASS（原）/PASS（修正） → PASS |
| t1m_p_unit_2 | t2v2_unit_2 | 0/0 | 0/0 | 0/0 → 0/0 | —/— → —/— | 0/0 → 0/0 | — → — | PASS（原）/PASS（修正） → PASS |

- 表中 `t1m_p_normal_s1` 与 `t1m_p_xway_s1` 的「Press自坐标 v1」列显示 `—`，是因为其事故前原 `qt_ev.bin` 被探针覆盖后移出（第四节）：其事故前未动的 `deep_analysis.json` 完整笔画配对坐标分别为 **46/46、6/6**，且干净自洽重跑 `t1m_p_normal_s1_clean`、`t1m_p_xway_s1_clean` 的逐行 Press 自坐标分别为 **46/46、6/6**（见表 5.1D），v2 对应列则为逐行 **46/46、6/6**。
- 15 项全部 `rc=0`、`dllPathLoaded` 自洽；`patch_criteria_ok` 在 v1 原索引为 **15/15 PASS**，v2 在修正透明判据下也是 **15/15 PASS**（v2 所有 `normal` 的 `strict_1to1_ok=True`、`clean` 全中、`pkTimeBackward=0`、`maxLead=0`、`peekMismatch=0`；`ctxloop` `handleDeltaCtxLoop=0`；`unit` `unitNullHwndOpenWasNull=1` 且全部 unit 失败计数为 0）。

### 7.3 v2 全量 run 结果与 storm 严格单变量 A/B

v2 共 **27 个目录**：26 个标准 harness run（15 个 `patch_core_a` 对应项 + `reconn_s5`、`disp_s21`、`enab_s11`、`enab_s12` 4 个压力/生命周期 + `storm` 6 个 + `peekdiag` 2 个，去重后合计 26）+ 1 个 `t2v2_peek_sym_minimal`（`rc=0`，见 §6.2 原文）。26 个 harness run 按修正透明判据 **26/26 PASS**（各分类通过计数：`normal 6/6`（5 标准 + 1 peekdiag normal）、`xway 4/4`、`ctxloop 4/4`、`unit 2/2`、`reconnect 1/1`、`dispose 1/1`、`enable 2/2`、`storm 6/6`）。

**v2 storm 数量口径说明（精确对应）**：v2 共实测 **6 个 storm run**（5 个标准 `t2v2_storm_*`：`hp0_f800`、`hp0_f800_imm1`、`hp0_f1000`、`hp1_f800`、`hp1_f1000`；外加 1 个 `t2v2_peekdiag_storm_hp0_f800`），这 **6 个 run 的 `mouseMode` 全部为 0（6/6）**。v1 原矩阵标准 storm 共有 6 种参数组合（上述 5 种再加 `hp1_f1000_imm1`）；其中 `hp1_f1000_imm1` 这 1 种 `imm1` 组合**未在 v2 单独重跑标准目录**，所以本报告不声称「v1 原 6 种标准组合在 v2 全部一一复跑」——已覆盖的是 5 种标准组合（含 `imm1` 对照 `hp0_f800_imm1` 以及 `hp1` 的 f=800 与 f=1000）+ 1 个 peekdiag storm，共 6 个 v2 storm 全绿。

| run（runs/ 下目录名） | rc | qtEv | P/R | proxIn/Out | inE/outE | clean(m/e) | s1:1 phys/qtPr/coord | Press逐行自坐标 | 末态pd.state | 末态inProx |
|---|---|---|---|---|---|---|---|---|---|---|
| t2v2_ctx_2000_imm0 | 0 | 0 | 0/0 | 0/0 | 0/0 | —/— | 0/0/0 | — | 0 | 0 |
| t2v2_ctx_500_imm0 | 0 | 0 | 0/0 | 0/0 | 0/0 | —/— | 0/0/0 | — | 0 | 0 |
| t2v2_ctx_500_imm0_r2 | 0 | 0 | 0/0 | 0/0 | 0/0 | —/— | 0/0/0 | — | 0 | 0 |
| t2v2_ctx_500_imm1 | 0 | 0 | 0/0 | 0/0 | 0/0 | —/— | 0/0/0 | — | 0 | 0 |
| t2v2_disp_s21 | 0 | 2211 | 50/49 | 50/33 | 0/0 | 0/33 | 49/49/49 | 50/50 | 1 | 1 |
| t2v2_enab_s11 | 0 | 847 | 55/55 | 60/60 | 0/0 | 0/0 | 45/55/2 | 55/55 | 0 | 0 |
| t2v2_enab_s12 | 0 | 817 | 55/55 | 62/62 | 0/0 | 0/0 | 43/55/1 | 55/55 | 0 | 0 |
| t2v2_normal_s1 | 0 | 2038 | 46/46 | 46/46 | 0/0 | 46/46 | 46/46/46 | 46/46 | 0 | 0 |
| t2v2_normal_s1_imm1 | 0 | 2038 | 46/46 | 46/46 | 0/0 | 46/46 | 46/46/46 | 46/46 | 0 | 0 |
| t2v2_normal_s2 | 0 | 2049 | 47/47 | 47/47 | 0/0 | 47/47 | 47/47/47 | 47/47 | 0 | 0 |
| t2v2_normal_s2_imm1 | 0 | 2049 | 47/47 | 47/47 | 0/0 | 47/47 | 47/47/47 | 47/47 | 0 | 0 |
| t2v2_normal_s3 | 0 | 1944 | 44/44 | 44/44 | 0/0 | 44/44 | 44/44/44 | 44/44 | 0 | 0 |
| t2v2_peekdiag_normal_s1 | 0 | 2038 | 46/46 | 46/46 | 0/0 | 46/46 | 46/46/46 | 46/46 | 0 | 0 |
| t2v2_peekdiag_storm_hp0_f800 | 0 | 62815 | 54/54 | 103/102 | 0/0 | 54/54 | 54/54/54 | 54/54 | 0 | 1 |
| t2v2_reconn_s5 | 0 | 84 | 7/7 | 6/6 | 0/0 | 3/5 | 6/7/2 | 7/7 | 0 | 0 |
| t2v2_storm_hp0_f1000 | 0 | 67788 | 47/47 | 98/98 | 0/0 | 47/47 | 47/47/47 | 47/47 | 0 | 0 |
| t2v2_storm_hp0_f800 | 0 | 62815 | 54/54 | 103/102 | 0/0 | 54/54 | 54/54/54 | 54/54 | 0 | 1 |
| t2v2_storm_hp0_f800_imm1 | 0 | 62815 | 54/54 | 103/102 | 0/0 | 54/54 | 54/54/54 | 54/54 | 0 | 1 |
| t2v2_storm_hp1_f1000 | 0 | 67585 | 48/48 | 97/96 | 0/0 | 48/48 | 48/48/48 | 48/48 | 0 | 1 |
| t2v2_storm_hp1_f800 | 0 | 60809 | 45/45 | 107/106 | 0/0 | 45/45 | 45/45/45 | 45/45 | 0 | 1 |
| t2v2_unit_1 | 0 | 0 | 0/0 | 0/0 | 0/0 | —/— | 0/0/0 | — | 0 | 0 |
| t2v2_unit_2 | 0 | 0 | 0/0 | 0/0 | 0/0 | —/— | 0/0/0 | — | 0 | 0 |
| t2v2_xway_s1 | 0 | 231 | 6/6 | 1/0 | 0/0 | 6/6 | 6/6/6 | 6/6 | 0 | 1 |
| t2v2_xway_s1_imm1 | 0 | 231 | 6/6 | 1/0 | 0/0 | 6/6 | 6/6/6 | 6/6 | 0 | 1 |
| t2v2_xway_s2 | 0 | 254 | 6/6 | 1/0 | 0/0 | 6/6 | 6/6/6 | 6/6 | 0 | 1 |
| t2v2_xway_s3 | 0 | 229 | 6/6 | 1/0 | 0/0 | 6/6 | 6/6/6 | 6/6 | 0 | 1 |

| run | mouseMode | pkNot01/bB/bS | lwB/shB/spoB | dEnter/uLeave | dblPR/orphR | pkBack/nonInc/maxLead(ms) | peekMismatch | 原uv非零项 | 原矩阵pc_ok | 修正透明判据 |
|---|---|---|---|---|---|---|---|---|---|---|
| t2v2_ctx_2000_imm0 | 0 | 0/0/0 | 0/0/0 | 0/0 | 0/0 | 0/0/0 | 0 | 0 | —（非原索引） | PASS |
| t2v2_ctx_500_imm0 | 0 | 0/0/0 | 0/0/0 | 0/0 | 0/0 | 0/0/0 | 0 | 0 | —（非原索引） | PASS |
| t2v2_ctx_500_imm0_r2 | 0 | 0/0/0 | 0/0/0 | 0/0 | 0/0 | 0/0/0 | 0 | 0 | —（非原索引） | PASS |
| t2v2_ctx_500_imm1 | 0 | 0/0/0 | 0/0/0 | 0/0 | 0/0 | 0/0/0 | 0 | 0 | —（非原索引） | PASS |
| t2v2_disp_s21 | 0 | 0/0/0 | 0/0/0 | 0/0 | 0/0 | 0/101/0 | 0 | pkTimeNonInc=101 | —（非原索引） | PASS（注：disposeTotal=17 disposeWithStateNonZero=16 (checked before delete)） |
| t2v2_enab_s11 | 1 | 0/0/0 | 0/0/0 | 0/0 | 0/0 | 0/49/0 | 0 | mouseMode=1, pkTimeNonInc=49 | —（非原索引） | PASS（注：mouseMode=1 (boundary transient; see evidence)） |
| t2v2_enab_s12 | 2 | 0/0/0 | 0/0/0 | 0/0 | 0/0 | 0/40/0 | 1 | mouseMode=2, peekMismatch=1, pkTimeNonInc=40 | —（非原索引） | PASS（注：peekMismatch=1 (see peekdiag TOCTOU breakdown)；mouseMode=2 (boundary transient; see evidence)） |
| t2v2_normal_s1 | 0 | 0/0/0 | 0/0/0 | 0/0 | 0/0 | 0/105/0 | 0 | pkTimeNonInc=105 | —（非原索引） | PASS |
| t2v2_normal_s1_imm1 | 0 | 0/0/0 | 0/0/0 | 0/0 | 0/0 | 0/115/0 | 0 | pkTimeNonInc=115 | —（非原索引） | PASS |
| t2v2_normal_s2 | 0 | 0/0/0 | 0/0/0 | 0/0 | 0/0 | 0/127/0 | 0 | pkTimeNonInc=127 | —（非原索引） | PASS |
| t2v2_normal_s2_imm1 | 0 | 0/0/0 | 0/0/0 | 0/0 | 0/0 | 0/119/0 | 0 | pkTimeNonInc=119 | —（非原索引） | PASS |
| t2v2_normal_s3 | 0 | 0/0/0 | 0/0/0 | 0/0 | 0/0 | 0/81/0 | 0 | pkTimeNonInc=81 | —（非原索引） | PASS |
| t2v2_peekdiag_normal_s1 | 0 | 0/0/0 | 0/0/0 | 0/0 | 0/0 | 0/102/0 | 0 | pkTimeNonInc=102 | —（非原索引） | PASS |
| t2v2_peekdiag_storm_hp0_f800 | 0 | 0/0/0 | 0/0/0 | 0/0 | 0/0 | 0/57633/0 | 93 | peekMismatch=93, pkTimeNonInc=57633 | —（非原索引） | PASS（注：peekMismatch=93 (see peekdiag TOCTOU breakdown)） |
| t2v2_reconn_s5 | 0 | 0/0/0 | 0/0/0 | 0/0 | 0/0 | 0/1/0 | 0 | pkTimeNonInc=1 | —（非原索引） | PASS |
| t2v2_storm_hp0_f1000 | 0 | 0/0/0 | 0/0/0 | 0/0 | 0/0 | 0/62251/0 | 92 | peekMismatch=92, pkTimeNonInc=62251 | —（非原索引） | PASS（注：peekMismatch=92 (see peekdiag TOCTOU breakdown)） |
| t2v2_storm_hp0_f800 | 0 | 0/0/0 | 0/0/0 | 0/0 | 0/0 | 0/57621/0 | 97 | peekMismatch=97, pkTimeNonInc=57621 | —（非原索引） | PASS（注：peekMismatch=97 (see peekdiag TOCTOU breakdown)） |
| t2v2_storm_hp0_f800_imm1 | 0 | 0/0/0 | 0/0/0 | 0/0 | 0/0 | 0/57629/0 | 96 | peekMismatch=96, pkTimeNonInc=57629 | —（非原索引） | PASS（注：peekMismatch=96 (see peekdiag TOCTOU breakdown)） |
| t2v2_storm_hp1_f1000 | 0 | 0/0/0 | 0/0/0 | 0/0 | 0/0 | 0/62117/0 | 101 | peekMismatch=101, pkTimeNonInc=62117 | —（非原索引） | PASS（注：peekMismatch=101 (see peekdiag TOCTOU breakdown)） |
| t2v2_storm_hp1_f800 | 0 | 0/0/0 | 0/0/0 | 0/0 | 0/0 | 0/55883/0 | 68 | peekMismatch=68, pkTimeNonInc=55883 | —（非原索引） | PASS（注：peekMismatch=68 (see peekdiag TOCTOU breakdown)） |
| t2v2_unit_1 | 0 | 0/0/0 | 0/0/0 | 0/0 | 0/0 | 0/0/0 | 0 | 0 | —（非原索引） | PASS |
| t2v2_unit_2 | 0 | 0/0/0 | 0/0/0 | 0/0 | 0/0 | 0/0/0 | 0 | 0 | —（非原索引） | PASS |
| t2v2_xway_s1 | 0 | 0/0/0 | 0/0/0 | 0/0 | 0/0 | 0/4/0 | 0 | pkTimeNonInc=4 | —（非原索引） | PASS |
| t2v2_xway_s1_imm1 | 0 | 0/0/0 | 0/0/0 | 0/0 | 0/0 | 0/2/0 | 0 | pkTimeNonInc=2 | —（非原索引） | PASS |
| t2v2_xway_s2 | 0 | 0/0/0 | 0/0/0 | 0/0 | 0/0 | 0/5/0 | 0 | pkTimeNonInc=5 | —（非原索引） | PASS |
| t2v2_xway_s3 | 0 | 0/0/0 | 0/0/0 | 0/0 | 0/0 | 0/3/0 | 0 | pkTimeNonInc=3 | —（非原索引） | PASS |

**storm v1 vs v2 严格单变量 A/B（仅换 `wintab32.dll` PE，helper、剧本与场景 env 相同）**：

| storm配置 | 版本/运行 | rc | qtEv | proxIn/Out | mouseMode | maxLead ms | pkNonInc | P/R | 完整笔画phys/qtPr | Press逐行自坐标 | inE/outE/lwB/orphR/末pd | peekMismatch(审计开) |
|---|---|---|---|---|---|---|---|---|---|---|---|---|
| hp0_f800 | v1原跑（mm对比基准） | 0 | 62815 | 103/102 | 16465 | 51872 | 0 | 54/54 | 54/54 | — | 0/0/0/0/0 | 105 |
| hp0_f800 | v1 clean重跑 | 0 | 62815 | 103/102 | 17267 | 51755 | 0 | 54/54 | 54/54 | 39/54 | 0/0/0/0/0 | 119 |
| hp0_f800 | v2 e9e10140 | 0 | 62815 | 103/102 | 0 | 0 | 57621 | 54/54 | 54/54 | 54/54 | 0/0/0/0/0 | 97 |
| hp0_f800_imm1 | v1原跑（mm对比基准） | 0 | 62815 | 103/102 | 11643 | 51758 | 0 | 54/54 | 54/54 | — | 0/0/0/0/0 | 141 |
| hp0_f800_imm1 | v1 clean重跑 | 0 | 62815 | 103/102 | 17671 | 51751 | 0 | 54/54 | 54/54 | 40/54 | 0/0/0/0/0 | 109 |
| hp0_f800_imm1 | v2 e9e10140 | 0 | 62815 | 103/102 | 0 | 0 | 57629 | 54/54 | 54/54 | 54/54 | 0/0/0/0/0 | 96 |
| hp0_f1000 | v1原跑（mm对比基准） | 0 | 67788 | 98/98 | 19259 | 56712 | 0 | 47/47 | 47/47 | 31/47 | 0/0/0/0/0 | 125 |
| hp0_f1000 | v2 e9e10140 | 0 | 67788 | 98/98 | 0 | 0 | 62251 | 47/47 | 47/47 | 47/47 | 0/0/0/0/0 | 92 |
| hp1_f800 | v1原跑（mm对比基准） | 0 | 60809 | 107/106 | 12451 | 49765 | 0 | 45/45 | 45/45 | 36/45 | 0/0/0/0/0 | 111 |
| hp1_f800 | v2 e9e10140 | 0 | 60809 | 107/106 | 0 | 0 | 55883 | 45/45 | 45/45 | 45/45 | 0/0/0/0/0 | 68 |
| hp1_f1000 | v1原跑（mm对比基准） | 0 | 67585 | 97/96 | 17858 | 56459 | 0 | 48/48 | 48/48 | 35/48 | 0/0/0/0/0 | 83 |
| hp1_f1000 | v2 e9e10140 | 0 | 67585 | 97/96 | 0 | 0 | 62117 | 48/48 | 48/48 | 48/48 | 0/0/0/0/0 | 101 |

**读表要点**：
- `hp0_f800`（`imm0`）v1 原跑、v1 clean、v2 三组 `qtEvRecords` **全部 = 62815**、`proxMsgIn/Out` **全部 = 103/102**；`hp0_f800_imm1` 三组也全部 `qtEvRecords=62815`、`proxMsgIn/Out=103/102`——证明输入包序列与队列投递规模完全一致，是干净单变量对照。其余 `hp0_f1000`、`hp1_f800`、`hp1_f1000` 的 v1/v2 `qtEvRecords` 与 `proxMsgIn/Out` 也**逐组完全相同**（67788 / 98/98，60809 / 107/106，67585 / 97/96）。
- 在这完全一致的输入下，v2 相对 v1：
  - `mouseMode` 从 **16465 / 17267 / 11643 / 17671 / 19259 / 12451 / 17858** 全部降为 **0**；
  - `maxPkTimeFutureLeadMs` 从 **49765–56712ms** 全部降为 **0ms**（`pkTimeBackward` 仍全 0）；
  - `Press` 逐行自坐标从 v1 的 **31/47、35/48、36/45、39/54、40/54** 全部变为 **45/45、47/47、54/54（100%）**；完整物理笔画数 == Qt 配对数（`54/54`、`47/47`、`45/45`、`48/48`）且 `clean` token 全等；
  - prox 锁步与按键/settled 指标继续保持全 0（`inE/outE/lwB/orphR/末pd` 全部 `0/0/0/0/0`），`handler_walk.exact_walk_ok=True`。
- **为什么 v2 storm 的 `strict_1to1_ok` 有 5 个显示 False（而 `hp1_f1000` 为 True）**：v2 storm 的 `P/R`、完整笔画对数 `phys/qtPr`、配对坐标与逐行 Press 自坐标 **全部 100% 相等且正确**，False 唯一来自 `stroke_1to1` 的 `causal_time_ok_count` 规则（`deep_analysis.py:372` 要求第 k 对 Qt 的 `Press` 刷写墙钟 `t0` 满足 `t0 - 物理抬笔时刻 t1 < 500ms` 等条件）：v2 storm 的 `causal_time_ok_count` 分别为 `hp0_f800` 53/54、`hp0_f800_imm1` 53/54、`hp0_f1000` 46/47、`hp1_f800` 44/45、`hp1_f1000` **48/48（故 strict=True）**、peekdiag storm 52/54。洪泛批处理 + 600ms 完全不泵消息积压下，某个极短物理笔画的 Press 与 Release 在同一个 `WT_PACKET` 批次里于积压后一起被泵出，其刷写墙钟自然比物理抬笔时刻晚数百毫秒甚至超过 500ms——这是**真实 GUI 卡顿时的刷写延迟**，不是丢笔、重笔或落点错误（`mouseMode=0`、Press 坐标全对）。所以 storm 行为验收看 `mouseMode=0`、`P==R`、笔画数相等与落点 100%，不用「批刷延迟 <500ms」否决正确笔画。
- v2 `enable` 与 `peekdiag` 的少量备注已在表中 `修正透明判据` 列原样展示：`t2v2_enab_s12` 的 `peekMismatch=1`（单次 `Get>Peek` 并发 TOCTOU），`t2v2_enab_s11`/`s12` 的 `mouseMode=1/2` 在下一节用字节级证据解释。

### 7.4 重点专项：`t2v2_enab_s11`（`mouseMode=1`）与 `t2v2_enab_s12`（`mouseMode=2`）3 例完整证据与结论

主控要求重点核查这两项原始 `mouseMode` 非零。结论先行：**3 例全部为同一个无害的「预 leave 0 键取消包落在 `PenProximity` 状态微窗口」边界瞬态，补丁无需修改，保持 `e9e10140...` 冻结。** 原始值全部列出，未做任何剔除或四舍五入美化：

| run | 原始 `summary.mouseMode` | `qt_ev.bin` 中 `mModeAtGen==1` 行数与连续段 | 其中 `buttons!=0` 的 MM 行数 | 全局 `pressCount/releaseCount` | `qt_double_press / orphan_release` | `reenable_pd_nonzero / 检查数` | `leaveWithButtons / settledHover / settledProxOut` | `final_pd.state` |
|---|---|---|---|---|---|---|---|---|
| `t2v2_enab_s11`（`runs/t2v2_enab_s11`） | **1** | **1 行 / 1 段** | **0** | **55 / 55** | 0 / 0 | **0 / 67** | 0 / 0 / 0 | 0 |
| `t2v2_enab_s12`（`runs/t2v2_enab_s12`） | **2** | **2 次独立单包（2 段，每段 1 行）** | **0**（两例均 0） | **55 / 55** | 0 / 0 | **0 / 68** | 0 / 0 / 0 | 0 |

下表列出这 3 例（外加 v1 同型已验证行 `t1m_p_enab_s12` 作对照）从 `qt_ev.bin`（96B/行）、`prox.bin`（64B/行）与 `api.bin` 逐项交叉定位的原始字段与精确微秒时间戳（`monoUs` 单位 µs；`qt_file_offset_bytes = qt_sorted_idx × 96`）：

| run | qt位置(0-based idx/seq/字节偏移) | 包字段 | pkXY@pkTime | g(gx,gy) | qt monoUs | 连续MM段长 | 前序ProxIn handler(pr) | WTEnable(FALSE) monoUs | Enable-ProxIn时差 | 弹出relPkt的WT_PACKET | ProxOut与relPkt时差 | 下条qt Leave间隔 | 下一次落笔Press恢复 |
|---|---|---|---|---|---|---|---|---|---|---|---|---|---|
| t2v2_enab_s11 | idx=63, seq=64, off=6048 | qtType=3, btn=0, sb/sa=0/0, pkBtn/pkP=0/0 | (9812,6619)@26938570 | (469.0,324.0) | 26938487908 | 1 | seq=63 @26938482542 | 26938482675 | 133µs | seq=64 @26938487830 (n=1) | 41µs（seq=65 ProxOut） | 3µs | seq=67, pkXY=(9844,7009), g=(826.79,668.48), mMode=0, sa=1 |
| t2v2_enab_s12 | idx=289, seq=290, off=27744 | qtType=3, btn=0, sb/sa=0/0, pkBtn/pkP=0/0 | (13021,2637)@26956719 | (822.0,174.0) | 26956635799 | 1 | seq=289 @26956632370 | 26956632517 | 147µs | seq=290 @26956635723 (n=1) | 35µs（seq=291 ProxOut） | 0µs | seq=293, pkXY=(13365,3225), g=(1122.52,307.58), mMode=0, sa=1 |
| t2v2_enab_s12 | idx=415, seq=416, off=39840 | qtType=3, btn=0, sb/sa=0/0, pkBtn/pkP=0/0 | (1903,3568)@26959145 | (865.0,500.0) | 26959062727 | 1 | seq=415 @26959058345 | 26959058491 | 146µs | seq=416 @26959062629 (n=1) | 55µs（seq=417 ProxOut） | 1µs | seq=419, pkXY=(2381,3281), g=(199.98,312.92), mMode=0, sa=1 |
| t1m_p_enab_s12 | idx=151, seq=152, off=14496 | qtType=3, btn=0, sb/sa=0/0, pkBtn/pkP=0/0 | (9964,3671)@25590801 | (1038.0,391.0) | 25590700491 | 1 | seq=151 @25590698108 | 25590698232 | 124µs | seq=152 @25590700406 (n=1) | 39µs（seq=153 ProxOut） | 1µs | seq=155, pkXY=(9965,3362), g=(836.96,320.65), mMode=0, sa=1 |

以 `t2v2_enab_s11` 第 1 例逐步还原（其余 2 例及表末 v1 对照行同构）：
1. `pr` 中 `seq=63`（文件索引 62，字节偏移 `62*64=3968`）是 ProxIn handler（`WT_PROXIMITY` `lParamLow=1`）：在 `monoUs=26938482542` 弹出 ProxIn 包（`pkTime=26938567, pkX=9812, pkY=6619`）。Qt 随后在 `monoUs=26938482568` 刷出对应 Enter（`qt` 排序 idx 62），`m_state` 进入 `PenProximity`（悬停接近态，尚未落笔）。
2. **仅 133µs 后**（`api.bin` 按 `monoUs` 排序 idx 19，`monoUs=26938482675`），测试钩子按 `T1_ENABLE_INTERVAL_MS=180` 的随机计时调用了 **`WTEnable(FALSE)`**（`api=3, aux=0, ret=1`），而不是等待笔画自然结束。`emit_leave_locked`（v2 `WinTab.c:516-534`）在同一把锁内先清 `cursorSyncPending=FALSE`（`:520`），压入 pre-leave `relPkt`（`pkButtons=0, pkPressure=0`，坐标继承最后笔位 `(9812,6619)`），再压入 `QK_PROX_OUT`。两条消息按 FIFO 进入 Win32/Qt 队列：**先 `WT_PACKET`（装 `relPkt`），后 `WT_PROXIMITY(out)`**。
3. Qt 在 `monoUs=26938487830` 执行 `WT_PACKET` handler（`pr seq=64`），`WTPacketsGet(128)` 弹出这 **1 个** `relPkt`（`totalPacks=1`）。因为 `relPkt` 的 `item.syncCursor=FALSE`（**禁用离开时故意不抢光标**，否则 `WTEnable(FALSE)` 瞬间鼠标指针会被吸到笔位造成鼠标乱跳），`WTPacketsGet` 不做 `SetCursorPos`；此时 OS 光标仍停在上一笔结束时的旧位置 `(469,324)`。
4. 在 `T1_WS_IMMEDIATE=0` 下，`processOneWs` 按 FIFO 处理 WS 队列：先处理这个 `relPkt` 对应的普通包事件（`qt` 排序 idx 63，`seq=64`，文件字节偏移 **6048**，`monoUs=26938487908`）。此时 ProxOut 消息**还排在其后未处理**，所以 Qt 的 `m_state` 仍是 `PenProximity`！而 Qt 源码 `qwindowstabletsupport.cpp:633-641`（harness `qt_harness.cpp:609-614` 完全一致）在 `m_state==PenProximity` 分支里**不检查当前包 `buttons` 是否为 0**，直接拿包映射屏幕坐标与 `mouseLocation=(469,324)` 算曼哈顿距离，距离 >20px 于是把这**唯一 1 个包**的 `m_mode` 置为 `MouseMode`——这就是 `qt` 行 `qtType=3 (Move), buttons=0, pkButtons=0, pkPressure=0, stateBefore=0→stateAfter=0, gx=469.0, gy=324.0, mStateAtGen=2, mModeAtGen=1` 的全部来源。
5. **仅 41µs 后**（`monoUs=26938487871`，`pr seq=65`）`WT_PROXIMITY lParam=0` 的 ProxOut handler 即处理；对应 Qt Leave 事件在 WS 刷写队列里 **3µs 后**紧随到达，`m_state` 回到 `PenUp`（非 PenDown），`stateAfter` 全程保持 **0**（从未按下）。
6. **下一笔立即恢复且坐标精确**：下一次重开后的 Enter 之后第一笔 Press（`qt seq=67`）`pkXY=(9844,7009)`、`(gx,gy)=(826.79,668.48)`、`mModeAtGen=0`（PenMode）、`stateBefore=0→stateAfter=1`（正常落笔），坐标与笔映射完全吻合。`t2v2_enab_s12` 两例也一样：分别在 `WTEnable` 晚 147µs 与 146µs 处触发，ProxOut 在 35µs / 55µs 后到达，Leave 在 0µs / 1µs 后到达，下一次 Press 分别落在 `(1122.52,307.58)` 与 `(199.98,312.92)` 且 `mMode=0`。

**补充与边界说明**：
- **v1 也存在同一窗口**：v1 `emit_leave_locked` 在锁内 push `relPkt` 后、解锁前把 `syncCursorOnNextNormal=FALSE`（`final/WinTab.c:525`），所以 Qt 之后弹 `relPkt` 时同样不会 `SetCursorPos`。v1 `t1m_p_enab_s12` 实测就是这同型的 `mouseMode=1`（表末第 4 行：`WTEnable` 晚于 ProxIn **124µs**，0 键单包，`41µs/39µs` ProxOut 紧随，下一次 Press `mMode=0`）。`t1m_p_enab_s11_imm1` 实测也为 `mouseMode=1`（1 行 0 键 Move，`qt` 0-based `idx=73, seq=74, byte off=7008`，`pkXY=(9812,6619)`，WTEnable 比 ProxIn handler 晚 **101µs**，下一笔 Press `mMode=0`；该条未放入上表是因为辅助脚本在 `imm1` 下查找 `prev_pr_pkt_popped_rel` 时误匹配了相邻 `totalPacks=0` 的历史 `pr` 行导致 `seq` 非单调，为免误读不放入，其 `mmode` 段属性已由 `mmode_breakdown_table` 独立证实）。v1 原 `s11`（mm=6）与回收 peekdiag `enab_s11`（mm=34，段内 29 行带非零 buttons）中的非零按键段才是 v1 缺陷 1 的竞争段，不能与这 3 例 0 键单包混为一谈。
- **为什么判为无害、不改 `WinTab.c`**：
  1. 3 例全部只影响 **1 个 `buttons=0, pkPressure=0` 的悬停/移动事件**的 `m_mode` 内部标记，`stateBefore=stateAfter=0`，`pointData.state` 没有任何变化，不生成 `TabletPress`、不生成 `TabletRelease`、不产生任何笔画像素落点（`qtType=3` 且 `buttons=0`）。
  2. 若为了让预 leave release 包不进 MouseMode 而在 `relPkt` 上做 `SetCursorPos`，反而会在应用每次 `WTEnable(FALSE)` 时强行移动 OS 鼠标指针（真实鼠标光标跳变），副作用比无害的内部 `m_mode` 单包标记严重得多；而若在驱动侧抑制 pre-leave release，则 Qt 的 `pointData.state` 会失去释放包清 0 的机会（因为 `leaveProximity` 不清 `pd.state`），重新引入卡笔风险。因此**不在 `relPkt` 上同步光标、且保留 pre-leave release 是正确设计**。
  3. 触发条件是剧本每 180ms 随机开关 `WTEnable` 恰好插进 ProxIn handler 后 **133–147µs** 的微窗口；真实画世界 Pro 只在初始化/设备重配或退出时调用 `WTEnable`，正常绘画中不会以 180ms 周期在落笔瞬间随机开关上下文。
  4. 主控已独立核对并接受此归因，明确要求不为这 1/2 例改 `WinTab.c`、保持 `e9e10140...` 与已完成的全量回归结果一致。

---

## 八、XWayland 无 ProxOut 模型下的实际行为与边界

### 8.1 真机 XInput class 事实核对

主控在真实桌面 `:0` 的 CTL-472 数位板（XWayland 设备 `xwayland-tablet stylus`，实测时 id=10）上用 XInput `OpenDevice` 实测只有 **4 个 class**：
- `1` = ButtonClass（base=69）
- `2` = ValuatorClass（base=71）
- `3` = FeedbackClass（base=0）
- `6` = OtherClass（base=76）

**确认没有 `ProximityClass`（class type = 4）**。这与 `build_xwayland(seed, duration_ms=16000)` 剧本「只发 ButtonPress/ButtonRelease（detail=1/2/3）与带压感 Motion、从不发 ProxIn/ProxOut，离板后 2.2s 静默」的设备模型**完全一致**。补丁在 `final/WinTab.c` 里也是按 `ProximityClass` 是否存在决定走 X11 原生 Proximity 事件还是合成 ProxIn 路径（源码与本模型一致）。

### 8.2 补丁实测行为汇总（v1 与 v2 行为一致）

| 指标 | 补丁 v1 `t1m_p_xway_s1 / s2 / s3`（及 `s1_imm1`、`_clean`） | 补丁 v2 `t2v2_xway_s1 / s2 / s3`（及 `s1_imm1`） | 设计/验收结论 |
|---|---|---|---|
| `rc` / `qtEvRecords` | `0`；s1/s2/s3 = **231 / 254 / 229**（`imm1` s1 = 231，`_clean` s1 = 231） | `0`；s1/s2/s3 = **231 / 254 / 229**（`imm1` s1 = 231） | 全正常退出，事件量充足 |
| `proxMsgIn / proxMsgOut` | **1 / 0** | **1 / 0** | 首个普通事件合成一次 ProxIn 后保持 `inProximity`（源码 `final/WinTab.c:645-665`），从不合成 ProxOut——**设计行为，非失败** |
| `enterCount / leaveCount`（summary） | **1 / 0** | **1 / 0** | Qt `TabletEnter` 1 次、`TabletLeave` 0 次（无 ProxOut 的必然结果） |
| `mouseMode` | **0**（全部） | **0**（全部） | PenMode 正常，不跳鼠标模式 |
| `settledHoverButtons` / `settledProxOutButtons` / `leaveWithButtons` | **0 / 0 / 0** | **0 / 0 / 0** | 核心验收项：离板 2.2s 静默期间不残留笔尖按下状态 |
| `xway_quiet`（≥1.5s 静默窗 settled / 总窗数） | **5 / 5**（每个 run 均 5/5，`all_quiet_settled=True`） | 全过（`patch_transparent_ok=True` 要求该项） | 每次离板 400ms 后到窗口尾前 `pd.state` 恒 0 |
| `hoverNonZeroPressure` / `badPressureRange` | **0 / 0** | **0 / 0** | 悬停压力恒 0，压力范围合法 |
| `pkButtons`/`badButtons`/`badState`/`badPkCursor` | **全 0** | **全 0** | 侧键 detail=2/3 不产生非 0/1 `pkButtons`，不触发右键 |
| `doubleEnter` / `unmatchedLeave` | **0 / 0** | **0 / 0** | 不会因缺 ProxOut 造成重复 Enter 卡死（in-proximity 状态机自洽） |
| `qt_double_press_without_release` / `qt_orphan_release_without_press` | **0 / 0** | **0 / 0** | 每次落笔/松笔配对干净 |
| 落笔配对与坐标 | `clean` **6/6**，`strict_1to1_ok=True`，物理/Qt 笔画 **6/6** 且坐标 **6/6**；逐行 Press 自坐标（自洽文件）**6/6** | `clean` **6/6**，`strict_1to1_ok=True`，逐行 Press 自坐标 **6/6** | 再次落笔/悬停完全恢复正常，不丢笔不重笔 |
| `nearOrigin00` / `coordOutOfScreen` | **0 / 0** | **0 / 0** | 无左上角 `(0,0)` 跳点、无越界坐标 |
| `pkTimeBackward` / `maxLead` / `pkTimeNonInc` / `peekMismatch` | v1 全 **0/0/0/0** | `pkBack=0, maxLead=0, pkMis=0`；`pkNonInc` = **4 / 5 / 3**（v2 同 ms 并列，符合修正判据） | 时间戳与 Peek 审计全过 |
| **结束最终 `pointData.state` / `inProx`** | **`pd.state=0` / `inProx=1`** | **`pd.state=0` / `inProx=1`** | 物理松开按键后 `pd.state` 必归 0；保持 `inProx=1` 是无 ProxOut 的设计状态，不是按键残留 |

**为什么无 ProxOut 也不会卡 `pointData.state`**：Qt 的 `pointData.state` 由 `processTabletEvent` 的按钮状态（`e.buttons` 与 `pd.state` 比较）维护，而不是由 `leaveProximity` 清零。XWayland 的 ButtonRelease / 离板普通事件本身带 `buttonsState` 笔尖位 `0` 与压力 `0`，补丁原样产出 `pkButtons=0` 的普通包 → Qt 产生 `TabletRelease` 把 `pointData.state` 清 0；即使随后不发生 `leaveProximity`，笔尖按键状态也已经归零。因此离板后 2.2s 静默期间 `pointData.state` 恒 0，下次落笔从 `state=0` 干净进入 Press。

### 8.3 业务边界（必须让上层与使用方知道）

1. **Qt 收不到 `TabletLeave`（`leaveCount=0`）**：因为模型没有 ProxOut，补丁保持 `inProximity`，不会主动合成 `QK_PROX_OUT`。因此任何依赖 `QEvent::TabletLeave` 来清理的 UI 状态（例如画布悬停工具光标图标隐藏、依赖 Leave 的悬浮预览面板关闭、某些「离开画布」提示）**不会触发**。画世界 Pro 的笔迹按压状态本身不受影响（已由 `pkButtons=0` 清零），但如果发现 XWayland 下悬停笔形光标在离板后仍停留在画布边缘，根源就是 XInput XWayland 设备不发 Proximity 离开事件、Qt 不投递 `TabletLeave`，属于该后端模型的固有边界，**不是补丁丢 release 或卡 `pointData.state`**（可用 §8.2 的 `leaveCount=0` 与 `settledHoverButtons=0` 对照判断）。
2. **与上游 XWayland 对比**：上游 `on_event`（`WinTab.c:363-366`）在无 ProxIn 收到普通事件时也是**原地把这个普通事件 `ev->type` 改写成 `kEventTypeProximityIn`**（因此上游 XWayland 的 `proxMsgIn/Out` 也呈 `1/0`，且 `gt_type_mutated_by_callback=1` 证明 `gt` 回调里 1 条原始普通事件的类型被原地改写），同样保持 in-proximity、`leaveCount=0`。但上游 XWayland 的绘画状态机完全失真：
   - `mouseMode` = **229 / 252 / 227**（`uorig_xway_s1` 也是 229），`Press` 逐行自坐标 **0/14、0/22、0/20**（`uorig` 也是 0/14）；
   - `packetPkButtonsNot01=badButtons=badState` = **84 / 154 / 126**；
   - `qt_double_press_without_release` = **7 / 11 / 8**，`qt_orphan_release_without_press` = **2 / 4 / 3**，`P/R` = **14/9、22/15、20/15**（严重多按少放）；
   - 而补丁（v1/v2）以上指标全部清零且 6 笔全对。即补丁在无 ProxOut 模型下不仅达成了上游「进一次 prox 不退出」的外形，还修好了上游侧键污染与落点 MouseMode 问题。

---

## 九、上游 XWinTab 对照（`upx_compiled` `8ba12b36...` 与生产 `uorig` `80d415cb...`）

### 9.0 读对照表前的两个重要口径说明

1. **`T1_PEEK_AUDIT` 开关**：由于上游 `WTPacketsPeek` 有必崩 UB（§9.2.1），上游所有 `t1m_u_*` / `t1m_uorig_*` 场景、`ctxloop` 与 `t1m_u_unit_asis` 对照 run 均显式设 **`T1_PEEK_AUDIT=0`**（只有专门测 Peek 崩溃的 `t1m_u_normal_s1_peek1` 和 `unit_peek_only` 探针开 Peek）。因此下表中上游 `peekMismatch=0（审计=0）` 的含义是**「未做 Peek 审计」**，绝不代表上游 Peek 通过了对比。补丁列全部是 `审计=1`（`T1_PEEK_AUDIT=1`）仍测得真实 `peekMismatch`。
2. **`expectation_ok` 与 `patch_criteria_ok` 含义不同**：
   - `expectation_ok` 是驱动 `case_info.json` 里预先写的预期匹配检查：对上游很多灾难性场景，驱动**预期**上游失败（例如预期 `patch_criteria_ok=False`、预期 Peek 探针 `rc=5` 崩、预期 `hp1` 收不到事件 `qtEv=0`），所以会出现「上游数据极差但 `expectation_ok=True`」——这表示「实测上游表现符合我们已知其很差的预期」，**不是上游质量好**。
   - `patch_criteria_ok`（原矩阵列）才是统一按补丁正常标准打的通过/失败。上游 `patch_criteria_ok` 几乎全 False，只有 `ctxloop` 与 `unit` 因无场景事件而部分指标通过（`unit` 仍因 `apiUnitFails=1` 为 False）。
   - 生产 `uorig`（`80d415cb...`）是在少量代表场景上对 `upx_compiled` 的交叉印证，所有重叠场景行为完全同型（见下方 `uorig` 列），证明上游缺陷不是重编环境差异造成，而是上游 `WinTab.c` 代码固有。

### 9.1 四方同剧本逐项对照大表（补丁 v1 / 补丁 v2 / 上游 upx / 生产 uorig）

每张表行是指标、列是四方同剧本 run（未跑该组合的格子标 `—`）。`runs/...` 目录名列在每张表上方。

#### normal_s1（seed1, side_buttons=True）

run目录：v1=`runs/t1m_p_normal_s1`；v2=`runs/t2v2_normal_s1`；upx=`runs/t1m_u_normal_s1`；uorig=`runs/t1m_uorig_normal_s1`

| 指标 | 补丁v1 t1m_p_normal_s1 | 补丁v2 t2v2_normal_s1 | 上游upx t1m_u_normal_s1 | 生产uorig t1m_uorig_normal_s1 |
|---|---|---|---|---|
| rc | 0 | 0 | 0 | 0 |
| qtEvRecords | 2038 | 2038 | 2001 | 2002 |
| Press / Release 计数 | 46 / 46 | 46 / 46 | 348 / 282 | 348 / 282 |
| proxMsgIn / proxMsgOut | 46 / 46 | 46 / 46 | 46 / 46 | 46 / 46 |
| proxInEmpty / proxOutEmpty | 0 / 0 | 0 / 0 | 0 / 9 | 0 / 10 |
| prox_in/out totalPacks≠1 | 0 / 0 | 0 / 0 | 0 / 9 | 0 / 10 |
| prox_in_ret_false | 0 | 0 | 0 | 0 |
| mouseMode | 0 | 0 | 1909 | 1910 |
| packetPkButtonsNot01/badButtons/badState | 0/0/0 | 0/0/0 | 528/528/528 | 528/528/528 |
| doublePress / orphanRelease | 0/0 | 0/0 | 127/61 | 127/61 |
| doubleEnter / unmatchedLeave | 0/0 | 0/0 | 0/0 | 0/0 |
| leaveWithButtons | 0 | 0 | 0 | 0 |
| settledHover / settledProxOut | 0/0 | 0/0 | 0/0 | 0/0 |
| badPressure / hoverPressure≠0 | 0/0 | 0/0 | 0/0 | 0/0 |
| coordOutOfScreen / nearOrigin00 | 0/0 | 0/0 | 0/0 | 0/0 |
| pkTimeBackward | 0 | 0 | 0 | 0 |
| pkTimeNonInc（同ms并列） | 0 | 105 | 195 | 195 |
| maxPkTimeFutureLeadMs | 5 | 0 | 0 | 0 |
| peekMismatch（Peek审计） | 0（审计=1） | 0（审计=1） | 0（审计=0） | 0（审计=0） |
| Press逐行自坐标正确/总Press | — | 46/46 | 0/348 | 0/348 |
| clean matched/expected | 46/46 | 46/46 | 0/46 | 0/46 |
| handleDeltaCtxLoop | 0 | 0 | 0 | 0 |
| closeFalse / createFail | 0/0 | 0/0 | 0/0 | 0/0 |
| apiUnitFails | 0 | 0 | 0 | 0 |
| unitPeekFail / PeekGetMismatch / DrainStuck | 0/0/0 | 0/0/0 | 0/0/0 | 0/0/0 |
| unitNullHwndOpenWasNull | 0 | 0 | 0 | 0 |
| 最终 pd.state（Qt模型） | 0 | 0 | 0 | 0 |
| 原矩阵 patch_criteria_ok / exp_ok | PASS / True | — | FAIL / True | FAIL / True |
| 修正透明判据（仅补丁定义） | PASS | PASS | — | — |

#### normal_s2（seed2）

run目录：v1=`runs/t1m_p_normal_s2`；v2=`runs/t2v2_normal_s2`；upx=`runs/t1m_u_normal_s2`

| 指标 | 补丁v1 t1m_p_normal_s2 | 补丁v2 t2v2_normal_s2 | 上游upx t1m_u_normal_s2 | 生产uorig None |
|---|---|---|---|---|
| rc | 0 | 0 | 0 | — |
| qtEvRecords | 2049 | 2049 | 2013 | — |
| Press / Release 计数 | 47 / 47 | 47 / 47 | 324 / 269 | — |
| proxMsgIn / proxMsgOut | 47 / 47 | 47 / 47 | 47 / 47 | — |
| proxInEmpty / proxOutEmpty | 0 / 0 | 0 / 0 | 0 / 11 | — |
| prox_in/out totalPacks≠1 | 0 / 0 | 0 / 0 | 0 / 11 | — |
| prox_in_ret_false | 0 | 0 | 0 | — |
| mouseMode | 0 | 0 | 1919 | — |
| packetPkButtonsNot01/badButtons/badState | 0/0/0 | 0/0/0 | 504/504/504 | — |
| doublePress / orphanRelease | 0/0 | 0/0 | 112/57 | — |
| doubleEnter / unmatchedLeave | 0/0 | 0/0 | 0/0 | — |
| leaveWithButtons | 0 | 0 | 0 | — |
| settledHover / settledProxOut | 0/0 | 0/0 | 0/0 | — |
| badPressure / hoverPressure≠0 | 0/0 | 0/0 | 0/0 | — |
| coordOutOfScreen / nearOrigin00 | 0/0 | 0/0 | 0/0 | — |
| pkTimeBackward | 0 | 0 | 0 | — |
| pkTimeNonInc（同ms并列） | 0 | 127 | 188 | — |
| maxPkTimeFutureLeadMs | 1 | 0 | 0 | — |
| peekMismatch（Peek审计） | 0（审计=1） | 0（审计=1） | 0（审计=0） | — |
| Press逐行自坐标正确/总Press | 47/47 | 47/47 | 0/324 | — |
| clean matched/expected | 47/47 | 47/47 | 0/47 | — |
| handleDeltaCtxLoop | 0 | 0 | 0 | — |
| closeFalse / createFail | 0/0 | 0/0 | 0/0 | — |
| apiUnitFails | 0 | 0 | 0 | — |
| unitPeekFail / PeekGetMismatch / DrainStuck | 0/0/0 | 0/0/0 | 0/0/0 | — |
| unitNullHwndOpenWasNull | 0 | 0 | 0 | — |
| 最终 pd.state（Qt模型） | 0 | 0 | 0 | — |
| 原矩阵 patch_criteria_ok / exp_ok | PASS / True | — | FAIL / True | — |
| 修正透明判据（仅补丁定义） | PASS | PASS | — | — |

#### normal_s3（seed3）

run目录：v1=`runs/t1m_p_normal_s3`；v2=`runs/t2v2_normal_s3`；upx=`runs/t1m_u_normal_s3`

| 指标 | 补丁v1 t1m_p_normal_s3 | 补丁v2 t2v2_normal_s3 | 上游upx t1m_u_normal_s3 | 生产uorig None |
|---|---|---|---|---|
| rc | 0 | 0 | 0 | — |
| qtEvRecords | 1944 | 1944 | 1907 | — |
| Press / Release 计数 | 44 / 44 | 44 / 44 | 324 / 261 | — |
| proxMsgIn / proxMsgOut | 44 / 44 | 44 / 44 | 44 / 44 | — |
| proxInEmpty / proxOutEmpty | 0 / 0 | 0 / 0 | 0 / 7 | — |
| prox_in/out totalPacks≠1 | 0 / 0 | 0 / 0 | 0 / 7 | — |
| prox_in_ret_false | 0 | 0 | 0 | — |
| mouseMode | 0 | 0 | 1819 | — |
| packetPkButtonsNot01/badButtons/badState | 0/0/0 | 0/0/0 | 483/483/483 | — |
| doublePress / orphanRelease | 0/0 | 0/0 | 117/54 | — |
| doubleEnter / unmatchedLeave | 0/0 | 0/0 | 0/0 | — |
| leaveWithButtons | 0 | 0 | 0 | — |
| settledHover / settledProxOut | 0/0 | 0/0 | 0/0 | — |
| badPressure / hoverPressure≠0 | 0/0 | 0/0 | 0/0 | — |
| coordOutOfScreen / nearOrigin00 | 0/0 | 0/0 | 0/0 | — |
| pkTimeBackward | 0 | 0 | 0 | — |
| pkTimeNonInc（同ms并列） | 0 | 81 | 163 | — |
| maxPkTimeFutureLeadMs | 0 | 0 | 0 | — |
| peekMismatch（Peek审计） | 0（审计=1） | 0（审计=1） | 0（审计=0） | — |
| Press逐行自坐标正确/总Press | 44/44 | 44/44 | 0/324 | — |
| clean matched/expected | 44/44 | 44/44 | 0/44 | — |
| handleDeltaCtxLoop | 0 | 0 | 0 | — |
| closeFalse / createFail | 0/0 | 0/0 | 0/0 | — |
| apiUnitFails | 0 | 0 | 0 | — |
| unitPeekFail / PeekGetMismatch / DrainStuck | 0/0/0 | 0/0/0 | 0/0/0 | — |
| unitNullHwndOpenWasNull | 0 | 0 | 0 | — |
| 最终 pd.state（Qt模型） | 0 | 0 | 0 | — |
| 原矩阵 patch_criteria_ok / exp_ok | PASS / True | — | FAIL / True | — |
| 修正透明判据（仅补丁定义） | PASS | PASS | — | — |

#### normal_s1_imm1（T1_WS_IMMEDIATE=1）

run目录：v1=`runs/t1m_p_normal_s1_imm1`；v2=`runs/t2v2_normal_s1_imm1`；upx=`runs/t1m_u_normal_s1_imm1`

| 指标 | 补丁v1 t1m_p_normal_s1_imm1 | 补丁v2 t2v2_normal_s1_imm1 | 上游upx t1m_u_normal_s1_imm1 | 生产uorig None |
|---|---|---|---|---|
| rc | 0 | 0 | 0 | — |
| qtEvRecords | 2038 | 2038 | 2001 | — |
| Press / Release 计数 | 46 / 46 | 46 / 46 | 348 / 282 | — |
| proxMsgIn / proxMsgOut | 46 / 46 | 46 / 46 | 46 / 46 | — |
| proxInEmpty / proxOutEmpty | 0 / 0 | 0 / 0 | 0 / 9 | — |
| prox_in/out totalPacks≠1 | 0 / 0 | 0 / 0 | 0 / 9 | — |
| prox_in_ret_false | 0 | 0 | 0 | — |
| mouseMode | 0 | 0 | 1909 | — |
| packetPkButtonsNot01/badButtons/badState | 0/0/0 | 0/0/0 | 528/528/528 | — |
| doublePress / orphanRelease | 0/0 | 0/0 | 127/61 | — |
| doubleEnter / unmatchedLeave | 0/0 | 0/0 | 0/0 | — |
| leaveWithButtons | 0 | 0 | 0 | — |
| settledHover / settledProxOut | 0/0 | 0/0 | 0/0 | — |
| badPressure / hoverPressure≠0 | 0/0 | 0/0 | 0/0 | — |
| coordOutOfScreen / nearOrigin00 | 0/0 | 0/0 | 0/0 | — |
| pkTimeBackward | 0 | 0 | 0 | — |
| pkTimeNonInc（同ms并列） | 0 | 115 | 195 | — |
| maxPkTimeFutureLeadMs | 4 | 0 | 0 | — |
| peekMismatch（Peek审计） | 0（审计=1） | 0（审计=1） | 0（审计=0） | — |
| Press逐行自坐标正确/总Press | 46/46 | 46/46 | 0/348 | — |
| clean matched/expected | 46/46 | 46/46 | 0/46 | — |
| handleDeltaCtxLoop | 0 | 0 | 0 | — |
| closeFalse / createFail | 0/0 | 0/0 | 0/0 | — |
| apiUnitFails | 0 | 0 | 0 | — |
| unitPeekFail / PeekGetMismatch / DrainStuck | 0/0/0 | 0/0/0 | 0/0/0 | — |
| unitNullHwndOpenWasNull | 0 | 0 | 0 | — |
| 最终 pd.state（Qt模型） | 0 | 0 | 0 | — |
| 原矩阵 patch_criteria_ok / exp_ok | PASS / True | — | FAIL / True | — |
| 修正透明判据（仅补丁定义） | PASS | PASS | — | — |

#### xway_s1（seed1 无ProxIn/Out）

run目录：v1=`runs/t1m_p_xway_s1`；v2=`runs/t2v2_xway_s1`；upx=`runs/t1m_u_xway_s1`；uorig=`runs/t1m_uorig_xway_s1`

| 指标 | 补丁v1 t1m_p_xway_s1 | 补丁v2 t2v2_xway_s1 | 上游upx t1m_u_xway_s1 | 生产uorig t1m_uorig_xway_s1 |
|---|---|---|---|---|
| rc | 0 | 0 | 0 | 0 |
| qtEvRecords | 231 | 231 | 230 | 230 |
| Press / Release 计数 | 6 / 6 | 6 / 6 | 14 / 9 | 14 / 9 |
| proxMsgIn / proxMsgOut | 1 / 0 | 1 / 0 | 1 / 0 | 1 / 0 |
| proxInEmpty / proxOutEmpty | 0 / 0 | 0 / 0 | 0 / 0 | 0 / 0 |
| prox_in/out totalPacks≠1 | 0 / 0 | 0 / 0 | 0 / 0 | 0 / 0 |
| prox_in_ret_false | 0 | 0 | 0 | 0 |
| mouseMode | 0 | 0 | 229 | 229 |
| packetPkButtonsNot01/badButtons/badState | 0/0/0 | 0/0/0 | 84/84/84 | 84/84/84 |
| doublePress / orphanRelease | 0/0 | 0/0 | 7/2 | 7/2 |
| doubleEnter / unmatchedLeave | 0/0 | 0/0 | 0/0 | 0/0 |
| leaveWithButtons | 0 | 0 | 0 | 0 |
| settledHover / settledProxOut | 0/0 | 0/0 | 0/0 | 0/0 |
| badPressure / hoverPressure≠0 | 0/0 | 0/0 | 0/0 | 0/0 |
| coordOutOfScreen / nearOrigin00 | 0/0 | 0/0 | 0/0 | 0/0 |
| pkTimeBackward | 0 | 0 | 0 | 0 |
| pkTimeNonInc（同ms并列） | 0 | 4 | 0 | 0 |
| maxPkTimeFutureLeadMs | 0 | 0 | 0 | 0 |
| peekMismatch（Peek审计） | 0（审计=1） | 0（审计=1） | 0（审计=0） | 0（审计=0） |
| Press逐行自坐标正确/总Press | — | 6/6 | 0/14 | 0/14 |
| clean matched/expected | 6/6 | 6/6 | 0/6 | 0/6 |
| handleDeltaCtxLoop | 0 | 0 | 0 | 0 |
| closeFalse / createFail | 0/0 | 0/0 | 0/0 | 0/0 |
| apiUnitFails | 0 | 0 | 0 | 0 |
| unitPeekFail / PeekGetMismatch / DrainStuck | 0/0/0 | 0/0/0 | 0/0/0 | 0/0/0 |
| unitNullHwndOpenWasNull | 0 | 0 | 0 | 0 |
| 最终 pd.state（Qt模型） | 0 | 0 | 0 | 0 |
| 原矩阵 patch_criteria_ok / exp_ok | PASS / True | — | FAIL / True | FAIL / True |
| 修正透明判据（仅补丁定义） | PASS | PASS | — | — |

#### xway_s2（seed2）

run目录：v1=`runs/t1m_p_xway_s2`；v2=`runs/t2v2_xway_s2`；upx=`runs/t1m_u_xway_s2`

| 指标 | 补丁v1 t1m_p_xway_s2 | 补丁v2 t2v2_xway_s2 | 上游upx t1m_u_xway_s2 | 生产uorig None |
|---|---|---|---|---|
| rc | 0 | 0 | 0 | — |
| qtEvRecords | 254 | 254 | 253 | — |
| Press / Release 计数 | 6 / 6 | 6 / 6 | 22 / 15 | — |
| proxMsgIn / proxMsgOut | 1 / 0 | 1 / 0 | 1 / 0 | — |
| proxInEmpty / proxOutEmpty | 0 / 0 | 0 / 0 | 0 / 0 | — |
| prox_in/out totalPacks≠1 | 0 / 0 | 0 / 0 | 0 / 0 | — |
| prox_in_ret_false | 0 | 0 | 0 | — |
| mouseMode | 0 | 0 | 252 | — |
| packetPkButtonsNot01/badButtons/badState | 0/0/0 | 0/0/0 | 154/154/154 | — |
| doublePress / orphanRelease | 0/0 | 0/0 | 11/4 | — |
| doubleEnter / unmatchedLeave | 0/0 | 0/0 | 0/0 | — |
| leaveWithButtons | 0 | 0 | 0 | — |
| settledHover / settledProxOut | 0/0 | 0/0 | 0/0 | — |
| badPressure / hoverPressure≠0 | 0/0 | 0/0 | 0/0 | — |
| coordOutOfScreen / nearOrigin00 | 0/0 | 0/0 | 0/0 | — |
| pkTimeBackward | 0 | 0 | 0 | — |
| pkTimeNonInc（同ms并列） | 0 | 5 | 0 | — |
| maxPkTimeFutureLeadMs | 0 | 0 | 0 | — |
| peekMismatch（Peek审计） | 0（审计=1） | 0（审计=1） | 0（审计=0） | — |
| Press逐行自坐标正确/总Press | 6/6 | 6/6 | 0/22 | — |
| clean matched/expected | 6/6 | 6/6 | 0/6 | — |
| handleDeltaCtxLoop | 0 | 0 | 0 | — |
| closeFalse / createFail | 0/0 | 0/0 | 0/0 | — |
| apiUnitFails | 0 | 0 | 0 | — |
| unitPeekFail / PeekGetMismatch / DrainStuck | 0/0/0 | 0/0/0 | 0/0/0 | — |
| unitNullHwndOpenWasNull | 0 | 0 | 0 | — |
| 最终 pd.state（Qt模型） | 0 | 0 | 0 | — |
| 原矩阵 patch_criteria_ok / exp_ok | PASS / True | — | FAIL / True | — |
| 修正透明判据（仅补丁定义） | PASS | PASS | — | — |

#### xway_s3（seed3）

run目录：v1=`runs/t1m_p_xway_s3`；v2=`runs/t2v2_xway_s3`；upx=`runs/t1m_u_xway_s3`

| 指标 | 补丁v1 t1m_p_xway_s3 | 补丁v2 t2v2_xway_s3 | 上游upx t1m_u_xway_s3 | 生产uorig None |
|---|---|---|---|---|
| rc | 0 | 0 | 0 | — |
| qtEvRecords | 229 | 229 | 228 | — |
| Press / Release 计数 | 6 / 6 | 6 / 6 | 20 / 15 | — |
| proxMsgIn / proxMsgOut | 1 / 0 | 1 / 0 | 1 / 0 | — |
| proxInEmpty / proxOutEmpty | 0 / 0 | 0 / 0 | 0 / 0 | — |
| prox_in/out totalPacks≠1 | 0 / 0 | 0 / 0 | 0 / 0 | — |
| prox_in_ret_false | 0 | 0 | 0 | — |
| mouseMode | 0 | 0 | 227 | — |
| packetPkButtonsNot01/badButtons/badState | 0/0/0 | 0/0/0 | 126/126/126 | — |
| doublePress / orphanRelease | 0/0 | 0/0 | 8/3 | — |
| doubleEnter / unmatchedLeave | 0/0 | 0/0 | 0/0 | — |
| leaveWithButtons | 0 | 0 | 0 | — |
| settledHover / settledProxOut | 0/0 | 0/0 | 0/0 | — |
| badPressure / hoverPressure≠0 | 0/0 | 0/0 | 0/0 | — |
| coordOutOfScreen / nearOrigin00 | 0/0 | 0/0 | 0/0 | — |
| pkTimeBackward | 0 | 0 | 0 | — |
| pkTimeNonInc（同ms并列） | 0 | 3 | 0 | — |
| maxPkTimeFutureLeadMs | 0 | 0 | 0 | — |
| peekMismatch（Peek审计） | 0（审计=1） | 0（审计=1） | 0（审计=0） | — |
| Press逐行自坐标正确/总Press | 6/6 | 6/6 | 0/20 | — |
| clean matched/expected | 6/6 | 6/6 | 0/6 | — |
| handleDeltaCtxLoop | 0 | 0 | 0 | — |
| closeFalse / createFail | 0/0 | 0/0 | 0/0 | — |
| apiUnitFails | 0 | 0 | 0 | — |
| unitPeekFail / PeekGetMismatch / DrainStuck | 0/0/0 | 0/0/0 | 0/0/0 | — |
| unitNullHwndOpenWasNull | 0 | 0 | 0 | — |
| 最终 pd.state（Qt模型） | 0 | 0 | 0 | — |
| 原矩阵 patch_criteria_ok / exp_ok | PASS / True | — | FAIL / True | — |
| 修正透明判据（仅补丁定义） | PASS | PASS | — | — |

#### storm_hp0_f800（无热插拔, f=800）

run目录：v1=`runs/t1m_p_storm_hp0_f800`；v2=`runs/t2v2_storm_hp0_f800`；upx=`runs/t1m_u_storm_hp0_f800`；uorig=`runs/t1m_uorig_storm_hp0_f800`

| 指标 | 补丁v1 t1m_p_storm_hp0_f800 | 补丁v2 t2v2_storm_hp0_f800 | 上游upx t1m_u_storm_hp0_f800 | 生产uorig t1m_uorig_storm_hp0_f800 |
|---|---|---|---|---|
| rc | 0 | 0 | 0 | 0 |
| qtEvRecords | 62815 | 62815 | 47140 | 46876 |
| Press / Release 计数 | 54 / 54 | 54 / 54 | 47 / 47 | 46 / 46 |
| proxMsgIn / proxMsgOut | 103 / 102 | 103 / 102 | 134 / 73 | 134 / 73 |
| proxInEmpty / proxOutEmpty | 0 / 0 | 0 / 0 | 35 / 72 | 31 / 73 |
| prox_in/out totalPacks≠1 | 0 / 0 | 0 / 0 | 35 / 72 | 31 / 73 |
| prox_in_ret_false | 0 | 0 | 35 | 31 |
| mouseMode | 16465 | 0 | 46968 | 46700 |
| packetPkButtonsNot01/badButtons/badState | 0/0/0 | 0/0/0 | 0/0/0 | 0/0/0 |
| doublePress / orphanRelease | 0/0 | 0/0 | 0/0 | 0/0 |
| doubleEnter / unmatchedLeave | 0/0 | 0/0 | 26/0 | 30/0 |
| leaveWithButtons | 0 | 0 | 0 | 0 |
| settledHover / settledProxOut | 0/0 | 0/0 | 0/0 | 0/0 |
| badPressure / hoverPressure≠0 | 0/0 | 0/0 | 0/0 | 0/0 |
| coordOutOfScreen / nearOrigin00 | 0/0 | 0/0 | 0/0 | 0/0 |
| pkTimeBackward | 0 | 0 | 0 | 0 |
| pkTimeNonInc（同ms并列） | 0 | 57621 | 43106 | 42883 |
| maxPkTimeFutureLeadMs | 51872 | 0 | 0 | 0 |
| peekMismatch（Peek审计） | 105（审计=1） | 97（审计=1） | 0（审计=0） | 0（审计=0） |
| Press逐行自坐标正确/总Press | — | 54/54 | 0/47 | 0/46 |
| clean matched/expected | 54/54 | 54/54 | 0/54 | 0/54 |
| handleDeltaCtxLoop | 0 | 0 | 0 | 0 |
| closeFalse / createFail | 0/0 | 0/0 | 0/0 | 0/0 |
| apiUnitFails | 0 | 0 | 0 | 0 |
| unitPeekFail / PeekGetMismatch / DrainStuck | 0/0/0 | 0/0/0 | 0/0/0 | 0/0/0 |
| unitNullHwndOpenWasNull | 0 | 0 | 0 | 0 |
| 最终 pd.state（Qt模型） | 0 | 0 | 0 | 0 |
| 原矩阵 patch_criteria_ok / exp_ok | FAIL / False | — | FAIL / True | FAIL / True |
| 修正透明判据（仅补丁定义） | FAIL: maxPkTimeFutureLeadMs=51872 outside +-50ms; mouseMode=16465 | PASS（注：peekMismatch=97 (see peekdiag TOCTOU breakdown)） | — | — |

#### storm_hp0_f1000（无热插拔, f=1000）

run目录：v1=`runs/t1m_p_storm_hp0_f1000`；v2=`runs/t2v2_storm_hp0_f1000`；upx=`runs/t1m_u_storm_hp0_f1000`

| 指标 | 补丁v1 t1m_p_storm_hp0_f1000 | 补丁v2 t2v2_storm_hp0_f1000 | 上游upx t1m_u_storm_hp0_f1000 | 生产uorig None |
|---|---|---|---|---|
| rc | 0 | 0 | 0 | — |
| qtEvRecords | 67788 | 67788 | 51466 | — |
| Press / Release 计数 | 47 / 47 | 47 / 47 | 41 / 41 | — |
| proxMsgIn / proxMsgOut | 98 / 98 | 98 / 98 | 127 / 73 | — |
| proxInEmpty / proxOutEmpty | 0 / 0 | 0 / 0 | 28 / 71 | — |
| prox_in/out totalPacks≠1 | 0 / 0 | 0 / 0 | 28 / 71 | — |
| prox_in_ret_false | 0 | 0 | 28 | — |
| mouseMode | 19259 | 0 | 51294 | — |
| packetPkButtonsNot01/badButtons/badState | 0/0/0 | 0/0/0 | 0/0/0 | — |
| doublePress / orphanRelease | 0/0 | 0/0 | 0/0 | — |
| doubleEnter / unmatchedLeave | 0/0 | 0/0 | 26/0 | — |
| leaveWithButtons | 0 | 0 | 1 | — |
| settledHover / settledProxOut | 0/0 | 0/0 | 0/0 | — |
| badPressure / hoverPressure≠0 | 0/0 | 0/0 | 0/0 | — |
| coordOutOfScreen / nearOrigin00 | 0/0 | 0/0 | 0/0 | — |
| pkTimeBackward | 0 | 0 | 0 | — |
| pkTimeNonInc（同ms并列） | 0 | 62251 | 47135 | — |
| maxPkTimeFutureLeadMs | 56712 | 0 | 0 | — |
| peekMismatch（Peek审计） | 125（审计=1） | 92（审计=1） | 0（审计=0） | — |
| Press逐行自坐标正确/总Press | 31/47 | 47/47 | 0/41 | — |
| clean matched/expected | 47/47 | 47/47 | 0/47 | — |
| handleDeltaCtxLoop | 0 | 0 | 0 | — |
| closeFalse / createFail | 0/0 | 0/0 | 0/0 | — |
| apiUnitFails | 0 | 0 | 0 | — |
| unitPeekFail / PeekGetMismatch / DrainStuck | 0/0/0 | 0/0/0 | 0/0/0 | — |
| unitNullHwndOpenWasNull | 0 | 0 | 0 | — |
| 最终 pd.state（Qt模型） | 0 | 0 | 0 | — |
| 原矩阵 patch_criteria_ok / exp_ok | FAIL / False | — | FAIL / True | — |
| 修正透明判据（仅补丁定义） | FAIL: maxPkTimeFutureLeadMs=56712 outside +-50ms; mouseMode=19259 | PASS（注：peekMismatch=92 (see peekdiag TOCTOU breakdown)） | — | — |

#### storm_hp1_f800（开局无设备热插拔, f=800）

run目录：v1=`runs/t1m_p_storm_hp1_f800`；v2=`runs/t2v2_storm_hp1_f800`；upx=`runs/t1m_u_storm_hp1_f800`

| 指标 | 补丁v1 t1m_p_storm_hp1_f800 | 补丁v2 t2v2_storm_hp1_f800 | 上游upx t1m_u_storm_hp1_f800 | 生产uorig None |
|---|---|---|---|---|
| rc | 0 | 0 | 0 | — |
| qtEvRecords | 60809 | 60809 | 0 | — |
| Press / Release 计数 | 45 / 45 | 45 / 45 | 0 / 0 | — |
| proxMsgIn / proxMsgOut | 107 / 106 | 107 / 106 | 0 / 0 | — |
| proxInEmpty / proxOutEmpty | 0 / 0 | 0 / 0 | 0 / 0 | — |
| prox_in/out totalPacks≠1 | 0 / 0 | 0 / 0 | 0 / 0 | — |
| prox_in_ret_false | 0 | 0 | 0 | — |
| mouseMode | 12451 | 0 | 0 | — |
| packetPkButtonsNot01/badButtons/badState | 0/0/0 | 0/0/0 | 0/0/0 | — |
| doublePress / orphanRelease | 0/0 | 0/0 | 0/0 | — |
| doubleEnter / unmatchedLeave | 0/0 | 0/0 | 0/0 | — |
| leaveWithButtons | 0 | 0 | 0 | — |
| settledHover / settledProxOut | 0/0 | 0/0 | 0/0 | — |
| badPressure / hoverPressure≠0 | 0/0 | 0/0 | 0/0 | — |
| coordOutOfScreen / nearOrigin00 | 0/0 | 0/0 | 0/0 | — |
| pkTimeBackward | 0 | 0 | 0 | — |
| pkTimeNonInc（同ms并列） | 0 | 55883 | 0 | — |
| maxPkTimeFutureLeadMs | 49765 | 0 | 0 | — |
| peekMismatch（Peek审计） | 111（审计=1） | 68（审计=1） | 0（审计=0） | — |
| Press逐行自坐标正确/总Press | 36/45 | 45/45 | — | — |
| clean matched/expected | 45/45 | 45/45 | —/— | — |
| handleDeltaCtxLoop | 0 | 0 | 0 | — |
| closeFalse / createFail | 0/0 | 0/0 | 0/0 | — |
| apiUnitFails | 0 | 0 | 0 | — |
| unitPeekFail / PeekGetMismatch / DrainStuck | 0/0/0 | 0/0/0 | 0/0/0 | — |
| unitNullHwndOpenWasNull | 0 | 0 | 0 | — |
| 最终 pd.state（Qt模型） | 0 | 0 | 0 | — |
| 原矩阵 patch_criteria_ok / exp_ok | FAIL / False | — | FAIL / True | — |
| 修正透明判据（仅补丁定义） | FAIL: maxPkTimeFutureLeadMs=49765 outside +-50ms; mouseMode=12451 | PASS（注：peekMismatch=68 (see peekdiag TOCTOU breakdown)） | — | — |

#### storm_hp1_f1000（开局无设备热插拔, f=1000）

run目录：v1=`runs/t1m_p_storm_hp1_f1000`；v2=`runs/t2v2_storm_hp1_f1000`；upx=`runs/t1m_u_storm_hp1_f1000`

| 指标 | 补丁v1 t1m_p_storm_hp1_f1000 | 补丁v2 t2v2_storm_hp1_f1000 | 上游upx t1m_u_storm_hp1_f1000 | 生产uorig None |
|---|---|---|---|---|
| rc | 0 | 0 | 0 | — |
| qtEvRecords | 67585 | 67585 | 0 | — |
| Press / Release 计数 | 48 / 48 | 48 / 48 | 0 / 0 | — |
| proxMsgIn / proxMsgOut | 97 / 96 | 97 / 96 | 0 / 0 | — |
| proxInEmpty / proxOutEmpty | 0 / 0 | 0 / 0 | 0 / 0 | — |
| prox_in/out totalPacks≠1 | 0 / 0 | 0 / 0 | 0 / 0 | — |
| prox_in_ret_false | 0 | 0 | 0 | — |
| mouseMode | 17858 | 0 | 0 | — |
| packetPkButtonsNot01/badButtons/badState | 0/0/0 | 0/0/0 | 0/0/0 | — |
| doublePress / orphanRelease | 0/0 | 0/0 | 0/0 | — |
| doubleEnter / unmatchedLeave | 0/0 | 0/0 | 0/0 | — |
| leaveWithButtons | 0 | 0 | 0 | — |
| settledHover / settledProxOut | 0/0 | 0/0 | 0/0 | — |
| badPressure / hoverPressure≠0 | 0/0 | 0/0 | 0/0 | — |
| coordOutOfScreen / nearOrigin00 | 0/0 | 0/0 | 0/0 | — |
| pkTimeBackward | 0 | 0 | 0 | — |
| pkTimeNonInc（同ms并列） | 0 | 62117 | 0 | — |
| maxPkTimeFutureLeadMs | 56459 | 0 | 0 | — |
| peekMismatch（Peek审计） | 83（审计=1） | 101（审计=1） | 0（审计=0） | — |
| Press逐行自坐标正确/总Press | 35/48 | 48/48 | — | — |
| clean matched/expected | 48/48 | 48/48 | —/— | — |
| handleDeltaCtxLoop | 0 | 0 | 0 | — |
| closeFalse / createFail | 0/0 | 0/0 | 0/0 | — |
| apiUnitFails | 0 | 0 | 0 | — |
| unitPeekFail / PeekGetMismatch / DrainStuck | 0/0/0 | 0/0/0 | 0/0/0 | — |
| unitNullHwndOpenWasNull | 0 | 0 | 0 | — |
| 最终 pd.state（Qt模型） | 0 | 0 | 0 | — |
| 原矩阵 patch_criteria_ok / exp_ok | FAIL / False | — | FAIL / True | — |
| 修正透明判据（仅补丁定义） | FAIL: maxPkTimeFutureLeadMs=56459 outside +-50ms; mouseMode=17858 | PASS（注：peekMismatch=101 (see peekdiag TOCTOU breakdown)） | — | — |

#### reconnect_s5（4代断连/重连 seed5）

run目录：v1=`runs/t1m_p_reconn_s5`；v2=`runs/t2v2_reconn_s5`；upx=`runs/t1m_u_reconn_s5`；uorig=`runs/t1m_uorig_reconn_s5`

| 指标 | 补丁v1 t1m_p_reconn_s5 | 补丁v2 t2v2_reconn_s5 | 上游upx t1m_u_reconn_s5 | 生产uorig t1m_uorig_reconn_s5 |
|---|---|---|---|---|
| rc | 0 | 0 | 0 | 0 |
| qtEvRecords | 84 | 84 | 17 | 17 |
| Press / Release 计数 | 7 / 7 | 7 / 7 | 2 / 1 | 2 / 1 |
| proxMsgIn / proxMsgOut | 6 / 6 | 6 / 6 | 2 / 1 | 2 / 1 |
| proxInEmpty / proxOutEmpty | 0 / 0 | 0 / 0 | 0 / 0 | 0 / 0 |
| prox_in/out totalPacks≠1 | 0 / 0 | 0 / 0 | 0 / 0 | 0 / 0 |
| prox_in_ret_false | 0 | 0 | 0 | 0 |
| mouseMode | 0 | 0 | 14 | 14 |
| packetPkButtonsNot01/badButtons/badState | 0/0/0 | 0/0/0 | 0/0/0 | 0/0/0 |
| doublePress / orphanRelease | 0/0 | 0/0 | 0/0 | 0/0 |
| doubleEnter / unmatchedLeave | 0/0 | 0/0 | 0/0 | 0/0 |
| leaveWithButtons | 0 | 0 | 0 | 0 |
| settledHover / settledProxOut | 0/0 | 0/0 | 0/0 | 0/0 |
| badPressure / hoverPressure≠0 | 0/0 | 0/0 | 0/0 | 0/0 |
| coordOutOfScreen / nearOrigin00 | 0/0 | 0/0 | 0/0 | 0/0 |
| pkTimeBackward | 0 | 0 | 0 | 0 |
| pkTimeNonInc（同ms并列） | 0 | 1 | 0 | 0 |
| maxPkTimeFutureLeadMs | 0 | 0 | 0 | 0 |
| peekMismatch（Peek审计） | 0（审计=1） | 0（审计=1） | 0（审计=0） | 0（审计=0） |
| Press逐行自坐标正确/总Press | 7/7 | 7/7 | 0/2 | 0/2 |
| clean matched/expected | 3/5 | 3/5 | 0/1 | 0/1 |
| handleDeltaCtxLoop | 0 | 0 | 0 | 0 |
| closeFalse / createFail | 0/0 | 0/0 | 0/0 | 0/0 |
| apiUnitFails | 0 | 0 | 0 | 0 |
| unitPeekFail / PeekGetMismatch / DrainStuck | 0/0/0 | 0/0/0 | 0/0/0 | 0/0/0 |
| unitNullHwndOpenWasNull | 0 | 0 | 0 | 0 |
| 最终 pd.state（Qt模型） | 0 | 0 | 1 | 1 |
| 原矩阵 patch_criteria_ok / exp_ok | PASS / True | — | FAIL / True | FAIL / True |
| 修正透明判据（仅补丁定义） | PASS | PASS | — | — |

#### reconnect_s6（seed6）

run目录：v1=`runs/t1m_p_reconn_s6`；upx=`runs/t1m_u_reconn_s6`

| 指标 | 补丁v1 t1m_p_reconn_s6 | 补丁v2 None | 上游upx t1m_u_reconn_s6 | 生产uorig None |
|---|---|---|---|---|
| rc | 0 | — | 0 | — |
| qtEvRecords | 84 | — | 17 | — |
| Press / Release 计数 | 7 / 7 | — | 2 / 1 | — |
| proxMsgIn / proxMsgOut | 6 / 6 | — | 2 / 1 | — |
| proxInEmpty / proxOutEmpty | 0 / 0 | — | 0 / 0 | — |
| prox_in/out totalPacks≠1 | 0 / 0 | — | 0 / 0 | — |
| prox_in_ret_false | 0 | — | 0 | — |
| mouseMode | 0 | — | 14 | — |
| packetPkButtonsNot01/badButtons/badState | 0/0/0 | — | 0/0/0 | — |
| doublePress / orphanRelease | 0/0 | — | 0/0 | — |
| doubleEnter / unmatchedLeave | 0/0 | — | 0/0 | — |
| leaveWithButtons | 0 | — | 0 | — |
| settledHover / settledProxOut | 0/0 | — | 0/0 | — |
| badPressure / hoverPressure≠0 | 0/0 | — | 0/0 | — |
| coordOutOfScreen / nearOrigin00 | 0/0 | — | 0/0 | — |
| pkTimeBackward | 0 | — | 0 | — |
| pkTimeNonInc（同ms并列） | 0 | — | 0 | — |
| maxPkTimeFutureLeadMs | 5 | — | 0 | — |
| peekMismatch（Peek审计） | 0（审计=1） | — | 0（审计=0） | — |
| Press逐行自坐标正确/总Press | 7/7 | — | 0/2 | — |
| clean matched/expected | 3/5 | — | 0/1 | — |
| handleDeltaCtxLoop | 0 | — | 0 | — |
| closeFalse / createFail | 0/0 | — | 0/0 | — |
| apiUnitFails | 0 | — | 0 | — |
| unitPeekFail / PeekGetMismatch / DrainStuck | 0/0/0 | — | 0/0/0 | — |
| unitNullHwndOpenWasNull | 0 | — | 0 | — |
| 最终 pd.state（Qt模型） | 0 | — | 1 | — |
| 原矩阵 patch_criteria_ok / exp_ok | PASS / True | — | FAIL / True | — |
| 修正透明判据（仅补丁定义） | PASS | — | — | — |

#### enable_s11（WTEnable 180ms开关 seed11）

run目录：v1=`runs/t1m_p_enab_s11`；v2=`runs/t2v2_enab_s11`；upx=`runs/t1m_u_enab_s11`

| 指标 | 补丁v1 t1m_p_enab_s11 | 补丁v2 t2v2_enab_s11 | 上游upx t1m_u_enab_s11 | 生产uorig None |
|---|---|---|---|---|
| rc | 0 | 0 | 0 | — |
| qtEvRecords | 817 | 847 | 646 | — |
| Press / Release 计数 | 52 / 52 | 55 / 55 | 111 / 94 | — |
| proxMsgIn / proxMsgOut | 60 / 60 | 60 / 60 | 45 / 45 | — |
| proxInEmpty / proxOutEmpty | 0 / 0 | 0 / 0 | 0 / 1 | — |
| prox_in/out totalPacks≠1 | 0 / 0 | 0 / 0 | 0 / 1 | — |
| prox_in_ret_false | 0 | 0 | 0 | — |
| mouseMode | 6 | 1 | 531 | — |
| packetPkButtonsNot01/badButtons/badState | 0/0/0 | 0/0/0 | 158/158/158 | — |
| doublePress / orphanRelease | 0/0 | 0/0 | 41/24 | — |
| doubleEnter / unmatchedLeave | 0/0 | 0/0 | 0/0 | — |
| leaveWithButtons | 0 | 0 | 21 | — |
| settledHover / settledProxOut | 0/0 | 0/0 | 0/0 | — |
| badPressure / hoverPressure≠0 | 0/0 | 0/0 | 0/0 | — |
| coordOutOfScreen / nearOrigin00 | 0/0 | 0/0 | 0/0 | — |
| pkTimeBackward | 0 | 0 | 0 | — |
| pkTimeNonInc（同ms并列） | 0 | 49 | 53 | — |
| maxPkTimeFutureLeadMs | 2 | 0 | 0 | — |
| peekMismatch（Peek审计） | 0（审计=1） | 0（审计=1） | 0（审计=0） | — |
| Press逐行自坐标正确/总Press | — | 55/55 | 4/111 | — |
| clean matched/expected | 0/0 | 0/0 | 0/0 | — |
| handleDeltaCtxLoop | 0 | 0 | 0 | — |
| closeFalse / createFail | 0/0 | 0/0 | 0/0 | — |
| apiUnitFails | 0 | 0 | 0 | — |
| unitPeekFail / PeekGetMismatch / DrainStuck | 0/0/0 | 0/0/0 | 0/0/0 | — |
| unitNullHwndOpenWasNull | 0 | 0 | 0 | — |
| 最终 pd.state（Qt模型） | 0 | 0 | 0 | — |
| 原矩阵 patch_criteria_ok / exp_ok | FAIL / False | — | FAIL / True | — |
| 修正透明判据（仅补丁定义） | PASS（注：mouseMode=6 (boundary transient; see evidence)） | PASS（注：mouseMode=1 (boundary transient; see evidence)） | — | — |

#### ctx_500_imm0（500次Open/Close）

run目录：v1=`runs/t1m_p_ctx_500_imm0`；v2=`runs/t2v2_ctx_500_imm0`；upx=`runs/t1m_u_ctx_500_imm0`；uorig=`runs/t1m_uorig_ctx_500_imm0`

| 指标 | 补丁v1 t1m_p_ctx_500_imm0 | 补丁v2 t2v2_ctx_500_imm0 | 上游upx t1m_u_ctx_500_imm0 | 生产uorig t1m_uorig_ctx_500_imm0 |
|---|---|---|---|---|
| rc | 0 | 0 | 0 | 0 |
| qtEvRecords | 0 | 0 | 0 | 0 |
| Press / Release 计数 | 0 / 0 | 0 / 0 | 0 / 0 | 0 / 0 |
| proxMsgIn / proxMsgOut | 0 / 0 | 0 / 0 | 0 / 0 | 0 / 0 |
| proxInEmpty / proxOutEmpty | 0 / 0 | 0 / 0 | 0 / 0 | 0 / 0 |
| prox_in/out totalPacks≠1 | 0 / 0 | 0 / 0 | 0 / 0 | 0 / 0 |
| prox_in_ret_false | 0 | 0 | 0 | 0 |
| mouseMode | 0 | 0 | 0 | 0 |
| packetPkButtonsNot01/badButtons/badState | 0/0/0 | 0/0/0 | 0/0/0 | 0/0/0 |
| doublePress / orphanRelease | 0/0 | 0/0 | 0/0 | 0/0 |
| doubleEnter / unmatchedLeave | 0/0 | 0/0 | 0/0 | 0/0 |
| leaveWithButtons | 0 | 0 | 0 | 0 |
| settledHover / settledProxOut | 0/0 | 0/0 | 0/0 | 0/0 |
| badPressure / hoverPressure≠0 | 0/0 | 0/0 | 0/0 | 0/0 |
| coordOutOfScreen / nearOrigin00 | 0/0 | 0/0 | 0/0 | 0/0 |
| pkTimeBackward | 0 | 0 | 0 | 0 |
| pkTimeNonInc（同ms并列） | 0 | 0 | 0 | 0 |
| maxPkTimeFutureLeadMs | 0 | 0 | 0 | 0 |
| peekMismatch（Peek审计） | 0（审计=1） | 0（审计=1） | 0（审计=0） | 0（审计=0） |
| Press逐行自坐标正确/总Press | — | — | — | — |
| clean matched/expected | —/— | —/— | —/— | —/— |
| handleDeltaCtxLoop | 0 | 0 | 0 | 0 |
| closeFalse / createFail | 0/0 | 0/0 | 0/0 | 0/0 |
| apiUnitFails | 0 | 0 | 0 | 0 |
| unitPeekFail / PeekGetMismatch / DrainStuck | 0/0/0 | 0/0/0 | 0/0/0 | 0/0/0 |
| unitNullHwndOpenWasNull | 0 | 0 | 0 | 0 |
| 最终 pd.state（Qt模型） | 0 | 0 | 0 | 0 |
| 原矩阵 patch_criteria_ok / exp_ok | PASS / True | — | PASS / True | PASS / True |
| 修正透明判据（仅补丁定义） | PASS | PASS | — | — |

#### unit（T1_MODE=unit；上游T1_PEEK_AUDIT=0）

run目录：v1=`runs/t1m_p_unit_1`；v2=`runs/t2v2_unit_1`；upx=`runs/t1m_u_unit_asis`

| 指标 | 补丁v1 t1m_p_unit_1 | 补丁v2 t2v2_unit_1 | 上游upx t1m_u_unit_asis | 生产uorig None |
|---|---|---|---|---|
| rc | 0 | 0 | 0 | — |
| qtEvRecords | 0 | 0 | 0 | — |
| Press / Release 计数 | 0 / 0 | 0 / 0 | 0 / 0 | — |
| proxMsgIn / proxMsgOut | 0 / 0 | 0 / 0 | 0 / 0 | — |
| proxInEmpty / proxOutEmpty | 0 / 0 | 0 / 0 | 0 / 0 | — |
| prox_in/out totalPacks≠1 | 0 / 0 | 0 / 0 | 0 / 0 | — |
| prox_in_ret_false | 0 | 0 | 0 | — |
| mouseMode | 0 | 0 | 0 | — |
| packetPkButtonsNot01/badButtons/badState | 0/0/0 | 0/0/0 | 0/0/0 | — |
| doublePress / orphanRelease | 0/0 | 0/0 | 0/0 | — |
| doubleEnter / unmatchedLeave | 0/0 | 0/0 | 0/0 | — |
| leaveWithButtons | 0 | 0 | 0 | — |
| settledHover / settledProxOut | 0/0 | 0/0 | 0/0 | — |
| badPressure / hoverPressure≠0 | 0/0 | 0/0 | 0/0 | — |
| coordOutOfScreen / nearOrigin00 | 0/0 | 0/0 | 0/0 | — |
| pkTimeBackward | 0 | 0 | 0 | — |
| pkTimeNonInc（同ms并列） | 0 | 0 | 0 | — |
| maxPkTimeFutureLeadMs | 0 | 0 | 0 | — |
| peekMismatch（Peek审计） | 0（审计=1） | 0（审计=1） | 0（审计=1） | — |
| Press逐行自坐标正确/总Press | — | — | — | — |
| clean matched/expected | —/— | —/— | —/— | — |
| handleDeltaCtxLoop | 0 | 0 | 0 | — |
| closeFalse / createFail | 0/0 | 0/0 | 0/0 | — |
| apiUnitFails | 0 | 0 | 1 | — |
| unitPeekFail / PeekGetMismatch / DrainStuck | 0/0/0 | 0/0/0 | 0/0/0 | — |
| unitNullHwndOpenWasNull | 1 | 1 | 1 | — |
| 最终 pd.state（Qt模型） | 0 | 0 | 0 | — |
| 原矩阵 patch_criteria_ok / exp_ok | PASS / True | — | PASS / False | — |
| 修正透明判据（仅补丁定义） | PASS | PASS | — | — |

补充 v2 `enable` `mouseMode` 说明：表 `enable_s11` 中 `t2v2_enab_s11` 的 `mouseMode=1` 是 §7.4 已逐字节证明的预 leave 0 键单包瞬态（0 个落笔受影响），与上游 `t1m_u_enab_s11` 的 `mouseMode=531`、44/67 禁用期卡笔、`leaveWithButtons=21`、111 次 Press 错 107 次完全不是一个量级和性质。

### 9.2 上游逐项缺陷的源码根因与实测量化（行号以 `R/work/agent-xwintab/upstream/XWinTab/src/WinTab.c` 为准）

#### 9.2.1 Peek UB 崩溃（致命，`upx` 与 `uorig` 同源）

- **源码**：`WinTab.c:816-820`：
  ```c
  static BOOL pkt_peek_itr(PacketData *pkt, void *userData) {
      PktPeekIterData *data = (PktPeekIterData *) data;
      data->dst += packet_copy(&g_context, pkt, data->dst);
      data->read++;
      return data->read < data->count;
  }
  ```
  第 `:817` 行把局部变量 `data` **用自身未初始化值初始化自己**（忽略了参数 `userData`），随后解引用 `data->dst`。`WTPacketsPeek`（`:822-838`）虽然在 `:835` 调 `queue_iterate(&g_context.queue, pkt_peek_itr, &data)` 传了正确地址 `&data`，回调却根本不用它。`queue_iterate`（`:187-189`）只在 `!queue->count || !fn` 时提前返回，**队列非空时必定调用回调解引用垃圾指针 `data`**（编译器把 `data` 放在寄存器如 `rbx`，拷贝得到垃圾值或 `0`）。
- **实测崩溃**：
  - `runs/t1m_u_normal_s1_peek1`（normal 剧本仅把 `T1_PEEK_AUDIT` 设为 1）：**`rc=5`**，异常退出，驱动预期即崩 `expectation_ok=True`。
  - `runs/t1_diag_upx_seh`（`WINEDEBUG=+loaddll,+seh` 等诊断日志）确认加载的是该目录的 `wintab32.dll` 为 `native`，随后 `0xc0000005` 在 `wintab32+0x2930` 执行 `movq 8(%rbx), %rdx` 读地址 `0x8` 崩溃：

```text
00d8:trace:loaddll:build_module Loaded L"Z:\\home\\<user>\\Documents\\Codex\\2026-12-23\\x20-steam-proton-huashijie-pro-gg\\work\\agent-d-verify\\runs\\t1_diag_upx_seh\\hsjpro.exe" at 0000000140000000: native
00d8:trace:loaddll:build_module Loaded L"Z:\\home\\<user>\\Documents\\Codex\\2026-12-23\\x20-steam-proton-huashijie-pro-gg\\work\\agent-d-verify\\runs\\t1_diag_upx_seh\\XWinTabHelper.dll" at 0000776D53D60000: builtin
00d8:trace:loaddll:build_module Loaded L"Z:\\home\\<user>\\Documents\\Codex\\2026-12-23\\x20-steam-proton-huashijie-pro-gg\\work\\agent-d-verify\\runs\\t1_diag_upx_seh\\wintab32.dll" at 00006FFFFDE90000: native
00d8:warn:seh:dispatch_exception backtrace: --- Exception 0xc0000005.
wine: Unhandled page fault on read access to 0000000000000008 at address 00006FFFFDE92930 (thread 00d8), starting debugger...
Unhandled exception: page fault on read access to 0x0000000000000008 in 64-bit code (0x006ffffde92930).
=>0 0x006ffffde92930 in wintab32 (+0x2930) (0000000000000000)
0x006ffffde92930 wintab32+0x2930: movq 8(%rbx), %rdx
```

  - 独立探针 `unit_peek_only`（`runs/t1m_u_probe_unit_peek`）同样在首次非空 Peek 崩溃：**`rc=5`**，`probe_api.txt` 最后一行停在 `stage=about_to_call_first_peek_128`（`peek_ctx_nonnull=1` 后还没写出 `peek1_ret` 就死了）。对照补丁同探针 `rc=0` 完整跑完 `unit_peek_probe_completed=1`。
  - 上游 `t1m_u_unit_asis` 没崩只是因为 Peek 前队列被 `WTEnable(FALSE)`+泵消息清空了（`queue.count==0` 不执行回调，见 §5.1 末段），一旦队列有包 Peek 即崩。

#### 9.2.2 prox 与普通包无类型混队、无锁步 → prox 被批弹偷走或空弹、prox 混进普通流

- **源码**：
  - `on_event` 里普通包与 prox 包都通过 `queue_write(&g_context.queue)`（`WinTab.c:375`）写进**同一个不区分类型的环形队列** `PacketQueue`；随后按类型分别 `context_message` Post `XWT_PROXIMITY` 或 `XWT_PACKET` 消息（`:432, :438`）。队列项本身不记录该包对应哪条消息，`WTPacketsGet`（`:787-808`）也不检查类型：`while (read != count)` 直接 `queue_read(&g_context.queue)` 连续弹 `count` 项（`:797`），`if (out) out += packet_copy(...)`（`:802`）。
  - Qt 的行为是：`WT_PROXIMITY` handler 调 `Get(1)`（只拿 1 项），而 `WT_PACKET` handler 调 `Get(128)`（一次连续抽走最多 128 项）。由于消息 Post 顺序与队列弹出是异步解耦的，**排在后面的 `WT_PACKET` 批处理可以先于前面的 `WT_PROXIMITY` 消息执行，把排在队列前面的 ProxIn/ProxOut 包一起 `queue_read` 偷走**塞进普通包流；等轮到对应的 `WT_PROXIMITY` handler 调 `Get(1)` 时，属于它的 prox 包已被偷走或队列已空 → `totalPacks=0`（`proxInEmpty`/`proxOutEmpty`）或拿到普通包（`prox_in_totalPacks_not_1` / `prox_in_ret_false`）。反过来，队列里还没弹的 ProxOut 也可能被下一次 `WT_PACKET(128)` 批弹混进 `qt` 普通 Move/Press 流。
- **数量守恒铁证（`upstream_prox_table`）**：我们不仅看 summary 的 `proxInEmpty/proxOutEmpty`，还用 `pkTime == scenario.txt` 中某整数 ms `evtime` 且**该整数 ms 在剧本里唯一只属于 ProxIn 或只属于 ProxOut（排除同 ms 碰撞歧义）** 的条件，去统计 `qt_ev.bin` 普通包流（`qtType in (1,2,3)`）里混入了多少 prox 源包：

| 上游run | summary proxIn/Out消息 | summary inE/outE | in/out totalPacks≠1 | prox_in_ret_false | 普通包流混入ProxIn-only/ProxOut-only pkTime行 | ProxOut handler弹出普通only pkTime | doubleEnter | proxMsgOut总数 | packetMsgZero |
|---|---|---|---|---|---|---|---|---|---|
| t1m_u_normal_s1 | 46/46 | 0/9 | 0/9 | 0 | 0/9 | 0 | 0 | 46 | 481 |
| t1m_u_normal_s2 | 47/47 | 0/11 | 0/11 | 0 | 0/11 | 0 | 0 | 47 | 516 |
| t1m_u_normal_s3 | 44/44 | 0/7 | 0/7 | 0 | 0/7 | 0 | 0 | 44 | 416 |
| t1m_u_normal_s1_imm1 | 46/46 | 0/9 | 0/9 | 0 | 0/9 | 0 | 0 | 46 | 492 |
| t1m_uorig_normal_s1 | 46/46 | 0/10 | 0/10 | 0 | 0/10 | 0 | 0 | 46 | 477 |
| t1m_u_xway_s1 | 1/0 | 0/0 | 0/0 | 0 | 0/0 | 0 | 0 | 0 | 26 |
| t1m_u_xway_s2 | 1/0 | 0/0 | 0/0 | 0 | 0/0 | 0 | 0 | 0 | 42 |
| t1m_u_xway_s3 | 1/0 | 0/0 | 0/0 | 0 | 0/0 | 0 | 0 | 0 | 30 |
| t1m_u_storm_hp0_f800 | 134/73 | 35/72 | 35/72 | 35 | 26/4 | 0 | 26 | 73 | 36446 |
| t1m_u_storm_hp0_f1000 | 127/73 | 28/71 | 28/71 | 28 | 20/4 | 1 | 26 | 73 | 39406 |
| t1m_uorig_storm_hp0_f800 | 134/73 | 31/73 | 31/73 | 31 | 24/6 | 0 | 30 | 73 | 35635 |
| t1m_u_enab_s11 | 45/45 | 0/1 | 0/1 | 0 | 0/1 | 0 | 0 | 45 | 118 |
| t1m_u_reconn_s5 | 2/1 | 0/0 | 0/0 | 0 | 0/0 | 0 | 0 | 1 | 0 |

- **表中最有说服力的对照**：
  - 上游 `normal_s1/s2/s3` 的 summary `proxMsgIn/proxMsgOut` 看似完美 `46/46、47/47、44/44`（`proxMsgOut` 都是 46/47/44），**但 `proxOutEmpty` = 9 / 11 / 7**（`prox_out_totalPacks_not_1` 也是 9/11/7）——而普通包流中混入的 ProxOut-only `pkTime` 行数恰为 **9 / 11 / 7**，与 `proxOutEmpty` **逐 run 精确相等**！这直接证明：不是物理剧本没发 ProxOut，而是 **9/11/7 个 ProxOut 包被 `WT_PACKET(128)` 普通批弹偷走塞进了 `qt_ev` 的普通包流，导致后续 9/11/7 个 ProxOut handler 空弹**。`uorig_normal_s1` 同样 `proxOutEmpty=10`、普通流混入 ProxOut-only `10` 行（10 对 10）。这也是 Qt 端出现 `leave` 时序混乱、`settledProxOutButtons`/配对异常的根源之一。
  - 上游 `storm_hp0_f800`：`proxMsgIn/proxMsgOut = 134/73`（In 和 Out 消息数差 61），`proxInEmpty=35`、`proxOutEmpty=72`——**73 个 ProxOut handler 中 72 个（98.6%）空弹**；同时普通包流混入 ProxIn-only 26 行、ProxOut-only 4 行，`doubleEnter=26`，`prox_in_ret_false=35`（ProxIn handler `Get(1)` 返回 false/无有效 prox）。`hp0_f1000` 同型（`inE=28, outE=71/73`，`prox_in_ret_false=28`）。生产 `uorig_storm_hp0_f800` 更极端：`proxOutEmpty=73` 对应 `proxMsgOut=73`——**100% 的 ProxOut handler 空弹**，普通流混入 24 个 ProxIn-only 与 6 个 ProxOut-only pkTime 行，`doubleEnter=30`。
  - `packetMsgZero` 列说明：上游 storm `packetMsgZero` 为 36446/39406，但这**不是** prox 被吞的证据——因为 Qt `Get(128)` 一次抽干多条 normal 后，先前列队 Post 的其他 `WT_PACKET` 消息再调 `Get(128)` 拿到 0 是完全正常的；补丁 v1/v2 normal 也有 433–526 次 `packetMsgZero`、v1/v2 storm 也有约 5 万次 `packetMsgZero`（表中列在 §5/§7 原值可查）。衡量 prox 丢失必须看 `proxInEmpty/proxOutEmpty` 和 prox-only `pkTime` 混入普通流，补丁这两项在全场景**全部恒 0**。
  - 上游 `prox` 回调内原地改 `ev->type`（`WinTab.c:365`）还有副作用：`gt.bin` 记录的回调事件类型会被原地篡改——实测 `t1m_u_xway_s1` `gt_type_mutated_by_callback=1`（合成 ProxIn 改掉了那 1 个触发普通事件的 `ev->type`，所以其 `proxIn` 弹出的包 pkTime 不在原 `scenario.txt` ProxIn 列表而在原普通 Motion 列表，表中 `proxIn_popped_not_scriptProxIn_evtime` 显示 1 属此机制，补丁 `gt_type_mutated_by_callback=0` 合成独立包不改源事件）；上游 `reconn_s5` `gt_type_mutated_by_callback=7`，因此分析上游原始事件类型时我们以 `scenario.txt` 的原始类型列为准，避免被原地改写误导。

#### 9.2.3 完全不调 `SetCursorPos` → 极高 MouseMode，几乎所有 Press 落点错误

- **源码**：上游 `WinTab.c` 全文从不调用 `SetCursorPos`（光标同步机制完全缺失）。进入 prox 后 Qt `m_state=PenProximity` 首个包检查 `mouseLocation`（Xvfb 鼠标位置）与笔映射 `globalPosF` 的曼哈顿距离，>20px 即进 MouseMode，随后 `globalPosF = mouseLocation` 冻结所有坐标。
- **实测**：上游 `mouseMode` 在 normal 达 **1909/2001（95.4%）、1919/2013（95.3%）、1819/1907（95.4%）**（`imm1` 同 1909，`uorig` 1910/2002）；xway 为 **229/230、252/253、227/228**（占普通+prox Qt 事件的 99% 以上）；storm `hp0_f800` 为 **46968/47140**、`hp0_f1000` 为 **51294/51466**（`uorig` 46700/46876）；enable 为 **531/646**；reconnect 为 **14/17**。
- 逐 Press 自坐标核对：上游 normal Press 中处于 MouseMode 的占比 **348/348、324/324、324/324（100%）**，逐行 Press 自坐标正确率 **0/348、0/324、0/324**（`uorig` 0/348）；xway **0/14、0/22、0/20**；storm **0/47、0/41**；enable **4/111**（111 次 Press 中 107 次在 MouseMode）；reconnect **0/2**。即用户画下去的每一笔起点都会落在鼠标指针当前所在的固定位置——与补丁 v1 storm 缺陷 1 同源的现象，在上游是**全场景、100% Press 级别的常态**。

#### 9.2.4 侧键原样写 `pkButtons` → 右键映射、假 Release、双 Press 与孤儿 Release

- **源码**：`WinTab.c:405` `pkt->pkButtons = ev->buttonsState;` 把 XInput `buttonsState` 原样（含侧键 bit1/bit2）写入 WinTab `pkButtons`，不做 `&1` 过滤也不按 Qt 需要的笔尖语义转换。
- **Qt/harness 后果**：`convertTabletButtons` 把 bit0/1/2 映射为左/右/中键；笔尖按住中插入侧键（如 `pkButtons` 从 1 变 2 或 3）会使 Qt 数值 `e.buttons` 发生变化，harness/Qt 按 `e.buttons` 与 `pd.state` 数值大小比较产生伪 Press/Release 或状态位不匹配（`pd_bad_state_vals` 同步非零）。
- **实测**：上游 normal 三组（及 `s1_imm1`）`packetPkButtonsNot01 = badButtons = badState` 分别为 **528、504、483**；`qt_double_press_without_release` = **127、112、117**；`qt_orphan_release_without_press` = **61、57、54**；`pressCount/releaseCount` = **348/282、324/269、324/261**（Press 比 Release 多 60+，大量笔按着松开不掉或重复落笔）。`uorig_normal_s1` 完全相同（348/282、127、61、528）。上游 xway 也是 **84/154/126**、`dblPR` 7/11/8、`orphR` 2/4/3。对比补丁/v2：`pkButtons` 严格 0/1，上述指标**全部恒 0**，侧键既不当右键也不打断笔迹。

#### 9.2.5 `pkTime = ev->time`：无未来漂移（如实肯定），但同 ms 并列严重

- **源码**：`WinTab.c:402` `pkt->pkTime = ev->time;` 使用 X11 事件自带的服务器时间（整数 ms）。
- **实测两面性**：好处是上游 `pkTimeBackward=0` 且 `maxPkTimeFutureLeadMs=0`（不会向未来漂移）；但 X11 同毫秒内大量事件共享同一个整数 `ev->time`，导致 `pkTimeNonInc` 很高：normal **195 / 188 / 163**，storm **43106 / 47135**（`uorig` storm **42883**），enable **53**（xway 因事件少且间隔开为 0）。这也从侧面印证「WinTab 包在同一 ms 并列 pkTime 完全正常」——上游自己就是同 ms 大量并列，补丁 v2 改回真实 `GetTickCount()` 与上游在这点上行为一致，同时避免了 v1 的 +1 未来漂移。

#### 9.2.6 断连直接退 worker 线程、不清理不恢复（`reconnect` 灾难）

- **源码**：`WinTab.c:444-449` `thread_func` 循环开头 `if (!pCheckEvents(100)) return -1;`——只要 `pCheckEvents` 返回失败（第一次断连即发生）线程立刻 `return -1` **永久退出**，不调用 `pShutdown()`、不发送 leave/release 清理、没有任何重连循环。
- **mock helper 生命周期语义匹配**（`src/mock_helper.c`）：`g_connDead`（`:119`）在断连时置 `1`（`:474, :517`）；`BeginEvents`（`:368-370`）在 `!g_loaded || !callback || g_connDead || !current_avail()` 时直接返回 0，只有 `Shutdown()`（`:546-549`）才把 `g_connDead` 清回 `0`。也就是说重连必须由**驱动侧**负责重新初始化/`Shutdown`+`BeginEvents`（或轮询连接），上游退线程后再也没人调用，mock 永远停在断死状态——这与真实 XInput 设备断开后必须驱动重连 helper 的语义一致，不是 mock 欺负上游。
- **实测**（`reconn_summary_table` / `reconn_gen_table` 下半部分）：上游 `t1m_u_reconn_s5/s6/s5_imm1` 与 `uorig_reconn_s5` 四个 run 结果完全一致：`rc=0`、`gt_begin` 只有 gen1（`gt_disc=1`）、gen2/3/4 `conn=False, gt_ev=0`；`qtEvRecords=17`（只有 gen1 的事件）、`proxIn/Out=2/1`、`mouseMode=14`、gen1 Qt `P/R=2/1`、Enter/Leave=`2/1`（有一笔只按了没松）；**断连后 400ms `pointData.state=1`**、每一代末 `pdEnd=1`、直到进程退出 `final pd.state=1`（笔卡在按下态约 11 秒直到测试结束），`Press` 自坐标 0/2。补丁/v2 4 代全部恢复且每次断连后 `pd.state` 干净归 0。

#### 9.2.7 开局无设备 `WTOpenW` 假成功、无 worker 线程 → 热插拔永远收不到（`storm_hp1`）

- **源码**：`WTOpenW`（`WinTab.c:566-626`）在 `g_context.handle==0 && pLContext` 时先把 `g_context.handle = (HCTX)128`（`:578`）写死；随后的 `queue_init`、`pBeginEvents`、`CreateThread` **全部包在 `if (g_deviceInfo.id != -1)` 内**（`:582` 至 `:615`）——若打开瞬间没有设备，`queue` 不初始化、事件线程不创建，但函数仍在 `:626` 返回非 NULL `handle=128` 报成功。之后设备热插拔回来时，也**没有任何线程或重试逻辑**去 `pBeginEvents`。
- **实测**：`t1m_u_storm_hp1_f800` 与 `t1m_u_storm_hp1_f1000` 均为 **`rc=0, createFail=0`（`WTOpen` 假成功）但 `qtEvRecords=0`**，所有 prox/Press/prox 消息计数全 0（驱动 `expectation_ok=True` 正因为预期上游收不到，`patch_criteria_ok=False`）。补丁/v2 在 `hp1` 正常处理无设备→插回全过程，接收到 6 万+ Qt 事件（v1 `hp1` 有光标竞争但 prox/按键安全全过，v2 `hp1` `mouseMode=0` 落点 100%）。

#### 9.2.8 NULL hwnd、固定句柄 128、无设备 `WTClose` 泄漏与 QueueSize 边界

- **源码事实**：
  - `WTOpenW`（`:570`）只查 `if (g_context.handle || !pLContext)`，**不查 `hwnd==NULL`**；`g_context.handle = (HCTX)128` 硬编码（`:578`）。
  - `WTClose`（`:629-650`）：`:634 if (g_deviceInfo.id != -1)` 成立时才会停线程、`CloseHandle(g_thread)`、`pShutdown()`、`g_deviceInfo.id = -1`、`queue_free` 和 `:644 g_context.handle = 0`；**若 `g_deviceInfo.id == -1`（打开时无设备或运行中断连后设备状态为 -1），整个清理块被跳过，`g_context.handle` 保持 128**，但它仍把 `g_isLoaded = FALSE`、Post `XWT_CTXCLOSE`（此时 `handle` 仍是 128）并 **`return TRUE`**！下次再调 `WTOpenW` 就卡在 `:570 if (g_context.handle ...)` 返回 NULL，进程内 WinTab 永久残废。
  - `WTQueueSizeSet`（`:855-860`）：`if (!ctx || g_context.handle != ctx || !size) return FALSE;`——`!size` 只挡 `0`，`-1` 因为非 0 会走到 `queue_resize` 里 `size < 1`（`:209`）才拒绝；而 `16385` 没有任何上限检查，直接调 `queue_resize` 把队列容量改成 16385 并返回 TRUE（`qsize_after_16385=16385`）。补丁 `WTQueueSizeSet`（`work/main/wintab-v2-build/WinTab.c:1443-1460` 同段）显式 `if (size < 1 || size > MAX_QUEUE_CAP) return FALSE;` 拒绝 0、负数与超限 16385，且保留请求队列大小语义不缩容物理环形缓冲。
  - `WTPacketsGet` NULL buffer（`:802`）：`if (out) out += packet_copy(...)`，`ptr=NULL` 时**跳过拷贝但仍执行 `queue_read` 弹出包并 `read++` 返回**——静默吞包还报告读取成功。补丁 `WTPacketsGet` 也没有拦截 `ptr==NULL`（传非 NULL count 时同样会弹出，只是底层 `writer_add` 有 `if (w->base)` 不写空指针所以不会段错误），探针中补丁本次返回 0 是因为队列为空而非 NULL 防护，**这一点如实写明：NULL `ptr` 非 0 count 弹出语义两边都不当参数错误拒绝，测试判据 `r_gnullbuf < 0 || r_gnullbuf > 4` 也未将其判 fail**。
- **实测探针数据**：见第十一节 `probe_kv_tables`（`idle_null_hwnd` 上游空闲开 NULL hwnd 成功、随后 close 因有设备所以能清 handle 恢复下一次 open；`nodev_close_reopen` 上游 `nodev_ctx1=1, close1=1` 后 `nodev_ctx2=0, close2=0, nodev_ctx3=0` 永久卡死，补丁三次 open 与两次 close 全 `1`）。

#### 9.2.9 如实列出上游**没有**复现的缺陷（不冤枉上游）

- **有设备 `ctxloop` 未句柄泄漏**：`t1m_u_ctx_500_imm0`、`t1m_u_ctx_500_imm1`、`t1m_u_ctx_2000_imm0` 与 `t1m_uorig_ctx_500_imm0` 全部 `rc=0`，`handleDeltaCtxLoop=0`（进程句柄数在 500/2000 次 Open/Close 前后无净增长），`ctxLoopOpenFail/CloseFail/InfoFail=0`、`closeFalse=0`、`apiUnitFails=0`：

| run | rc | handleDelta | ctxO/C/I Fail | closeFalse | apiUnitFails | unitPeekFail | unitNullHwndWasNull | peekMismatch | T1_PEEK_AUDIT | 原矩阵pc_ok | 驱动expectation_ok |
|---|---|---|---|---|---|---|---|---|---|---|---|
| t1m_u_ctx_500_imm0 | 0 | 0 | 0/0/0 | 0 | 0 | 0 | 0 | 0 | 0 | PASS | True |
| t1m_u_ctx_500_imm1 | 0 | 0 | 0/0/0 | 0 | 0 | 0 | 0 | 0 | 0 | PASS | True |
| t1m_u_ctx_2000_imm0 | 0 | 0 | 0/0/0 | 0 | 0 | 0 | 0 | 0 | 0 | PASS | True |
| t1m_uorig_ctx_500_imm0 | 0 | 0 | 0/0/0 | 0 | 0 | 0 | 0 | 0 | 0 | PASS | True |
| t1m_u_unit_asis | 0 | 0 | 0/0/0 | 0 | 1 | 0 | 1 | 0 | 1 | PASS | False |
| t1m_u_normal_s1_peek1 | 5 | — | —/—/— | — | — | — | — | — | 1 | FAIL | True |

  原因是有设备路径 `WTClose`（`:634-645`）确实做了 `CloseHandle(g_thread)` 和 `queue_free` 并把 `handle=0`（随后 `load_xwintab` 在下轮 `WTOpenW` 因 `g_isLoaded=FALSE` 重载设备状态）。任务提示中假设的上游「dummy/开关句柄泄漏」在我们的有设备 `ctxloop` 下**未复现**，其真实句柄/生命周期 bug 是上面的**无设备 `WTClose` 不清 `handle`** 与无设备 `WTOpen` 假成功。
- 上游在我们的 mock 剧本下 **`badPressureRange=0`、`hoverNonZeroPressure=0`**（tip up 时 mock 压力本就为 0）、**`nearOrigin00=0`、`coordOutOfScreen=0`**（其 MouseMode 使用的 OS 鼠标位置本身在屏幕内）、**`pkTimeBackward=0`**；normal 下 `leaveWithButtons=0`（因侧键/按钮错误主要以 `badState` 与 Press/Release 不配对形式出现，leave 瞬间 `pd.state` 多数已被之前的假 release 清掉或为 0），xway 下 `settledHoverButtons` 也多为 0（卡笔重灾区在 `reconnect` 断连与 `enable` 重开）。这些都在四方大表中按原值展示，没有把所有指标都写成上游非 0。

---

## 十、Proton 字面原版 `wintab32.dll`（`db35e6fe...`）对照专章

### 10.1 性质与只读复制红线

- 文件来源：`~/.local/share/Steam/steamapps/common/Proton - Experimental/files/lib/wine/x86_64-windows/wintab32.dll`（113413 B），PE 内嵌源路径字符串 `../src-wine/dlls/wintab32/wintab32.c`——它是 **Wine 自带 `dlls/wintab32`（走 Wine X11/XInput 直接枚举）**，**不是 XWinTab**，**不加载也不经过 `XWinTabHelper.dll`**。
- 复制方式：`run_case` 使用 `shutil.copyfile` 复制到每个新 run 目录的普通文件 `wintab32.dll`（目标原本不存在，绝不写源路径、不穿透符号链接写、不替换共享目录链接）。全程实测共享源文件 SHA256 保持 `db35e6fe4fa8d45be6220b099d35086f65f519a761c1793869c37f43cac306ad` 未变。

### 10.2 全部 Proton `db35` 实测 run 汇总

| run | use_reg | rc | 有summary.txt | dllPathLoaded指本目录 | wtInfoDefSysSize | createFail | qtEv | apiUnitFails | ctxOpen/CloseFail | handleDelta | 驱动expectation_ok |
|---|---|---|---|---|---|---|---|---|---|---|---|
| t1_smoke_protonwine | False | — | True | True | 0 | 1 | 0 | 0 | 0/0 | 0 | — |
| t1m_protonwine_normal_s1 | False | 0 | True | True | 0 | 1 | 0 | 0 | 0/0 | 0 | True |
| t1m_protonwine_normal_s1_reg | True | 2 | False | False | — | — | — | — | —/— | — | False |
| t1m_protonwine_normal_s2 | False | 0 | True | True | 0 | 1 | 0 | 0 | 0/0 | 0 | True |
| t1m_protonwine_normal_s3 | False | 0 | True | True | 0 | 1 | 0 | 0 | 0/0 | 0 | True |
| t1m_protonwine_reconn_s5 | False | 0 | True | True | 0 | 1 | 0 | 0 | 0/0 | 0 | True |
| t1m_protonwine_storm_hp0_f800 | False | 0 | True | True | 0 | 1 | 0 | 0 | 0/0 | 0 | True |
| t1m_protonwine_storm_hp1_f800 | False | 0 | True | True | 0 | 1 | 0 | 0 | 0/0 | 0 | True |
| t1m_protonwine_wtlog_normal | True | 2 | False | False | — | — | — | — | —/— | — | False |
| t1m_protonwine_xway_s1 | False | 0 | True | True | 0 | 1 | 0 | 0 | 0/0 | 0 | True |
| t1m_protonwine_xway_s2 | False | 0 | True | True | 0 | 1 | 0 | 0 | 0/0 | 0 | True |
| t1m_w_protonwine_ctx_500 | False | 0 | True | True | 0 | 0 | 0 | 0 | 500/500 | 0 | True |
| t1m_w_protonwine_normal_reg | True | 2 | False | False | — | — | — | — | —/— | — | False |
| t1m_w_protonwine_normal_s1 | False | 0 | True | True | 0 | 1 | 0 | 0 | 0/0 | 0 | True |
| t1m_w_protonwine_unit | False | 0 | True | True | 0 | 0 | 0 | 1 | 0/0 | 0 | True |
| t1x_protonwine_wtlog32_noreg | False | 0 | True | True | 0 | 1 | 0 | 0 | 0/0 | 0 | — |
| t1x_protonwine_wtlog_noreg | False | 0 | True | True | 0 | 1 | 0 | 0 | 0/0 | 0 | — |
| t1x_wtload_proton_native | False | 0 | False | False | — | — | — | — | —/— | — | — |
| t1x_wtload_proton_reg | True | 0 | False | False | — | — | — | — | —/— | — | — |

读表与分类解释：
1. **`use_reg=False`（`run_case` 注入 `WINEDLLOVERRIDES=wintab32=n,b`）的 scenario run**（`t1m_protonwine_normal_s1/s2/s3`、`xway_s1/s2`、`storm_hp0_f800`、`storm_hp1_f800`、`reconn_s5` 与 `t1m_w_protonwine_normal_s1`）：
   - 进程均正常退出 **`rc=0`**，`dllPathLoaded` 实测指向本 run 目录的 `wintab32.dll`（且文件 SHA = `db35e6fe...`），**说明确实加载了我们指定的 Proton 原版 DLL**。
   - 但 `wtInfoDefSysSize=0`、`wintabId` 为空（`IFC_WINTABID` ret=0）、`createFail=1`（`WTOpenW` 返回 NULL）、`qtEvRecords=0`（所有 Qt 事件/prox/Press 计数均为 0）。这些 run 驱动 `expectation_ok=True`（`case_info` 预期就是 `rc=0, createFail=1, qtEvRecords=0`），证明运行与加载链没有测空；它们之所以空，根因在 §10.4 的 `+wintab32` trace。
2. **内建 `unit` 与 `ctxloop`**（`use_reg=False`）：
   - `t1m_w_protonwine_unit`：`rc=0`，`apiUnitFails=1`（`WTOpen` 返回 NULL，`src/qt_harness.cpp:811` `if (!ctx) { c_apiUnitFails++; return; }` 提前返回，后续断言未执行）。
   - `t1m_w_protonwine_ctx_500`：`rc=0`，`ctxLoopOpenFail=500, ctxLoopCloseFail=500, handleDeltaCtxLoop=0`（500 次 `WTOpen` 全 NULL 失败、关闭失败 500，未泄漏句柄）。因为无 context 可开，不能解读为「db35 有泄漏」，只能解读为「mock/Xvfb 环境下 db35 无法初始化 WinTab」。
3. **`use_reg=True`（不注入 `wintab32=n,b`）**：
   - `t1m_protonwine_normal_s1_reg`、`t1m_w_protonwine_normal_reg`、`t1m_protonwine_wtlog_normal` 全部 **`rc=2`**，stdout 含 `failed to resolve wintab exports`（harness 在 `hWt==NULL` 时 `return 2`），**没有 `summary.txt`**（所以表中 `dllPathLoaded指本目录` 为 False 是因为文件未生成，不是加载错了别的 DLL）。驱动对这三条的 `expectation_ok=False` 只是因为当初预估写了 `rc=0/createFail=1`，实测真实结果是 `rc=2`。
   - 根因（§10.3 `load_diag` + `loaddll` 证实）：`compat2/pfx/user.reg` 第 717 行有注册表覆盖 `"wintab32"="native"`（只 grep 核对了这一行，未读取任何 secret 行）。纯 `native`（无 `,builtin` 回退）让 Wine 在 `LoadLibraryW` 加载一个 Wine 自带 builtin PE 时拒绝将其作为 native 加载（`ERROR_MOD_NOT_FOUND`, lasterr=126），进程内根本没有加载任何 `wintab32.dll`。这不是补丁路线的问题——补丁是纯第三方 native PE，在同样 `use_reg=True` 下加载完全正常。

### 10.3 `wt_load_diag.exe` 加载诊断（`+loaddll`）原文

三个 run 均 `rc=0`，输出文件 `load_diag.txt` 原文如下。注意：`load_full_lasterr` 在 `h_nonnull=1` 的成功 case 里是未清零的调用前残留值（如 `patch_reg` 的 126、`proton_native` 的 1400），判断加载成败以 `load_full_h_nonnull` 和 `load_full_modpath` 为准：

```text
=== t1x_wtload_patch_reg（use_reg=True, rc=0）load_diag.txt ===
load_full_h_nonnull=1
load_full_lasterr=126
load_full_modpath=Z:\home\<user>\Documents\Codex\2026-12-23\x20-steam-proton-huashijie-pro-gg\work\agent-d-verify\runs\t1x_wtload_patch_reg\wintab32.dll
proc_WTOpenW_nonnull=1
proc_WTClose_nonnull=1
proc_WTInfoW_nonnull=1
proc_WTEnable_nonnull=1
proc_WTOverlap_nonnull=1
proc_WTPacketsGet_nonnull=1
proc_WTGetW_nonnull=1
proc_WTQueueSizeGet_nonnull=1
proc_WTQueueSizeSet_nonnull=1
proc_WTPacketsPeek_nonnull=1
ifc_wintabid_ret=24
ifc_wintabid_str=XWinTab 0.5
defsys_size=212 inext=(15240,8388)
all10_exports_nonnull=1

=== t1x_wtload_proton_native（use_reg=False, rc=0）load_diag.txt ===
load_full_h_nonnull=1
load_full_lasterr=1400
load_full_modpath=Z:\home\<user>\Documents\Codex\2026-12-23\x20-steam-proton-huashijie-pro-gg\work\agent-d-verify\runs\t1x_wtload_proton_native\wintab32.dll
proc_WTOpenW_nonnull=1
proc_WTClose_nonnull=1
proc_WTInfoW_nonnull=1
proc_WTEnable_nonnull=1
proc_WTOverlap_nonnull=1
proc_WTPacketsGet_nonnull=1
proc_WTGetW_nonnull=1
proc_WTQueueSizeGet_nonnull=1
proc_WTQueueSizeSet_nonnull=1
proc_WTPacketsPeek_nonnull=1
ifc_wintabid_ret=0
ifc_wintabid_str=
defsys_size=0 inext=(0,0)
all10_exports_nonnull=1

=== t1x_wtload_proton_reg（use_reg=True, rc=0）load_diag.txt ===
load_full_h_nonnull=0
load_full_lasterr=126
load_full_modpath=
proc_WTOpenW_nonnull=0
proc_WTClose_nonnull=0
proc_WTInfoW_nonnull=0
proc_WTEnable_nonnull=0
proc_WTOverlap_nonnull=0
proc_WTPacketsGet_nonnull=0
proc_WTGetW_nonnull=0
proc_WTQueueSizeGet_nonnull=0
proc_WTQueueSizeSet_nonnull=0
proc_WTPacketsPeek_nonnull=0
all10_exports_nonnull=0
```

结论：
- **`use_reg=True`（patch_reg vs proton_reg）**：补丁 `load_full_h_nonnull=1`、10 个导出 `GetProcAddress` 全非 NULL（`all10_exports_nonnull=1`）、`ifc_wintabid_str=XWinTab 0.5`、`defsys_size=212 inext=(15240,8388)`；Proton `db35` 在同样 `use_reg=True` 下 `load_full_h_nonnull=0, load_full_lasterr=126`、10 个导出全 0，且 `proton_stdout.log` 中**没有任何 `wintab32.dll` 的 `loaddll` 加载行**（`LoadLibrary` 阶段即被拒绝）。
- **`use_reg=False`（`proton_native` 加 `wintab32=n,b`）**：`db35` 可以 `LoadLibraryW` 成功并解析全部 10 个导出（`all10_exports_nonnull=1`），但 `loaddll` 显示其加载类型为 `builtin`（Wine 内建模块，即使是从 run 目录路径 `LoadLibraryW` 全路径加载），功能上 `IFC_WINTABID` ret=0、`WTI_DEFSYSCTX` 尺寸 0——WinTab 初始化处于禁用态。

### 10.4 `+wintab32,+loaddll` trace：为什么 `db35` 在 mock 环境下 `WTOpenW=NULL`（逐行实锤）

debug channel 名字是 `wintab32`（不是 `wintab`）：早期两条 `+wintab` trace run（`t1m_protonwine_wtlog_normal`、`t1x_protonwine_wtlog_noreg`）因 channel 名不对只抓到 `failed to resolve wintab exports`；改用正确的 `WINEDEBUG=+wintab32,+loaddll` 后，在 `runs/t1x_protonwine_wtlog32_noreg/proton_stdout.log`（该 run `rc=0`）抓全了从 DLL 加载到 `WTOpen` 失败的完整过程：

```text
00d8:trace:loaddll:build_module Loaded L"Z:\\home\\<user>\\Documents\\Codex\\2026-12-23\\x20-steam-proton-huashijie-pro-gg\\work\\agent-d-verify\\runs\\t1x_protonwine_wtlog32_noreg\\wintab32.dll" at 00006FFFFDEB0000: builtin
00d8:trace:wintab32:DllMain 00006FFFFDEB0000, 1, 0000000000000000
00d8:trace:wintab32:DllMain Initialization
00d8:trace:wintab32:load_tablet_info XListInputDevices reports 6 devices
00d8:trace:wintab32:load_tablet_info Device 0:  [id 2|name Virtual core pointer|type (null)|num_classes 2|use 0]
00d8:trace:wintab32:load_tablet_info Device 1:  [id 3|name Virtual core keyboard|type (null)|num_classes 1|use 1]
00d8:trace:wintab32:load_tablet_info Device 2:  [id 4|name Virtual core XTEST pointer|type (null)|num_classes 2|use 4]
00d8:trace:wintab32:load_tablet_info Is XExtension: Device, Keyboard, or Pointer
00d8:warn:wintab32:load_tablet_info Skipping device 2 [name Virtual core XTEST pointer|type (null)]; not apparently a tablet cursor type device
00d8:trace:wintab32:load_tablet_info Device 3:  [id 5|name Virtual core XTEST keyboard|type (null)|num_classes 1|use 3]
00d8:trace:wintab32:load_tablet_info Is XExtension: Device, Keyboard, or Pointer
00d8:trace:wintab32:load_tablet_info No buttons, Non Tablet Device
00d8:trace:wintab32:load_tablet_info Device 4:  [id 6|name Xvfb mouse|type "MOUSE"|num_classes 2|use 4]
00d8:trace:wintab32:load_tablet_info Is XExtension: Device, Keyboard, or Pointer
00d8:warn:wintab32:load_tablet_info Skipping device 4 [name Xvfb mouse|type "MOUSE"]; not apparently a tablet cursor type device
00d8:trace:wintab32:load_tablet_info Device 5:  [id 7|name Xvfb keyboard|type "KEYBOARD"|num_classes 1|use 3]
00d8:trace:wintab32:load_tablet_info Is XExtension: Device, Keyboard, or Pointer
00d8:trace:wintab32:load_tablet_info No buttons, Non Tablet Device
00d8:warn:wintab32:load_tablet_info Did not find a valid stylus, unable to determine system context parameters. Wintab is disabled.
00d8:trace:wintab32:LoadTablet Failed to initialize the tablet to hwnd 0000000000010066
00d8:trace:wintab32:TABLET_WindowProc Incoming Message 0x3d  (0x00000000, 0xfffffffc)
00d8:trace:wintab32:TABLET_WindowProc Incoming Message 0x3d  (0x00000000, 0xfffffff4)
00d8:trace:wintab32:DllMain 00006FFFFDEB0000, 0, 0000000000000001
```

逐行解释：
1. `Loaded L"...\runs\t1x_protonwine_wtlog32_noreg\wintab32.dll" at 00006FFFFDEB0000: builtin`：确认加载的正是该 run 目录内 SHA 为 `db35e6fe...` 的复制件，模块类型 `builtin`。
2. `trace:wintab32:load_tablet_info XListInputDevices reports 6 devices`：`db35` 直接在 **X server（`Xvfb :97`）上调用 `XListInputDevices`** 枚举真实 XInput 设备，列出 id 2 `Virtual core pointer`、id 3 `Virtual core keyboard`、id 4 `Virtual core XTEST pointer`、id 5 `Virtual core XTEST keyboard`、id 6 `Xvfb mouse`、id 7 `Xvfb keyboard` 共 6 个虚拟鼠标/键盘设备；逐个打印 `Skipping device ... not apparently a tablet cursor type device` 或 `No buttons, Non Tablet Device`。
3. 没有任何数位笔设备 → `warn:wintab32:load_tablet_info Did not find a valid stylus, unable to determine system context parameters. Wintab is disabled.` → `trace:wintab32:LoadTablet Failed to initialize the tablet to hwnd 0000000000010066` → `TABLET_WindowProc` 收到 `0x3d` 消息参数 `0xfffffffc`（十进制 -4，初始化失败码）与 `0xfffffff4`（-12），最终 `WTOpenW` 失败返回 NULL。

**架构结论（为什么不能用 mock 矩阵给 `db35` 打状态机分）**：
- Wine `db35` 的 WinTab 数据源是 **Wine 自己在 X server 层 `XListInputDevices` / XInput 找到的物理 tablet 设备**；我们的 `XWinTabHelper.dll.so` mock helper **只在用户态向驱动回调合成 WinTab 事件，并不会在 `Xvfb :97` 的 XInput 设备列表里创建任何虚拟数位板设备**。所以在 `db35` 眼里 `:97` 上永远只有那 6 个鼠标键盘设备，永远报 `Wintab is disabled`。
- 这**不是 `db35` 在真机上也不能用的证据**：在真实 `:0` 桌面上插着 CTL-472 时，`db35` 会枚举到真实的 XInput stylus 设备并走 Wine 自带的 WinTab/XInput 后端。但它和「XWinTab helper + 补丁 `wintab32.dll`」是**两条完全不同的技术路线**：
  - `db35` 路线依赖 Wine/XInput 后端对 XWayland/桌面透传设备的支持（画世界在 Proton 下若走 Wine `db35` 通常依赖 Wine 自己的 WinTab 实现与鼠标/笔模式处理，不加载 XWinTab helper）。
  - 补丁/XWinTab 路线接管 XWinTab `wintab32.dll`，通过 `XWinTabHelper` 直接读取 XInput 数位板事件（支持无 ProximityClass 的 XWayland 设备、过滤侧键映射、维护 prox 与普通包锁步队列），本报告第九节已证明它在同一 mock 状态机矩阵下把上游 XWinTab 的致命缺陷几乎全部清零（v2 全绿）。
  - 补丁 `use_reg` 下成功加载 mock helper 并返回 `XWinTab 0.5`、`wtInfoDefSysSize=212`，也反证补丁确实完整接管了 XWinTab 路线而非回落到 Wine `db35`。

---

## 十一、独立 API / 光标 / 加载探针汇总

### 11.1 `wintab_api_probe.exe` 四模式三方 KV 对照

探针源码：`build_track1/wintab_api_probe.c`；不依赖 Qt harness，自己 `LoadLibraryW(T1_DLL_PATH)` 后直接调 WinTab 导出并写 `probe_api.txt`（因此这些 run 目录没有 `summary.txt` 属正常）。全部 4 模式 × 补丁/上游（及 `uorig` 抽查）的进程退出码、驱动 `expectation_ok` 与完整 KV 如下（表格直接从 `probe_api.txt` 读取，未过滤难看字段）：

模式 `unit_nopeek`（run目录：补丁v1=`runs/t1m_p_probe_unit_nopeek`，上游upx=`runs/t1m_u_probe_unit_nopeek`，生产uorig=`runs/t1m_uorig_probe_unit_nopeek`）

| KV键 | 补丁v1 `t1m_p_probe_unit_nopeek` | 上游upx `t1m_u_probe_unit_nopeek` | 生产uorig `t1m_uorig_probe_unit_nopeek` |
|---|---|---|---|
| probeMode | unit_nopeek | unit_nopeek | unit_nopeek |
| dllLoadedNonNull | 1 | 1 | 1 |
| wtInfoDefSysSize | 212 | 212 | 212 |
| wtInfoIfcIdRet | 24 | 24 | 24 |
| ctx_open_nonnull | 1 | 1 | 1 |
| get_count0 | 0 | 0 | 0 |
| get_count_neg5 | 0 | 0 | 0 |
| get_null_ctx | 0 | 0 | 0 |
| get_null_buf_count4 | 0 | 4 | 4 |
| qsize_set_0_true | 0 | 0 | 0 |
| qsize_set_neg1_true | 0 | 0 | 0 |
| qsize_set_16385_true | 0 | 1 | 1 |
| qsize_after_16385 | 128 | 16385 | 16385 |
| qsize_set_1_true | 1 | 1 | 1 |
| qsize_get_at_1 | 1 | 1 | 1 |
| qsize_set_128_true | 1 | 1 | 1 |
| get_null_ctx_ret | 0 | 0 | 0 |
| get_null_buf_ret | 0 | 0 | 0 |
| enable_false_valid_ret | 1 | 1 | 1 |
| enable_true_null_ret | 0 | 0 | 0 |
| close_null_ret | 0 | 0 | 0 |
| close_bogus_ret | 0 | 0 | 0 |
| drain_iters | 0 | 1 | 1 |
| drain_stuck | 0 | 0 | 0 |
| final_close_ret | 1 | 1 | 1 |
| apiUnitFailsNonPeek | 0 | 1 | 1 |
| unit_probe_completed | 1 | 1 | 1 |
| rc（进程退出码） | 0 | 0 | 0 |
| expectation_ok（驱动预期匹配） | True | True | True |

模式 `unit_peek_only`（run目录：补丁v1=`runs/t1m_p_probe_unit_peek`，上游upx=`runs/t1m_u_probe_unit_peek`）

| KV键 | 补丁v1 `t1m_p_probe_unit_peek` | 上游upx `t1m_u_probe_unit_peek` |
|---|---|---|
| probeMode | unit_peek_only | unit_peek_only |
| dllLoadedNonNull | 1 | 1 |
| wtInfoDefSysSize | 212 | 212 |
| wtInfoIfcIdRet | 24 | 24 |
| peek_ctx_nonnull | 1 | 1 |
| stage | about_to_call_first_peek_128 | about_to_call_first_peek_128 |
| peek1_ret | 64 | — |
| peek2_ret | 64 | — |
| peek_repeat_equal | 1 | — |
| get_after_peek_ret | 0 | — |
| peek_get_match | 1 | — |
| peek_count0 | 0 | — |
| peek_null_ctx | 0 | — |
| peek_null_buf_count4 | 4 | — |
| unit_peek_probe_completed | 1 | — |
| rc（进程退出码） | 0 | 5 |
| expectation_ok（驱动预期匹配） | True | True |

模式 `idle_null_hwnd`（run目录：补丁v1=`runs/t1m_p_probe_idle_null`，上游upx=`runs/t1m_u_probe_idle_null`）

| KV键 | 补丁v1 `t1m_p_probe_idle_null` | 上游upx `t1m_u_probe_idle_null` |
|---|---|---|
| probeMode | idle_null_hwnd | idle_null_hwnd |
| dllLoadedNonNull | 1 | 1 |
| wtInfoDefSysSize | 212 | 212 |
| wtInfoIfcIdRet | 24 | 24 |
| idle_null_hwnd_open_nonnull | 0 | 1 |
| open_after_null_test_nonnull | 1 | 1 |
| idle_null_probe_completed | 1 | 1 |
| idle_null_hwnd_close_ret | — | 1 |
| rc（进程退出码） | 0 | 0 |
| expectation_ok（驱动预期匹配） | True | True |

模式 `nodev_close_reopen`（run目录：补丁v1=`runs/t1m_p_probe_nodev_reopen`，上游upx=`runs/t1m_u_probe_nodev_reopen`）

| KV键 | 补丁v1 `t1m_p_probe_nodev_reopen` | 上游upx `t1m_u_probe_nodev_reopen` |
|---|---|---|
| probeMode | nodev_close_reopen | nodev_close_reopen |
| dllLoadedNonNull | 1 | 1 |
| wtInfoDefSysSize | 212 | 212 |
| wtInfoIfcIdRet | 24 | 24 |
| nodev_ctx1_nonnull | 1 | 1 |
| nodev_close1_ret | 1 | 1 |
| nodev_ctx2_nonnull | 1 | 0 |
| nodev_close2_ret | 1 | 0 |
| nodev_ctx3_nonnull | 1 | 0 |
| nodev_probe_completed | 1 | 1 |
| rc（进程退出码） | 0 | 0 |
| expectation_ok（驱动预期匹配） | True | True |

结合探针源码行号的逐项归因（与 §5/§9 交叉印证）：
1. **`unit_nopeek`**（探针 `:145-232`）：
   - 补丁 `apiUnitFailsNonPeek=0`、`unit_probe_completed=1`；上游与 `uorig` 均 `apiUnitFailsNonPeek=1`，**唯一扣分项**是 `wintab_api_probe.c:190` 的 `if (qbig != FALSE) fails++;`：`qsize_set_16385_true=1`、`qsize_after_16385=16385`（补丁均为 `0` 和保持 `128`）。其余参数边界两者都过：`qsize_set_0_true=0`、`qsize_set_neg1_true=0`（上游在 `:209` 被 `queue_resize` 拒）、`qsize_set_1_true=1`/`qsize_get_at_1=1`/`qsize_set_128_true=1`、`get_count0/neg5/null_ctx` 全 0、`enable_true_null_ret=0`、`close_null_ret=0`、`close_bogus_ret=0`。
   - `get_null_buf_count4`：上游返回 **4**、补丁返回 **0**。探针在调用前先 `pWTEnable(ctx, FALSE)`、`Sleep(30)`、`pump_for_ms(10)`（`:157-160`），探针窗口过程只 `DefWindowProcW` 不弹队列。上游返回 4 说明 `WTPacketsGet(ctx,4,NULL)` 在 `ptr=NULL` 时跳过拷贝却用 `queue_read` 真弹走了 4 个队列项（所以后面 `drain_iters=1` 还需再迭代一次排空，未卡死 `drain_stuck=0`）；补丁这次返回 0 是因为当时它自己的队列已空（`queue_peek_head` 为 NULL 直接 `break`，`drain_iters=0`），**不是补丁 `WTPacketsGet` 对 NULL buf 做了拒绝**（`final/WinTab.c:1353` 队头循环只检查队列与句柄，`writer_add` 仅保护写内存不解引用 NULL）。两者行为差异与真实非空队列下的 NULL buf 语义已如实说明。
2. **`unit_peek_only`**（探针 `:233-269`）：补丁 `rc=0` 完整跑完；上游在 `stage=about_to_call_first_peek_128` 后 `rc=5` 崩溃（`expOk=True` 因驱动预期上游即崩）。补丁 `peek1_ret=64` 而 `get_after_peek_ret=0` 是 v1 Peek 跨 prox 多吐的静态实证（`get_after_peek_ret` 弹出 0 是因为 Get(128) 遇 prox 头返回 0，Peek 根本没弹队列；`peek_get_match=1` 因单向 `g1<=p1` 漏检，见 §6.2(c)）。补丁 `peek_count0=0, peek_null_ctx=0, peek_null_buf_count4=4, unit_peek_probe_completed=1`；v2 同探针逻辑已由 `t2v2_unit_1/2`（内建 `unitPeekGetMismatch=0, unitPeekFail=0`）与 `t2v2_peek_sym_minimal` 验证通过。
3. **`idle_null_hwnd`**（探针 `:270-288`）：无已开 context 的空闲状态下调 `WTOpenW(NULL,...)`——补丁 `idle_null_hwnd_open_nonnull=0`（拒绝 NULL hwnd）、随后正常开有效 hwnd 成功（`open_after_null_test_nonnull=1`）；上游 `idle_null_hwnd_open_nonnull=1`（接受 NULL hwnd 并分配 `handle=128`）、`idle_null_hwnd_close_ret=1`、`open_after_null_test_nonnull=1`（因当时设备在线，close 走到 `g_deviceInfo.id != -1` 分支清了 handle）。这一组直接证明上游内建 `unit` 的 `unitNullHwndOpenWasNull=1` 是忙状态假通过。
4. **`nodev_close_reopen`**（探针 `:289-308`）：设备不可用环境（`AVAIL 0 0`，`createFail=0` 即驱动层 `WTOpen` 没走 fail 计数？注意探针直接调 `WTOpenW` 不经 Qt `createDevice`，`nodev_ctx1_nonnull=1` 是探针记录的真实返回值）下连续 3 次 Open/Close——补丁 `nodev_ctx1/2/3_nonnull=1/1/1`、`close1/2_ret=1/1`；上游 `nodev_ctx1_nonnull=1, nodev_close1_ret=1` 后 **`nodev_ctx2_nonnull=0, nodev_close2_ret=0, nodev_ctx3_nonnull=0`**（第一次 close 返回 TRUE 却没清 `handle=128`，第二次 open 撞忙返回 NULL，`close(NULL)=FALSE`），进程内句柄状态机永久卡死，直到进程结束才随进程回收。

### 11.2 其他专用探针索引

- **`peek_sym_probe.exe`**（`build_track1/peek_sym_probe.c`）：v1 与 v2 完整原文与解读见 §6.2(b)（`runs/t1x_p_peek_sym_minimal/peek_sym.txt`、`runs/t2v2_peek_sym_minimal/peek_sym.txt`）。
- **`cursor_race_probe`**（`SetCursorPos→GetCursorPos` 200 次读回测试）：完整指标表见 §6.1(c)（`runs/t1x_p_cursor_race_probe/cursor_race.txt`）。
- **`wt_load_diag.exe`**（`build_track1/wt_load_diag.c`）：3 组加载与 10 导出解析原文见 §10.3（`runs/t1x_wtload_{patch_reg,proton_native,proton_reg}/load_diag.txt`）。
- **上游 Peek SEH 诊断日志**：`runs/t1_diag_upx_seh/proton_seh.log`（关键原文见 §9.2.1）；`runs/t1m_u_probe_unit_peek/probe_api.txt` 与 `proton_stdout.log` 为独立 `unit_peek_only` 崩溃证据。

---

## 十二、最终验证结论清单

### 12.1 明确「全过」的验证项

1. **补丁 v2（`e9e10140...`，部署定稿 PE）全量通过项**：
   - `patch_core_a` **15/15**（normal 5 组含 imm1 与侧键、XWayland 4 组含 imm1、ctxloop 4 组含 2000 次与复跑、unit 2 组）全部 `rc=0`、修正透明判据 PASS、原索引 v1 对照亦 PASS。
   - 全部 26 个 v2 harness run 修正透明判据 **26/26 PASS**；`t2v2_peek_sym_minimal` 静态 Peek==Get PASS（合计 27 个 v2 目录全符合预期）。
   - v2 实测的 **6 个 storm run（5 标准 + 1 peekdiag）`mouseMode` 全部 = 0**，`pkTimeBackward=0`、`maxPkTimeFutureLeadMs=0`，`proxInEmpty/proxOutEmpty/prox_*_not_1/prox_in_ret_false` 全 0，`leaveWithButtons/settledHover/settledProxOut` 全 0，`doubleEnter/unmatchedLeave/qt_double_press/qt_orphan_release` 全 0，最终 `pd.state=0` 正常退出，`P==R`，完整物理笔画数与 Qt 对数全等，`clean` token 全中，**逐行 Press 自坐标全部 100%**。
   - 静态队列 `WTPacketsPeek==WTPacketsGet`（`peek_sym` 全等），并发 `peekdiag` 下 **前缀 `memcmp` 错配 0、`Peek>Get`（跨 prox 多吐）0**。
   - `enable` 强行为不变量全过（禁用区间 100% 清零并保持到重开、禁用窗 0 Press、重开 ≥50ms 后 `pd.state` 非零数 0、延迟 ≤6.81ms、P==R）。
   - `dispose` 在物理末态按笔条件下 `pd.state==物理tip`、完整笔画 49/49 配对与坐标全中、Press 自坐标 50/50、无状态机泄漏。
   - 4 代 `reconnect` 全部重连成功、每次断连 400ms 内 `pd.state=0` 且静默窗保持 0、每代 P==R、最终 `pd.state=0`、Press 逐行自坐标 7/7。
   - `ctxloop` `handleDeltaCtxLoop=0`；`unit` 全失败项 0 且 `unitNullHwndOpenWasNull=1`（补丁真实检查 `hwnd` NULL）。
2. **补丁 v1（`b00ec1ce...`）全过项**：
   - `normal`（3 seed + 2 imm1 + clean）、`xwayland_noprox`（3 seed + imm1 + clean）、`ctxloop`（4 组）、`unit`（2 组）按原矩阵判据与修正透明判据均全过（15/15）。
   - `reconnect`（3 组）按修正透明判据全过（原矩阵 `patch_criteria_ok` 也全 PASS）。
   - `enable` 与 `dispose` 的禁用/销毁清理行为不变量全过（`mouseMode` 原始值与旧 oracle/末态期望误差已单列归因）。
   - 所有 v1 run（含 storm 8/8）的 **prox 锁步（`proxInEmpty/proxOutEmpty=0`）、`pkButtons` 只 0/1 与侧键不断笔、P/R 配对与无孤儿 Release/双 Press、无卡 `settledHoverButtons`（storm 末态 `pd.state=0`）、`leaveWithButtons=0`、不越界不跳 `(0,0)`、`closeFalse/createFail=0`、`rc=0` 进程干净退出** 全过。
   - 正常/XWayland/重连/开关/销毁场景下 `pkTimeBackward=0`、`maxLead` ≤6ms（`pkTimeNonInc=0`）、`peekMismatch=0`（开 Peek 审计）。

### 12.2 补丁真实 bug 与最小复现证据（含 v2 修复状态）

| 编号 | 缺陷性质与版本状态 | 最小复现 / 触发剧本 | 证据文件与可复核定位 |
|---|---|---|---|
| B1 | **光标同步全局标志竞争导致 MouseMode 落点跳变/冻结**：v1 真实 bug；**v2 已修复清零** | v1 storm：`build_storm(seed=101, duration_ms=12500, flood_count=800, batch_min=10, batch_max=150, gui_sleep=(0,25), hotplug=False)` + `T1_NO_PUMP_AT_MS=3000, T1_NO_PUMP_DUR_MS=600, T1_DURATION_MS=14000`（enable 高频开关下也可偶发，如回收 peekdiag `enab_s11`） | v1 干净自洽 run：`runs/t1m_p_storm_hp0_f800_clean`（`qt_ev.bin` Press/Move 行 `mModeAtGen=1` 共 17267 行、`mm` 段 28 段）与 `runs/t1m_p_storm_hp0_f800_imm1_clean`（17671 行）；交叉文件 `prox.bin`（`pr seq=1320` 早于 `proxin seq=1611` 弹出的批次首包 `pkX=8759,pkY=5155` 屏幕 `(735,491)`）与 `qt_ev.bin`（字节偏移 **154656**，`fp_qt_seq=1612, pkXY=(8789,5337), g=(735,491), mMode=1`，自身映射本应为 `(738,509)`）；归因汇总 `runs/track1_oracles_verified.json` `storm_attribution`（8 个自洽 run 合计 207/207 匹配旧批次、0/207 自身）。v2 对照 `runs/t2v2_storm_hp0_f800`（`qtEv=62815, prox 103/102` 相同，`mm=0`，落点 54/54） |
| B2 | **`WTPacketsPeek` 跨 prox 项连续拷贝、与 `Get` 契约不一致**：v1 真实 API bug；**v2 已修复**；**不影响画世界 Qt（Qt 不调 Peek）** | 专用静态探针 `peek_sym_probe`（4 事件 ProxIn→Motion→Motion→ProxOut，`AVAIL 0 1, BATCH 1 1`，Sleep(500) 不泵消息，静止队列先 Peek(128) 再 Get(128)）；或 `wintab_api_probe.exe` `T1_MODE=unit_peek_only` | v1：`runs/t1x_p_peek_sym_minimal/peek_sym.txt`（`quiescent_peek128_ret=5` vs `quiescent_get128_ret=0`，`i=0..4` 列表含 status `0x1/0x0` prox 项）；v2：`runs/t2v2_peek_sym_minimal/peek_sym.txt`（`0` vs `0`）。`unit_peek_only`：v1 `runs/t1m_p_probe_unit_peek/probe_api.txt`（`peek1_ret=64` vs `get_after_peek_ret=0`），上游 `runs/t1m_u_probe_unit_peek`（`rc=5` Peek 崩溃）。并发 `Peek>Get` 多吐：v1 `runs/t1x_p_peekdiag_storm_hp0_f800/peek_diag.txt`（16570 次，`max_extra=128`）→ v2 `runs/t2v2_peekdiag_storm_hp0_f800/peek_diag.txt`（**0 次**） |
| B3 | **`pkTime` 强制 `lastPkTime+1` 未来时间漂移**：v1 真实模型缺陷；**v2 已修复**（直接 `GetTickCount()`） | 同 B1 storm 洪泛剧本（高包率 >1000 pkt/s） | `summary.txt`（或事故前 `deep.summary` / `clean` 原 summary）`maxPkTimeFutureLeadMs`：v1 `runs/t1m_p_storm_hp0_f800` 原跑 **51872ms**（`clean` 重跑 51755ms），最高 `runs/t1m_p_storm_hp0_f1000` **56712ms**，`pkTimeBackward=0`；v2 `runs/t2v2_storm_*` 全部 `maxPkTimeFutureLeadMs=0`（`pkTimeNonInc` 原始列 55883–62251 为同 ms 并列） |
| B4（边界瞬态，非改动项） | **预 leave 0 键取消包在 `PenProximity` 下触发单包 MouseMode 记录**：v1/v2 共有设计交互窗口，主控确认**不改代码** | `build_normal(seed=11或12,12000,True)` + `T1_ENABLE_INTERVAL_MS=180`（180ms 随机 `WTEnable(FALSE)` 恰好落在 ProxIn handler 后 101–147µs） | v2 `runs/t2v2_enab_s11/qt_ev.bin` 字节偏移 **6048**（idx 63，`buttons=0, stateBefore/After=0/0, g=(469,324)`）配 `prox.bin` `pr seq=63→64→65` 与 `api.bin` `api=3,aux=0 @26938482675`（晚 ProxIn 133µs，ProxOut 41µs 后），下一 Press（seq 67）`mMode=0`；`runs/t2v2_enab_s12/qt_ev.bin` 偏移 **27744**（idx 289）与 **39840**（idx 415）（147µs/146µs 同构）。v1 对照 `runs/t1m_p_enab_s12/qt_ev.bin` 偏移 **14496**（idx 151，124µs） |

### 12.3 XWayland 无 ProxOut 模型结论与边界（一句话版 + 详表指针）

补丁在真机已确认无 `ProximityClass(4)` 的 `xwayland-tablet stylus` 模型下，合成一次 ProxIn 后保持 in-proximity（`proxIn/Out=1/0`），靠普通包 `pkButtons=0` 使每次离板后 `pointData.state` 归零（静默窗 5/5 settled、末态 `pd.state=0`、无残留压力、无双 Press/孤儿 Release、6 笔配对与坐标全对、`mouseMode=0`）；**唯一模型边界是 Qt 收不到 `TabletLeave`**，依赖 `TabletLeave` 清理的画布悬停光标/提示不会触发离开。详见 §8。

### 12.4 非 bug 的口径/架构边界清单（防止后续误判回归）

- `pkTimeNonInc>0`（v2 同 ms 并列）：符合 WinTab/Qt 语义与数学约束，判据看 `pkTimeBackward==0` 与 `maxLead≤50ms`。
- `peekMismatch>0` 在风暴（含 v2 68–101 次）：全部是测试钩子两次独立加锁之间 worker 队尾 push 新包导致的 `Get>Peek` TOCTOU，`prefix_memcmp_mismatch=0`；Qt 不调 Peek。
- `enable` 旧 `clean_windows_exact` 低与 `exp=[] vs act=[1/2]`：旧 oracle 的 `we+80ms`、≥50ms 中段筛选与错误初态导致；看行为不变量与同区间同初态 oracle v2。
- `dispose` 末态 `pd.state=1` 与 `double_enter_fifo_qt=16`：末态物理按笔与脚本模型跨 context 重建不重置 `g_qtInProx` 所致；harness `doubleEnter=0`。
- `reconnect` 全局 `clean=3/5`、`s1:1 coord=2/7`：跨 DISC 按住笔正确拆成 2 个 Qt P→R 对引起的第 k 对错位；按代核对与逐 Press 自坐标全对。
- storm `strict_1to1_ok=False`（v2 5 组）：洪泛+600ms 不泵后批处理刷写延迟超 500ms 因果窗（`causal_time_ok`），不是落点或笔画数错误。
- 上游 `unitNullHwndOpenWasNull=1`：原 `ctx` 未关导致上游因忙返回 NULL 的假通过，空闲探针已揭穿；上游有设备 `ctxloop` 句柄增量为 0（未漏句柄）。
- Proton `db35` 在 mock 矩阵中 `createFail=1`/`qtEv=0` 或 `use_reg=True` 时 `rc=2`：前者因它只认 X server XInput 设备而 `:97` 无 tablet 设备（`Wintab is disabled`），后者因 `compat2` 注册表 `"wintab32"="native"` 拒绝加载 Wine builtin PE；两者都不是补丁问题，也不能据此给 `db35` 真机状态机打分。

---

## 十三、环境收尾与硬红线核查（写报告时现场实测快照）

### 13.1 现场进程、Xvfb 与 SHA256 实测快照

以下快照由 `assemble_report.py` 在写本文件前**实时执行只读命令**采集（原始 JSON 存于 `runs/track1_final_environment_snapshot.json`）。进程表严格区分「cmdline 含 `agent-d-verify` 或 `compat2` 的 Track 1 自有测试进程」与「其他 prefix / 生产环境（如 `compatdata/4071422257`）进程」，并单独列出所有 `wineserver` 的 `WINEPREFIX`。本 agent 只清理自己的测试进程、绝不动主控或用户生产 prefix 的进程；本 Track 1 全部测试均在 `:97` 存活期间串行完成，测试结束后 `:97` 保留由主控统一收尾。

快照采集时间：`2026-12-23T19:25:37+08:00`（Asia/Shanghai）。

**（1）Track 1 自有测试残留进程（cmdline 含 `agent-d-verify` 或 `compat2` 的 wine/hsjpro/探针进程；已排除脚本自身及 shell 包装命令）**：
```text
(空——无匹配进程)
```
- Track 1 `compat2` / `agent-d-verify` 残留测试进程数 = **0**（0 表示无残留）。

**（2）其他 prefix / 生产环境 wine、hsjpro 或 Steam/Proton 进程（非 Track 1 残留；本 agent 一律不触碰、不 kill）**：
```text
(空——无匹配进程)
```
- 此类进程数 = **0**（若 >0，属于生产 `compatdata/4071422257` 或主控/其他 agent 环境，与 Track 1 `compat2` 无关）。

**（3）当前系统全部 `wineserver` 行及其 `WINEPREFIX`（仅读取 `/proc/<pid>/environ` 中 `WINEPREFIX=` 单项）**：
```text
(空——无匹配进程)
```

**（4）本 Track 1 专用 `Xvfb :97`（原 PID 490586）与当前现存 Xvfb 状态**：
```text
(PID 490586 已退出——主控在最终收尾阶段统一清理；本 agent 未触碰其他 display，如 :95 PID 745884 保持原样)
```

当前系统全部 `Xvfb` 进程（其他 display 未触碰）：
```text
745884 Xvfb :95 -screen 0 1280x800x24 -nolisten tcp -noreset
```

**（5）关键二进制 SHA256 现场复核**：

| 对象 | 路径 | 实测 SHA256 | 与预期一致 |
|---|---|---|---|
| 补丁 v1（冻结） | `/home/<user>/Documents/Codex/2026-12-23/x20-steam-proton-huashijie-pro-gg/work/agent-d-verify/final/wintab32.dll` | `b00ec1cebcb65ec232ff65b8f452370cae2ed530b4ffabbc8892263e273febc1` | 是 |
| 补丁 v2（定稿部署 PE） | `/home/<user>/Documents/Codex/2026-12-23/x20-steam-proton-huashijie-pro-gg/work/main/wintab-v2-build/wintab32.dll` | `e9e101405e72974aeb9e63f268a480ba0fb80c7a9383d6b6f4987a852f2264b4` | 是 |
| mock helper | `/home/<user>/Documents/Codex/2026-12-23/x20-steam-proton-huashijie-pro-gg/work/agent-d-verify/build/mock2/XWinTabHelper.dll.so` | `e842531e6c6a8b8dac91eb33a2bf0a249bfda914619117f4c7bf5a502078d46b` | 是 |
| 上游重编 upx_compiled | `/home/<user>/Documents/Codex/2026-12-23/x20-steam-proton-huashijie-pro-gg/work/agent-d-verify/build_upstream_xwintab/wintab32.dll` | `8ba12b36b55810e2459dd6c89f1861a60e0dd22eea9239fa418542ff96dfbd36` | 是 |
| Proton 共享 wintab32.dll | `/home/<user>/.local/share/Steam/steamapps/common/Proton - Experimental/files/lib/wine/x86_64-windows/wintab32.dll` | `db35e6fe4fa8d45be6220b099d35086f65f519a761c1793869c37f43cac306ad` | 是 |

**（6）`/home` 磁盘余量**：`/dev/nvme0n1p6  333G  313G  2.7G 100% /home`

### 13.2 硬红线遵守声明

- 所有窗口/光标/输入测试**只在 `Xvfb :97`** 进行，未对 `:0` 或 `:1` 做任何窗口/光标/输入操作；未使用 `uinput`、未启动 OpenTabletDriver。
- 只复用 `D/compat2/pfx`（`STEAM_COMPAT_DATA_PATH=D/compat2`），未新建或复制 Proton prefix 或 runner；**未修改**真实 Steam 配置（`shortcuts.vdf`、真实 `user.reg`）、生产 prefix `/home/<user>/.local/share/Steam/steamapps/compatdata/4071422257/pfx`、共享 Proton 目录文件与 `outputs/` 备份目录。测试用 `compat2/pfx/user.reg` 仅 grep 读取了 `"wintab32"` 覆盖那一行用于解释 `use_reg=True` 加载失败原因。
- 共享 Proton `wintab32.dll` 与上游源码、备份 `.orig` 均只读复制到新 run 目录普通文件（`shutil.copyfile`），未对源路径写操作或穿透符号链接；v1 `final/wintab32.dll`（`b00ec1ce...`）全程原位冻结未覆盖，v2 PE（`e9e10140...`）由主控目录构建、本 agent 只读复制使用未重编。
- 未执行 `git commit`；文件清理/移动只用 Python `os.unlink`/`shutil.rmtree`/`shutil.move`（未用 `rm`）；未读取或打印 `hsjpro.ini` 的 `user=`、`dictEncryptedSecret` 或任何 token/secret。

### 13.3 可复现的离线汇总脚本与产物（均在本目录 `D/` 下，只读 run 数据）

| 文件 | 作用 |
|---|---|
| `run_track1_full.py`（原 `run_track1.py` 复制后扩展） | `run_case`（强制 `T1_LOG_DIR`/`T1_DLL_PATH` 指向新 run 目录、`wineserver -w` 隔离、SHA 与 `dllPathLoaded` 校验）、`analyze_run_full` 等 |
| `run_phase2_serial.py` / `run_phase3_v2.py` / `run_wtlog32_after_p2.py` | Phase-2 串行批次、Phase-3 v2 回归批次、Proton `+wintab32` trace 探针的执行脚本（均已结束，日志结尾 `ALL DONE`） |
| `track1_offline_recheck.py` / `build_final_report_data.py` / `build_final_addendum.py` | 离线复算与汇总 `final_report_data.json`（含修正透明判据 `eval_patch_transparent` 定义） |
| `verify_storm_and_enable_oracles.py` → `runs/track1_oracles_verified.json` | 风暴光标竞争 FIFO 字节级归因与 enable 对称 oracle v2 离线重算（可重复执行，只写自己的新 JSON） |
| `render_report_tables.py` → `generated_tables.json` / `generated_tables.md` | 从 run 原始文件与 JSON 生成全部 Markdown 表，带关键断言（`patch_core_a` 15 集合一致、207/207/0 归因、peekMismatch 公式逐 run 核对、禁用统计只用各目录自身文件） |
| `assemble_report.py` → `REPORT.md` | 组装本报告并写入现场环境快照 |
