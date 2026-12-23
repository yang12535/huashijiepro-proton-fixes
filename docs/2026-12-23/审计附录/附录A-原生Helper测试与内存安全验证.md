# 附录 A：原生 XWinTabHelper 测试与内存安全验证（交付版）

> **【主控交付补充说明】** 本附录正文为子代理 A2 的独立终稿原文（正文部分 sha256 = `8f7d1ef92036508a50149ff88adb6aa0848862cdb857502669a0d9efb76f3536`，47,880 B，343 行，未改一字节），A2 已完成并清理全部自建测试现场。主报告见[画世界Pro-Proton问题优化报告.md](../画世界Pro-Proton问题优化报告.md)，版本总表见[审计附录 README](README.md)。
>
> - **最终生产部署身份【实锤】**：原生 `XWinTabHelper.dll.so` = **v4**，sha256 `e8c5382b7bc2c966b6d073f8852d47b92518b20e93e843e71ada77c48e7ad313`（101,688 B），源码 `XWinTabHelper.c` sha256 `c2f1e7cdacd9dfa547766732a8160babe7076cbdc0ed6a183f096cd678f2bb30`。已写入生产 `system32/XWinTabHelper.dll.so`、`outputs/backup-20261223-153226/patched-binaries/` 与 `manifest.json` 的 `backups.helper.deployed_sha256`。构建说明见 [BUILDING.md](../../../src/xwintab-hardened/BUILDING.md)。
> - **四个 helper 版本严格区分**：v1 `295f0c2a5e2c9ac36d464f502d1c5d095868501adae6464ff4b695a676308175`（`input_itr.rem` 剩余 class **条数**误比 `sizeof` **字节数**，「启动看脸」选不到真笔的直接代码根因；Pass 1 找 `ProximityClass` 恒失败回退 Pass 2 属无害冗余）→ v2 `ac7d42ea479a4041b1209a4d9c8c42085df4d81453f12e9746c26165ba72426a`（源码 `ec89444f…`，修 `rem`，QDS/OD 解析有越界读面）→ v3 `b8ccdda7f3966f25e7bb875519b01990b7cf7e72a74088b2e9f3d2ca22a19b44`（源码 `57babd10…`，QDS 纯整数预校验+原子 fail-closed，未加 OD 守卫）→ **v4 `e8c5382b…`**（QDS 与选设备代码与 v3 逐字节一致，新增 OD `num_classes <= 2*reply->length` 守卫，`XWinTabHelper.c:496`）。正文若出现「v2 修复并在 v4 回归」（§12）指 `rem` 修复始于 v2、最终由 v4 承载，不是部署 v2。
> - **主控独立交叉验证（与 A2 互补，均为【实锤】）**：主控另起独立线级 PoC 复核了核心结论——① QDS：v2 在 4 组精确分配（32/40/68/72 B）回复下全部 ASan `heap-buffer-overflow` READ（rc=23），另 1 组未知类回复发生非原子部分更新（`buttonsState` `0x12345678`→`0x2`）；v3 与 **v4** 全部 7 场景 `rc=0`、0 LSan，畸形用例 `buttonsState` 与 `axisCache` 哨兵逐字节不变且 `query_device_state_sync` 活性返回值 `ok=1`（结果 JSON 在工作区 `work/main/wire-test/wire_results.json` 与 `v4_wire_results.json`）。② OpenDevice：v3 在 `length=0,nc=1`（32 B 分配）与 `length=1,nc=40`（36 B 分配）下 ASan 越界；v4 均干净返回 `n=0`，合法 mode 0 与紧边界 `length=1,nc=2`（`num_classes == 2*length`）在 v3/v4 输出数组完全一致（工作区 `work/main/od-wire-ab/od_wire_ab_results.json`）。③ 主控对 QDS 跑了 **1,000,000 次**紧凑分配 fuzz（合法 583,609 例与独立参考模型 100% 一致，畸形 416,391 例 100% 原子拒绝、0 ASan/UBSan/LSan，工作区 `work/main/helper-v3-build/logs/qds_fuzz_v3.log`）。注：A2 线级 `qds_wire` 的 mode 3 是**合法 Valuator-only** 回复（28 B、nv=6），其预期结果本来就是更新前 6 个轴（故 `cache_same=0`）且尾部哨兵不动、按键不变；畸形 mode 0/1/4/5 才全部要求 `btn_same=1 && cache_same=1`。
> - **重要边界纠偏（覆盖正文 §12 第 4 条括号内的乐观假设）**：主控的生产路径冒烟 `smoke_v3`（17/17 通过）是在**没有物理数位板的隔离 Xvfb `:94`** 上运行真实 `hsjpro.exe`（SLR4 容器 + Proton `run`），确认了生产 `wintab32.dll`（PE v2）与生产 `XWinTabHelper.dll.so`（v4）被实际加载、`WTOpenW` 打开句柄成功、`activeApi=1 success=true`、71 秒存活无崩溃、退出清理无残留。真机 `:0` 上主控只做了**只读探针**（`Load`/`GetSelectedDevice`/`Shutdown`，见正文 §9），两轮选中 `id=10`、参数完整。主控**没有**在真实桌面 `:0` 落笔绘画、移动光标、物理拔插 USB、验证真实压感曲线或 X server 原生硬件 `ProximityIn/Out` 投递。因此正文 §12 中「真机 Prox 订阅/投递由主控生产冒烟确认」「物理拔插与压感由主控真机冒烟验证」**并未由主控冒烟覆盖，仍属【待验证】**，已列入主报告「3 分钟真机验收清单」由用户在真实桌面完成。

---

# 画世界 Pro 数位板补丁 — 原生 XWinTabHelper 独立验证终稿（Track 2 / A2）

- 报告完成时间：2026-12-23 19:33（Asia/Shanghai，UTC+8）
- 验证代理：`/root/a_helper_native_verify`
- 验证根目录：`work/agent-a2-verify/`（下文 `logs/...`、`v4-src/...` 等相对路径均相对于此目录；`R` 指仓库根 `x20-steam-proton-huashijie-pro-gg`）
- 证据标注约定：**【实锤】** = 本代理在本机实际运行并有日志/反汇编/哈希证据（或由主控提供明确落盘日志并已指明归属）；**【机制推断】** = 基于源码与协议/X11 模型的分析推论；**【待验证】** = 本 Track 未覆盖、需由生产冒烟或特定硬件环境确认的边界。

---

## 1. 最终结论与生产版本身份

**总结论：PASS。** 最终生产版 helper **v4** 通过本代理全部独立回归：**0 ASan / UBSan / LSan 错误（全程 0 条 LSan suppress 规则）**，宿主与生产容器 SteamLinuxRuntime_4 内 `dlopen` 及 5 个导出符号 `dlsym` 100% 成功；本代理在测试过程中发现并最小复现的两个协议回复解析越界读（v2 的 QDS 越界读、v3 的 OpenDevice `class_info` 越界读）均已在 v4 中闭环修复并实测归零。

### 1.1 最终生产部署版本（v4）

- **helper `.so` SHA256（最终生产版）**：`e8c5382b7bc2c966b6d073f8852d47b92518b20e93e843e71ada77c48e7ad313`
- **大小**：`101,688` 字节；ELF BuildID：`dfe5d6ce23becdf202dc549698f0596de4bb55ca`
- **配套源码 `XWinTabHelper.c` SHA256**：`c2f1e7cdacd9dfa547766732a8160babe7076cbdc0ed6a183f096cd678f2bb30`
- **构建产物路径**：`R/work/main/helper-v4-build/XWinTabHelper.dll.so`（源码 `R/work/main/helper-v4-build/src/XWinTabHelper.c`）
- **5 个 spec 导出符号（`nm -D` 全部存在，`T` 导出）**：`Load`、`GetSelectedDevice`、`BeginEvents`、`CheckEvents`、`Shutdown`（另有 Wine spec 工具链生成的 `D __wine_spec_nt_header`）。
- **生产部署一致性【实锤，只读核验】**：在 `2026-12-23T19:26:17+08:00` 只读 `sha256sum` 核对（部署动作由主控完成，本代理全程未写 prefix 或 `outputs/`）：
  - 生产 prefix `.../compatdata/4071422257/pfx/drive_c/windows/system32/XWinTabHelper.dll.so` = `e8c5382b...`（v4 已部署）。
  - `outputs/backup-20261223-153226/patched-binaries/XWinTabHelper.dll.so` = `e8c5382b...`；`outputs/.../patched-source/XWinTabHelper.c` = `c2f1e7cd...`。
  - 生产 prefix `wintab32.dll` = `e9e101405e72974aeb9e63f268a480ba0fb80c7a9383d6b6f4987a852f2264b4`（PE `wintab32.dll` v2 冻结不变，不在本 Track 改动范围）。

### 1.2 版本链与历史演进（明确区分四个版本，勿混淆）

| 版本 | `.so` SHA256 | 大小 (B) | 源码 SHA256 | 定位与修复/缺陷状态 |
|---|---|---:|---|---|
| **v1** | `295f0c2a5e2c9ac36d464f502d1c5d095868501adae6464ff4b695a676308175` | — | `fc0a27fdb8fa1b06e7efa440f3380150b93c7c7b818f1f478f7438c1eb1016ee` | **历史 `rem` bug 版**。`input_itr.rem`（剩余 class 记录条数）被误当字节数与 `sizeof(...)` 比较，导致「启动时看脸选不到真笔」（Bug 1）。Pass 1 在 `ListInputDevices` 里找 `ProximityClass` 恒失败、回退 Pass 2 属无害冗余。 |
| **v2** | `ac7d42ea479a4041b1209a4d9c8c42085df4d81453f12e9746c26165ba72426a` | 101,824 | `ec89444f362cdc86d0ffe74534d6e29dd6f0ecc83c46bd6a4c2b44db33e9642c` | **中间版**：修复 `rem`（`xi1_input_info_stride` + `check_devices` 字节预校验），**但 QDS `apply_query_state_reply` 存在越界读与非原子部分应用，OpenDevice `get_event_classes` 也有同源越界读面**（Bug 2、Bug 3 前身）。主控与本代理的线级实测均证实 QDS 多场景 ASan heap-buffer-overflow。 |
| **v3** | `b8ccdda7f3966f25e7bb875519b01990b7cf7e72a74088b2e9f3d2ca22a19b44` | 101,688 | `57babd10287fca897e0af6e5de5f579853b1dae3451fb8189dfd4289269bf759` | **中间版**：QDS 改为纯整数全量预校验 + 手动游标 + 原子 fail-closed（不再调 `input_state_next`），选设备同 v2；**但未加 OpenDevice `num_classes` 守卫**。主控线级实测 `length=0,nc=1` 与 `length=1,nc=40` 两组 ASan heap-buffer-overflow；本代理独立线级与紧凑 malloc 亦复现（`v3:502`）。 |
| **v4（最终生产）** | **`e8c5382b7bc2c966b6d073f8852d47b92518b20e93e843e71ada77c48e7ad313`** | **101,688** | **`c2f1e7cdacd9dfa547766732a8160babe7076cbdc0ed6a183f096cd678f2bb30`** | **最终版**：QDS 与选设备代码与 v3 逐字节一致（`handle_event` 亦未动），仅 `get_event_classes` 新增守卫 `num_classes < 0 或 (size_t)num_classes > 2u * (size_t)reply->length` 时 `free(reply); return 0;`（2 字节/条 `InputClassInfo`），合法回复零误拒。 |

---

## 2. 测试环境、编译参数、Sanitizer 与隔离纪律

- **宿主环境【实锤】**：Ubuntu 24.04，glibc `2.39`（`Ubuntu GLIBC 2.39-0ubuntu8.13`），内核 `7.0.0-44-generic`，`gcc (Ubuntu 13.3.0-6ubuntu2~24.04.2) 13.3.0`。
- **统一编译 flags（`-Werror` 下零警告通过）**：
  ```bash
  -O1 -g -fsanitize=address,undefined -fno-omit-frame-pointer -Wall -Wextra -Werror -Wno-unused-function \
  -I work/agent-a2-verify/include -I work/agent-a2-verify/include_xcb -I work/agent-a2-verify/v4-src \
  -l:libxcb.so.1 -l:libxcb-xinput.so.0 -lpthread
  ```
  真实 E2E 额外链接 `xlib_sender.c` 与 `-l:libX11.so.6 -l:libXi.so.6 -l:libXtst.so.6`。测试桩 `include/windef.h` 定义 `WINAPI` 为 `__attribute__((ms_abi))`。ABI 断言 `sizeof(EventInfo)==32`、`sizeof(DeviceInfo)==48` 通过。
- **Sanitizer 环境**（每次运行前 `ulimit -c 0`）：
  `ASAN_OPTIONS=detect_leaks=1:exitcode=23:print_stacktrace=1`、`LSAN_OPTIONS=exitcode=23`、`UBSAN_OPTIONS=print_stacktrace=1:halt_on_error=1`。
  （compiler-rt 中 ASan 与 LSan 的 `exitcode` 共用 `common_flags.exitcode`，必须同值，统一为 `23`。）
- **LSan suppress 明细：0 条规则、未使用任何 suppress 文件**。
  - LSan 阳性对照【实锤】（`bin/lsan_positive_control` 故意丢失指针分配 12345B）：正确报 `Direct leak of 12345 byte(s)`、`rc=23`（`logs/lsan_positive_control.log`），证明 LSan 不是「假绿」。
- **防 `#include` 误搜旧源码**：为 v4 建隔离目录 `v4-src/`，只放 v4 `XWinTabHelper.c`（sha `c2f1e7cd...`）+ `XWinTabTypes.h` 和复制进来的测试 `.c`。`nm` 验证所有 v4 测试二进制均含 `xi1_input_state_stride` 和 `xi1_input_info_stride`；`nm -S` 确认 `od_wire_v3_ext` 的 `get_event_classes` 大小 `0x91b` 而 `od_wire_v4` 为 `0x9c1`（日志 `logs/v4_build_and_provenance.log`）。
  - 注：部分测试源码内历史打印字符串字面量仍含 `V3`/`v2`（如 fuzz 横幅 `QDS_TIGHT_FUZZ_V3`、断连脚本末尾 print `ALL_DISCONNECT_SCENARIOS_V3_PASS`），但被测二进制均编译自 `v4-src/`、日志文件与 JSON 键均标 `_v4`，证明对应最终哈希。
- **隔离红线**：v4 全部 X 测试只用自建自管的 Xvfb **`:95`**（`1280x800x24 -nolisten tcp -noreset`）、确认不存在的不可达显示 **`:93`**、私有假服务器 socket **`:193`**（`/tmp/.X11-unix/X193`）。v4 全程未用 `:94`，绝未连接/开窗/查询/发输入到 `:0`、`:1`、`:97`。
  - （历史标注：v2 阶段早期断连测试曾在当时空闲、由本代理自建自管的 `:94` 上跑过一次并关闭，结果为 `7.0ms` 检出/`674.4ms` 重连等，记录于 `logs/disconnect_summary.json`；v3/v4 均改用 `:95`。）
  - 全程未用 `uinput`、OTD、`git commit`；临时清理只用 Python `os.unlink`/`shutil.rmtree`；容器测试设私有 `PRESSURE_VESSEL_VARIABLE_DIR` 并测后删除（`pv-var-v4-elf`、`pv-var-v4-prod` 均已确认清理）。

---

## 3. 前 A 参考测试审阅与 `axisCount < 3` 越界审计

### 3.1 前 A 测试审阅【实锤源码审阅】

- `/tmp/xwt-tests/test_helper_units.c`（备份于 `src/test_helper_units.c`）：结构体字段名匹配，但写死 `axisCount=8`、`device.id=14` 绕过真实 `Load` 选设备；`g_data.connection=NULL` 使 `check_events` 在 `:385` 早退，**测不到 15ms `MORE_EVENTS` 超时分支**；`detail` 形参窄化，未测 `detail=0/>=33`。故本代理自写 `test_units_asan.c` 覆盖。
- `/tmp/xwt-tests/test_helper_xi_real.c`：在 `:122`、`:213` 手工绑 id=6 并强行写 `g_data.axisCount=2`，绕过 `check_device` 的 `axes_len < 3` 拒绝条件（v4 `:702`），测的不是 `Load()` 正常能选的设备；且依赖外部 `DISPLAY`、Xvfb 无 ProxClass 跳过 ProxIn。其「100x FD 不增」合理思路已由本代理在隔离 `:95` + ASan/UBSan/LSan 下自写 `test_real_xvfb_asan.c` 重实现并扩展。

### 3.2 `axisCount < 3` 是否越界？结论：不越界【实锤源码 + ASan 实测】

- 正常入口：`check_device` 在 `:702` 与 `:709` 强制 `axes_len >= 3` 才设置 `g_data.axisCount`（`:724`）。
- 即使外部强设 `axisCount=0/1/2`，所有 `g_axisCache[...]` 读写都有 `axisCount` 门控：
  - `emit_pending` 校准读 `g_axisCache[2]` 要求 `pspan > 0 && g_data.axisCount >= 3`（`:251`）；输出投影 `x/y/pressure/xTilt/yTilt` 分别按 `axisCount >= 1/2/3/4/5` 门控（`:267–271`），压力不满足时取 `pmin`。
  - `emit_pending` 内两处 `g_axisCache[2]` 写入（`:277–282`）、`ButtonRelease detail=1` 写 `g_axisCache[2]`（`:362`）、`ProximityOut` 写 `g_axisCache[2]`（`:367`）全部包在 `if (g_data.axisCount >= 3)` 中。
  - `apply_valuators`（`:119–127`）限制 `count = min(num_valuators, 6u)` 且仅写 `axis < MAX_AXES(256) && axis < axisCount`；`apply_query_state_reply`（`:204`）`j >= axisCount || j >= MAX_AXES` 即 `break`。
- 实测：单测 `axisCount 0..6` 精确通过；实连 `:95` 强设 `axisCount=1`、`axisCount=0` 各发真实事件产生 1 次回调、字段零投影精确，0 ASan/UBSan（`logs/e2e_real_v4.log`）。

---

## 4. Bug 1（v1 `rem` 逻辑 bug）与选设备行为

### 4.1 根因与最小复现【实锤】

- libxcb `xcb_input_input_info_next`（`libxcb-xinput.so.0` `0xe9f0`）反汇编：`ea04 call input_info_sizeof` 算字节步长推进 `data`，但 `ea09 subl $0x1, 0x8(%rbx)` 对 `rem`（迭代器偏移 `+8`）**每次减 1**。`rem` 是剩余 class **记录条数**，不是字节数。
- v1 `check_device` 却判断 `rem < sizeof(...)`（8/4/8），导致 stylus 的 `ValuatorInfo` 之后尾随 class 记录不足 7 条（`rem < 8`）时被拒。
- v1 最小复现（`v1-archive/logs/bug_minimal_repro_v1.log`）：尾随类数 `R_after = 0..6` 时 `ValuatorInfo` 处 `rem = 1..7` **7/7 全部漏选 stylus（`selected stylus=0`）**，`R_after>=7` 才选中，`bug1_rem_misuse_reproduced=1`（程序返回 `rc=2` 是测试三元设计返回码，非崩溃）。
- 真机交叉印证【实锤：主控 `:0` 只读探针日志】：v1 下真机 CTL-472（`056a:037a`）`xwayland-tablet stylus:14`（id=10）排第 9 个设备，轮到其 Valuator 时 `rem=5 < 8` 被拒，`Load()=1` 但 `selected=NULL`（主控 `:0` 实测报告）；`rem` 修复后真机只读探针 `R/work/main/real_device_probe/deployed_prod_probe.log` 两轮均选中 `id=10`。

### 4.2 v2/v3/v4 修复与 v4 选设备回归【实锤】

- 修复保留至 v4：`xi1_input_info_stride`（`:612–623`）Key=8 / Button=4 / Valuator=`8+12*p[2]` / 未知 class 0 fail-closed；`rem` 只判 `>0` 并按条数 `-1`；只保留**第一个** `ButtonInfo` 和**第一个** `ValuatorInfo`（防 X server `CopySwapValuatorClass` 按 `VPC=20` 拆块时尾部 chunk 覆盖 X/Y/压力，`Xi/listdev.c:235–237`）；`check_devices`（`:728–795`）先在精确 `32 + 4*r->length` 字节内用纯整数偏移预校验全部 class 记录与紧凑名字（`1+len` 步长无逐项填充）后才调 `check_device`。
- v4 回归（`bin/selection_regression_v4`，`logs/selection_regression_v4.log`，rc=0，0 sanitizer）：
  - **65/65** 种前后键盘 class 排布组合全部选中 stylus **id=14**；stylus 严格排最后且只尾随 1 条 4B `ButtonInfo`（旧 v1 `rem=2` 必拒）也选中。
  - `nButtons<=32` cap、压力 min/max=`257/8191`（非零 min）、`hasTilt`、`axes_len>=3`、`device_use`（2/3/4）、`device_id`（1..127）全过；23 轴 20+3 拆块保留首个 `ValuatorInfo`（`axisCount=20`，轴范围不错位）。
  - `check_devices` **10 万次**精确 `calloc(32+4*r->length)` 畸形 `ListInputDevices` fuzz：`accepted=1108`，0 ASan/UBSan/LSan。
  - `bug_minimal_repro_v4`（`logs/bug_minimal_repro_v4.log`）：`R_after=0..9` 全选中，`bug1_rem_misuse_reproduced=0`（rc=2 因 `bug2_pass1_dead_reproduced=1` 三元设计）。
- **Pass 1 恒回退 Pass 2【实锤】**：`ListInputDevices` 的 `CopySwapClasses`（`Xi/listdev.c:270–287`）只序列化 Key(0)/Button(1)/Valuator(2)，从不发 `ProximityClass(4)`，故 `require_prox=1` 的 Pass 1 恒不命中回退 Pass 2。两次扫描共用同一 `dev_list_reply` 内存缓冲（`setup` `:839–841`），**无额外 X server 往返**，属无害冗余；真正的 Proximity 订阅在 `OpenDevice` 的 `get_event_classes`（`Xi/opendev.c:131–134` 会检查 `dev->proximity`）生效。
- **`XWINTAB_DEVICE` 语义【实锤】**：精确 `strncmp` **区分大小写的完整全名匹配**（长度也须相等，不是子串）。`Wacom Intuos Stylus` 匹配，`wacom intuos stylus` 与 `Stylus` 均不匹配（返回 `selected=NULL`）。设了它仍要求 `device_use`/`axes_len>=3` 等硬件条件。建议平时**不设**，走自动 `stylus`/`pen` 匹配。

---

## 5. Bug 2（QDS 越界读）与 Bug 3（OpenDevice 越界读）实证及 v4 归零

> 重要定性【机制推断 + 实锤边界】：这两处 OOB 都是**畸形 X server / X 代理回复触发的解析器防御纵深缺口（纯越界读、无越界写）**，正常 X server 会生成自洽回复，**与用户现网「选不到设备」或断笔 bug 无关**（现网选不到设备的根因是已修复的 Bug 1 `rem` 逻辑错误）。加固它们是为了彻底封死畸形回复导致的 Wine 进程崩溃或状态污染面。

### 5.1 Bug 2：`QueryDeviceState` `apply_query_state_reply`（v2 有 → v3 修、v4 保持）

- 根因【实锤：反汇编 + ASan】：v2 使用 `input_state_next`/`classes_iterator`，`rem` 耗尽不置 NULL，`input_state_sizeof` 对 Key/Button 盲读 36B、Valuator 按 `4+4*nv`、未知 `class_id>=3` 返回步长 0；且边遍历边改全局状态，导致越界读与非原子部分写入。早期「大缓冲 fuzz」因分配缓冲远大于 `32+4*length` 掩盖了越界；改为精确 `malloc(32+4*length)` 后稳定复现。
- v3/v4 修复（v4 `XWinTabHelper.c:138–211`）：`xi1_input_state_stride`（KEY/BUTTON=36、VALUATOR=`4+4*p[2]`、其他=0）先对全部 `num_classes` 条记录做纯整数边界预校验（每步先查剩余 ≥4B，越界或 stride=0 立即 `return` 不改任何状态），全部通过后才用同一游标应用 Button（`nb` cap 32）与 Valuator 状态——完全不调用 `input_state_next`。
- **紧凑 malloc 最小复现（`malloc(32+4*length)` fork 子进程）对照【实锤】**：
  - v2（`logs/qds_oob_summary_v2_rerun.log`）：case 0..3 **4/4 `child_exit=23` ASan heap-buffer-overflow**（行号 `v2:138/148/161`，32/40/68/72B 边界），`oob=4/4`。
  - v4（`logs/qds_oob_summary_v4.log`）：case 0..3 全部 **`child_exit=0`（0 ASan abort）**，case 4 阳性对照 `buttonsState=0x2` 精确，`oob_cases_caught_by_asan=0/4 positive_control_clean=1`；`logs/qds_v4_case_0..4_asan.log` 全部 **0 字节**（0 ASan/LSan）。v3 同测亦为 `0/4`（`logs/qds_oob_summary_v3.log`）。
- **QDS 线级 PoC（零 mock，真实 `libxcb` 从私有 socket `:193` 读回复并自行分配）v4 重跑【实锤】**：
  - 二进制 `bin/qds_wire_v4`（编译自 `v4-src/qds_wire_fake_server_poc.c`），mode 0..5 全部 **`rc=0`、`MODE n VERDICT PASS`**、`detect_leaks=1` 0 泄漏（日志 `logs/qds_wire_v4_mode0..5.log`、汇总 `logs/qds_wire_v4_summary.log`）：
    - 畸形 mode 0/1/5：`qds_sync_ok=1` 且 `buttonsState=0x13579bdf (btn_same=1) cache_same=1`（状态未变）。
    - 合法 mode 2：`buttonsState=0x6`（精确更新）；合法 mode 3：`cache_same=0`（6 轴值精确应用）。
    - mode 4（前合法 Button + 后未知 class 9）：v2 曾非原子部分应用把 `buttonsState` 改成 `0x6`（`logs/qds_wire_v2_mode4.log` `VERDICT FAIL`），v4 为 `btn_same=1 cache_same=1` **原子拒绝**。v2 在 mode 0/1/5 均 `rc=23` ASan OOB（`logs/qds_wire_v2_mode*.log`）。
- **30 万次精确紧凑分配参考模型 + 原子性 fuzz（v4 重跑）【实锤】**：
  - `bin/qds_tight_fuzz_v4`（源码 `v4-src/qds_tight_fuzz_v4.c`，固定 `seed=0xC0FFEE23`，120k 合法 + 180k 畸形，`axisCount` 随机含 `-2/0..8`，每次比对 `g_buttonsState` 与全部 256 个 `g_axisCache`），日志 `logs/qds_tight_fuzz_v4.log`，rc=0、0 sanitizer：
    ```
    QDS_TIGHT_FUZZ_V3 seed=0xC0FFEE23 iters=300000 valid_applied=139265 (changed=113901) atomic_fail_closed=160735 (fail_short_hdr=12288 fail_unknown_class=110411 fail_stride_oob=38036) zero_class_valid=9648 mismatches=0
    ```
    各项计数与 v3 同种子运行**完全相同**（证明 `apply_query_state_reply` 在 v3/v4 间行为一致，`mismatches=0`）。`test_units_asan_v4` 另跑 20 万大缓冲随机回复（含未知类）`changed=74949`（v2 为 `189323`；下降原因正是未知类现在原子 fail-closed 不部分改写状态，属预期语义变化）。

### 5.2 Bug 3（本代理在 v3 新发现）：`OpenDevice` `get_event_classes` 越界读 → v4 归零

- 根因【实锤】：`OpenDevice` 返回的 `xInputClassInfo`（XCB `xcb_input_input_class_info_t`）**每条 2 字节**（`class_id`@0、`event_type_base`@1），libxcb 回复堆分配精确为 `32 + 4*reply->length` 字节；而 `xcb_input_open_device_class_info_length(reply)` 直接读 payload 第 8 字节 `num_classes`，不按 `length` 裁剪。v3 `get_event_classes` 直接按 `num_classes` 循环读 `info[i].class_id`（`v3:502`），当 `num_classes > 2*reply->length` 时越出 libxcb 堆块读。
- v4 修复（`helper-v3-to-v4.patch` 唯一改动，v4 `:490–503`）：
  ```c
  int num_classes = xcb_input_open_device_class_info_length(reply);
  if (num_classes < 0 || (size_t)num_classes > 2u * (size_t)reply->length) {
      free(reply);
      return 0;
  }
  ```
  守卫在 `free(reply)` 后才返回 0，既不泄漏 reply 也不向 `out` 写部分结果。
- **零误拒数学证明【机制推断，已被实测佐证】**：合法回复 `j` 条 2B 记录共 `2*j` 字节，`length = ceil(j/2)` 个 4B word，恒有 `j <= 2*ceil(j/2)`（即 `num_classes <= 2*length`，`j` 偶数取等号、`j` 奇数富余 1）。因此合法回复数学上零误拒。真实 `:95` `OpenDevice` id=6 回复恰好 `num_classes=4, length=2`（精确取等号），v4 实测正常返回 3 个事件类、100 次完整 `BeginEvents` 零误拒【实锤】。
- **线级 `od_wire` 零 mock A/B 实测（真实 `libxcb` 从 `:193` 分配回复）【实锤】**：
  - 用同一份扩展测试源码（`od_wire_poc.c`）分别在 `v3-od-extra/`（v3 源码）与 `v4-src/`（v4 源码）编译 `bin/od_wire_v3_ext` 与 `bin/od_wire_v4`，日志 `logs/od_wire_v3_vs_v4_matrix.log` 及 `logs/od_wire_v3_ext_mode*.log`、`logs/od_wire_v4_mode*.log`：

| mode | `length` (word) | `num_classes` | 精确分配 | 内容 | v3（`od_wire_v3_ext`） | v4（`od_wire_v4`） |
|---|---:|---:|---:|---|---|---|
| 0 | 1 | 1 | 36B | 合法 Button | rc=0 `n=2 out=[1605,1606,0,0,0]` | rc=0 `n=2 out=[1605,1606,0,0,0]`（一致） |
| 1 | 0 | 1 | **32B** | 无数据冒称 1 类 | **rc=23 ASan heap-buffer-overflow READ size 1，`0 bytes after 32-byte region`，`v3:502`** | **rc=0 `n=0 out=[0,0,0,0,0] conn_err=0`，0 泄漏** |
| 2 | 1 | 40 | **36B** | 4B 区冒称 40 类 | **rc=23 ASan heap-buffer-overflow，`0 bytes after 36-byte region`，`v3:502`** | **rc=0 `n=0 out=[0,0,0,0,0] conn_err=0`，0 泄漏** |
| 3 | 2 | 4 | 40B | 合法 4 类（Button/Val/Prox/Other） | rc=0 `n=5 out=[1605,1606,1607,1610,1611]` | rc=0 `n=5 out=[1605,1606,1607,1610,1611]`（一致） |
| **4** | **1** | **2** | **36B** | **临界相等 `nc == 2*length`**（Button+Valuator） | rc=0 `n=3 out=[1605,1606,1607,0,0]` | **rc=0 `n=3 out=[1605,1606,1607,0,0]`（临界合法不误拒）** |
| **5** | **1** | **3** | **36B** | **超界 1 条 `nc = 2*length+1`** | **rc=23 ASan heap-buffer-overflow，`0 bytes after 36-byte region`，`v3:502`** | **rc=0 `n=0`（原子拒绝，无部分输出）** |

  - v3 mode 1 的 ASan malloc 栈包含 `xcb_wait_for_reply (libxcb.so.1+0xde6d)` → `get_event_classes :482`（证明分配确实来自 libxcb 的精确 reply `malloc`）。
  - 主控独立线级测试（`R/work/main/od-wire-ab/`）同样测得 v3 `length=0,nc=1` 与 `length=1,nc=40` 两组 `rc=23` OOB、v4 全 `rc=0` 且合法输出一致、0 泄漏。
- **紧凑 malloc fork 复现 `od_oob_minimal_repro`【实锤】**：
  - v3：`oob_cases_caught_by_asan=2/2`（case 0/1 `child_exit=23`），见 `logs/od_oob_summary_v3.log`。
  - v4（`logs/od_oob_summary_v4.log`）：case 0/1 `child_exit=0` 返回 `n=0`，case 2 合法对照 `n=5 out=[1605,1606,1607,1610,1611]`，`oob_cases_caught_by_asan=0/2`；`logs/od_v4_case_0..2_asan.log` 全部 **0 字节**（0 ASan、0 LSan）。
- 风险边界【机制推断】：`get_event_classes` 只在 `BeginEvents` → `select_events` 每次连接/重连执行一次；`classes[5]` 写侧有 `count+1/+2 <= max_classes` 上限绝不越界写栈。正常硬件/正常 X server 不触发，属纵深防御加固。

---

## 6. 纯用户态协议矩阵、畸形边界、Fuzz（`test_units_asan_v4`）

- 二进制：`bin/test_units_asan_v4`，运行 `rc=0`，约 45s，全部 `[OK]`，`=== ALL UNIT/SANITIZER TESTS PASSED ===`，0 ASan/UBSan/LSan（完整日志 `logs/units_asan_v4.log`）【实锤】。
- 6 轴模拟（X/Y/Pressure/TiltX/TiltY/Wheel，`axisCount=6`），压力轴 `min` 分 `0` 与 `257`（`max=8191`）两组实测：
  - **2a 完整 6 轴笔画**：`ProximityIn`（`MORE_EVENTS=1` 带尾随 `DeviceValuator` 链 + 无尾随立即 emit 两种）→ Motion → `BP(detail=1)` + 分 3 片不同 `first_valuator` 顺序的 valuator → 12 帧带压感 Motion → 侧键 `BP/BR(detail=2/3)`（`MORE` 与非 `MORE` 混合）夹在笔画中间 → `BR(detail=1)`（侧键 bit 仍置位）→ `ProximityOut`。两组均 `emits=19, (0,0,0) jumps=0`：
    - `g_axisCache` 只在 `DeviceValuator`（`apply_valuators`）或 `QueryDeviceState` 更新，侧键非 valuator 事件不清 x/y/pressure，故无 `(0,0,0)` 跳点。
    - `ProximityIn` 的 `MORE_EVENTS` 处理与其它非 valuator 事件一致（`:381`）：`device_id & 0x80` 为 1 时挂起等待闭合（或下一个非 valuator 先 flush `:344`），为 0 时立即 emit；`ProximityIn` 连接存在时还会先 `query_device_state_sync()`（`:347`）。
    - 压感精确规则【源码核实】：helper 输出的是原始轴值 `out.pressure`；当 `ProximityOut` 或 `!(buttonsState & 1u)`（无笔尖 tip 位）时，`emit_pending` 强制 `out.pressure = pmin` 并把 `g_axisCache[2]` 重置为 `pmin`（`:273–284`），`BR(detail=1)` 本身也在 `:362` 把 `g_axisCache[2]` 设为 `pressureAxis.min`。即 `pmin=0` 时归零为 `0`，非零 `pmin` 时压到下限 `pmin`（不是字面常数 0）。`BR(detail=1)` 保留已置位的侧键 `buttonsState` 位，`ProximityOut` 则 `buttonsState=0`、`pressure=pmin`。`DVC_NPRESSURE` 归一在 PE `WinTab.c` 侧处理。
  - **2b 无 ProximityClass 的 XWayland stylus 模型**：从不发 ProxIn/Out，只发带压感 Motion 与 `BP/BR(detail=1/2/3)`（含 valuator `MORE=1` 后接 ButtonPress 闭合、独立 `MORE=0` ButtonPress）。实测首事件正常 emit、无 tip 时压感压到 `pmin`、侧键保压感、松 tip 后来非零压感 valuator 仍输出 `pmin`、flush 顺序精确、`(0,0,0)` 跳点 = 0。
  - **2c 畸形/边界（无真实 bug，保护均生效）**：
    - `detail = 0, 32, 33, 34, 64, 128, 255`：**0 UBSan shift 错误**——源码 `:356`、`:360` 有 `if (event->detail >= 1 && event->detail <= 32)` 显式守卫，移位 `1u << (detail - 1)` 不会负数或 ≥32。
    - `first_valuator ∈ 6..255` × `num_valuators ∈ 0..255`：canary 100% 未动，0 ASan 越界写（`apply_valuators` 上限 6 且 `axis < axisCount` 门控）。
    - `MORE_EVENTS=1` 挂起中插入错误设备（含错误设备闭合 valuator）、其它 `response_type`（0..255 扫描）、伪造 `xcb_generic_error_t`、`0x80` SendEvent 包：0 错误 emit / 0 误 flush，原组只 emit 一次。
    - **15ms 超时兜底（真实 `:95` XCB 连接）**：`MORE_EVENTS=1` 后不来闭合事件，`CheckEvents(100)` 实际阻塞 **15ms** 后 **emit 恰好一次** `(x=1111, y=2222, p=3333)`；紧接着 `CheckEvents(50)` 只耗时 5ms 且 **0 额外 emit**（不重复 emit、不丢坐标）。对应 `check_events` `:387–394` poll 超时裁剪与 `:416–420` 超时 emit。
    - **150ms 限流 QDS 校准**：仅压力活动态与 tip 位不一致且距上次查询 `>=150ms` 触发（`:250–261`）。实连测 `<150ms` 不一致查询 `0` 次、`>150ms` 查询 `1` 次并刷新时间戳。
    - **2s 活性探测**：无效 `id=99` 触发 1 次 QDS（`BadDevice`）使 `CheckEvents` 返回 `0`（USB 拔出信号给 worker），XCB 连接仍健康；活着的 `id=6` 返回 `1`。
    - **10,000 包释放验证**：队列塞入 5,000 个 `BadWindow` X error（`response_type=0`）+ 5,000 个核心 `ClientMessage`（`rt=161`），`check_events` 全部消费并 `free`（`:409–415`），0 回调、LSan 0 泄漏。
    - **25 万条 `handle_event` 随机 fuzz**（固定 seed `0x20261223`，128B 缓冲伪造 `device_valuator`/`key_press`/core/error/`0x80` 指针，避免测试自身越界）：`total emits=55343, BP=13445 BR=13712 ProxIn=7427 ProxOut=7290 Motion=13469`，0 ASan/UBSan 错误、0 崩溃、0 不变量违背，与 v3 完全一致。

---

## 7. 真实 Xvfb `:95` E2E（`test_real_xvfb_asan_v4`）

- 二进制 `bin/test_real_xvfb_asan_v4`：`rc=0`，末尾 `=== ALL REAL :95 E2E TESTS PASSED ===`，0 ASan/UBSan/LSan（0 suppress）（日志 `logs/e2e_real_v4.log`）【实锤】。
- **`:95` 真实设备列表（`ListInputDevices`：`xi first_event=66, first_error=129, ndevices=6, length=76 words`）**：
  - `id=2` `Virtual core pointer`（`use=0` master，axes=2，`OpenDevice` 回 `BadDevice`）
  - `id=3` `Virtual core keyboard`（`use=1` master，axes=0，`OpenDevice` 回 `BadDevice`）
  - `id=4` `Virtual core XTEST pointer`（`use=4`，axes=2，`OpenDevice ncls=4 [1,2,3,6]`，无 ProxClass）
  - `id=5` `Virtual core XTEST keyboard`（`use=3`，axes=0）
  - **`id=6` `Xvfb mouse`（`use=4`，axes=2，`OpenDevice ncls=4 [1(etb=69),2(etb=71),3(etb=0),6(etb=76)]`，无 ProxClass）**
  - `id=7` `Xvfb keyboard`（`use=3`，axes=0）
  （`OpenDevice` class 枚举为 KEY=0/BUTTON=1/VALUATOR=2/FEEDBACK=3/PROXIMITY=4/FOCUS=5/OTHER=6；`opendev.c:117` 拒绝 master 设备故 id 2/3 `BadDevice`。）
- **FD 不增与选设备边界【实锤】**：
  - 无笔 `:95` 上 `100x Load()/GetSelectedDevice()/Shutdown()`：`Load=1, selected=NULL` 全部一致，**FD `4 -> 4`（delta=0）**。
  - `XWINTAB_DEVICE='Xvfb mouse'`（`axes_len=2<3`）→ `selected=NULL`；错大小写 `'xvfb mouse'` → `NULL`；`'Virtual core pointer'`（master `use=0`）→ `NULL`。
  - 不可达 `:93` 连续 `20x Load()` 全返回 `0`，失败 fd 全部关闭，**FD `4 -> 4`（delta=0）**。
  - 活 `:95` 上 `100x Load -> 手工绑 id=6 -> BeginEvents（真实 OpenDevice + select_events + 初始 QDS）-> Shutdown`：全成功，**FD `4 -> 4`（delta=0）**。`BeginEvents` 对 `id=99` 返回 `0` 且 `conn_err=0`，恢复 `id=6` 返回 `1`；`BeginEvents(NULL)` 返回 `0`。
- **真实 `get_event_classes` / `select_events`**：id=6 返回 `count=3`：`1605(0x645), 1606(0x646), 1607(0x647)`（ButtonPress/ButtonRelease/MotionNotify，即 `device.id<<8 | xiEventBase+offset`，低字节是绝对 XI1 事件类型而非类相对偏移）。在 root 上用 `xcb_input_select_extension_event` 只为本专用 XCB 连接选事件，**不 grab 设备/窗口**，不干扰桌面其它客户端。
- **XTest 真实投递序列【实锤】**：
  - `XTestFakeDeviceMotionEvent(dev6, {1200,3400})`：helper 收到 2 个 XI 包（`rt=71` Motion 带 `byte31 device_id=0x86` 即 `6|0x80` MORE 位；`rt=66` `DeviceValuator` `MORE=0` 闭合），**回调恰好 1 次**：`type=5 x=1200 y=799 p=0`（Y 被 server 屏幕高 800 clamp 到 799，无 tip 位压感为 0）。
  - `BP1, BP2, BR2, BR1` 序列：线上 4 个 `rt=69/70` 包（`device_id=6`），回调 4 次：`btn=0x1 -> 0x3 -> 0x1 -> 0x0`，坐标始终 `x=1200 y=799 p=0`，侧键不丢压感/坐标、松侧键保 tip 位。
  - 在其它设备 `id=4` 发 motion 与核心 `XTestFakeMotionEvent(640,400)`：helper 收到 **0 包 0 回调**。`device_id` 按 `& 0x7f` 比对选中 id（`:326,329,340`），剥离 `0x80` MORE 位的同时严格排除其它低 7 位设备。
- **轴数保护实测**：实连 `axisCount=1` 与 `axisCount=0` 均产生精确零投影回调，0 ASan/UBSan。
- **`XSendExtensionEvent` 本地注入与 `xiEventBase` / `0x80` 边界【实锤 + 机制推断】**：
  - server 源码 `Xi/sendexev.c:142–167`：`dixLookupDevice(stuff->deviceid)` 决定路由掩码 `tmp[stuff->deviceid].mask`，但**不改写负载内嵌的 `deviceid`**，普通扩展事件线上 `response_type` 带 `0x80`（`SendEvent` 位），而 `DeviceValuator`（XI1 offset 0）线上 `rt=66` 不带 `0x80`。
  - Case A（`xdev=6` 发 `ev.type=71` + `DeviceValuator` `vals={4321,8765,999}`）：helper 收到 2 包——`rt=199`（`(66+5)|0x80`）算出 `ev_type = 199-66 = 133 > 9` 被忽略；`rt=66` `DeviceValuator`（其 `device_id` 在 byte1=6，`MORE=0`）**静默写入 `g_axisCache[0..2]={4321,8765,999}` 但当时 0 emit**。随后对 dev6 发一次**真实** XTest `ButtonPress(detail=1)`，helper emit 1 次回调 **`type=1 x=4321 y=8765 p=999 btn=0x1`**，伪造缓存被真实按键带出【实锤】。
  - Case B（请求 `xdev=4` 但内嵌 `ev.deviceid=6`）：server 不改内嵌 `deviceid`（spy4 收到 `deviceid&0x7f==6` 包），但按请求 `stuff->deviceid=4` 路由只发给 dev4 订阅者，helper/spy6 收到 0 包、缓存不变。
  - Case C（`xdev=4` 配 dev6 的 `XEventClass` 列表）：`libXi Status=1` 发出后 server 回 X error `error_code=133`（`first_error(129)+XI_BadClass(4)`，`request_code=131, minor_code=31`），事件不投递。
  - **`xiEventBase` 高位 / `0x80` SendEvent 结论**：`xiEventBase` 为 `uint8_t`（`:58`），`ev_type` 用 `(int)response_type - (int)xiEventBase`（`:297`）显式 int 运算无下溢回绕并过滤 `0..9`。带 `0x80` `SendEvent` 位的合成包在常规 `xiEventBase=66` 时 `ev_type` 落在 `133..139` 被拒；若 `xiEventBase` 较高导致 `response_type` 回绕小于 `xiEventBase`，则在 `check_events` 的 `response_type >= xiEventBase`（`:401`）预过滤即被跳过并 `free`。因此 **`0x80` SendEvent 标志无法直接伪装成 XI1 `0..9` 事件类型**，注入面仅限 `DeviceValuator` 本身（XI1 设计上 `response_type` 不带 `0x80`）。该注入属于**同一 X display 内本地客户端固有信任边界**（X11 不隔离同 display 本地客户端，不跨权限、无越界写，下一帧真实 valuator 即覆盖恢复），不是远程或内存安全漏洞。

---

## 8. 断连、热插重连与 SIGSTOP 冻结（v4，`:95`）

- 驱动：`tools/run_disconnect_tests_v4.py`，被测二进制 `bin/test_disconnect_v4`（复刻 `WinTab.c` `thread_func`（`WinTab.c:803–860`）的 worker 模型：`CheckEvents(50)` 返回 0 → clean leave `ProximityOut` → worker 线程内 `Shutdown` → 1000ms 间隔重试 `Load/GetSelectedDevice/BeginEvents`）。
- 驱动总 `rc=0`，三场景全 PASS，子进程退出 `rc=0` 且 LSan `detect_leaks=1` 0 泄漏（`logs/run_disconnect_tests_v4.out`、`logs/disc_v4/disconnect_summary_v4.json`、`logs/disc_v4/*.log`）【实锤】：

| 场景 | v4 实测数值 |
|---|---|
| **A：运行中 `SIGKILL` 杀 `:95` → 停服重试 → 重启重连 → 二次杀服后 STOP** | 初连成功有回调；杀服后 **9.1ms** 检出断连、`Shutdown` **0ms**；停服期 1s 重试干净失败（`load_fail=1`、`conn_ptr_nonnull=0`）不 hang；重启 `:95` 后重连成功，`reconnect_after_restart_ms=672.3`（距首次杀服 `2013.1ms`），重连后回调恢复；二次杀服 **7.4ms** 检出，STOP 后 worker **2ms** 退出、`pthread_join` **0ms**，`rc=0` 0 泄漏。 |
| **B：`:95` `SIGSTOP` 冻结 server** | 2s 活性探测卡在同步 `QueryDeviceState`：400ms 窗口 `check_calls` 增量 **0**（`39->39`）、`conn_err=0`；5000ms `WTClose` 预算等待实测 `elapsed_ms=5001 worker_exited=0`（触发安全超时）；随后 `SIGKILL` 冻结 server 解开阻塞，进程在 **31.3ms 墙钟**内干净退出（`pthread_join_ms=0`），`rc=0`、0 LSan。 |
| **C：最终 `SIGKILL` 自建 `:95` 模拟 X server 消失** | 杀服后 **9.5ms** 检出、`Shutdown` **0ms**，worker **4ms** 退出、`pthread_join` **0ms**，进程 `rc=0`、LSan 0 泄漏；`:95` lock/socket 已清。 |

- **`WTClose` 5s 超时安全拒释放防 UAF【实锤源码核对】**（`R/work/main/helper-v4-build/src/WinTab.c:1059–1071`）：`WTClose` 先置 `g_threadStop`/`stopEvent`，在锁外 `WaitForSingleObject(threadHandle, 5000)`（`:1059`）；若 5s 后 `GetExitCodeThread` 仍为 `STILL_ACTIVE`（`:1062`），**绝不释放队列/句柄**，而是恢复 `g_context.enabled`/`g_threadStop`、释放锁并 `return FALSE`（`:1061–1070`），只有线程确认退出才执行 `queue_free`（`:1080`）。因此 `SIGSTOP` 冻结期间不会出现「worker 仍在运行而内存已释放」的 UAF。`SIGSTOP` 下同步 QDS 阻塞属固有 socket 等待行为，server 退出后 ~31ms 即恢复。

---

## 9. 真机 `:0` 只读探针佐证（归属：主控实测日志，本代理只读引用）

- 本代理严守红线**从未连接或读取 `:0`**。以下数据来自主控在其真机桌面 `:0` 上对生产部署 `.so` 运行的只读探针（只调 `Load`/`GetSelectedDevice`/`Shutdown` 与 `ListInputDevices` 查询路径，未 select 事件/未 grab/未动光标），日志文件 `R/work/main/real_device_probe/final_deployed_prod_v4_probe.log`（2026-12-23 19:23 落盘，对应最终 v4 部署）【实锤：已核对文件存在并读取】。
- 该日志原文【实锤】（完整文件内容逐行引用如下）：

```text
RC: 0
SO: /home/<user>/.local/share/Steam/steamapps/compatdata/4071422257/pfx/drive_c/windows/system32/XWinTabHelper.dll.so
SO_SHA256: e8c5382b7bc2c966b6d073f8852d47b92518b20e93e843e71ada77c48e7ad313
--- STDOUT ---
sizeof(DeviceInfo)=48 offsetof(pressureAxis)=28 nButtons_off=40 hasTilt_off=44
pass 1: Load()=1 selected=non-NULL
  id=10 nButtons=9 hasTilt=1
  xAxis=[0,262143] res=10000
  yAxis=[0,262143] res=10000
  pressureAxis=[0,65535] res=1
pass 1: Shutdown()=1
pass 2: Load()=1 selected=non-NULL
  id=10 nButtons=9 hasTilt=1
  xAxis=[0,262143] res=10000
  yAxis=[0,262143] res=10000
  pressureAxis=[0,65535] res=1
pass 2: Shutdown()=1

--- STDERR ---
```

即两轮 `Load()=1` 均 `selected` 非 NULL、`id=10`、`nButtons=9`、`hasTilt=1`、`xAxis=[0,262143] res=10000`、`yAxis=[0,262143] res=10000`、`pressureAxis=[0,65535] res=1`、两轮 `Shutdown()=1`（且日志首部记录的被测 `SO_SHA256` 精确等于最终 v4 `e8c5382b...`）。
- 中间版本只读探针日志（同样由主控在 `:0` 产生）亦保存在 `R/work/main/real_device_probe/`：`deployed_prod_probe.log`、`final_deployed_prod_probe.log` 等，均两轮选中 `id=10`。

---

## 10. ELF、容器加载与最低 glibc 边界（v4）

完整原始输出：`logs/elf_container_v4.log`（对 `work/main/helper-v4-build/XWinTabHelper.dll.so` 即 v4 `e8c5382b...`）与 `logs/dlopen_prod_prefix_v4.log`（对**生产 prefix 内已部署的实际 `.so` 路径**，`sha256sum` 核实同为 `e8c5382b...`）【实锤】。

### 10.1 ELF 依赖与符号属性【实锤】

- **5 个导出函数齐全**（`nm -D` 地址）：`Load`=`0x14060`、`GetSelectedDevice`=`0x14370`、`BeginEvents`=`0x143a0`、`CheckEvents`=`0x147d0`、`Shutdown`=`0x14e40`。
- **`NEEDED` 直接依赖只有 3 个**：`libxcb.so.1`、`libxcb-xinput.so.0`、`libc.so.6`（helper 本身不直接 NEEDED `libX11`/`libXi`；`libXau/libXdmcp/libbsd/libmd` 由 `libxcb` 间接带入，`ldd` 均全部解析到路径、无 `not found`）。
- **`__wine_init_so_dll` 不是未定义的外部 Wine 依赖**：`readelf -Ws` 显示它是 **`LOCAL` 函数**（地址 `0x15060`，222B），`UND` 表里没有 `__wine_init_so_dll` 或任何 Wine 内部未定义符号。它内部调用 glibc 的 `dladdr1`（`dladdr1@GLIBC_2.34`）完成 spec builtin `.so` 自初始化。因此**裸 `dlopen` 不需要预先加载 `ntdll.so` 或连接 wineserver**，在容器与宿主直接 `dlopen(RTLD_NOW)` 就能解析全部符号（不会产生「缺 Wine 内部符号」误报）。

### 10.2 最低 glibc 版本下界【实锤】

- `readelf -V`（`.gnu.version_r`）：仅 `libc.so.6`，5 个版本节点 `GLIBC_2.2.5`、`GLIBC_2.3`、`GLIBC_2.4`、`GLIBC_2.17`、`GLIBC_2.34`。
- `objdump -T` 全部 `GLIBC_*` 需求同上，**最大值与最低运行下界均为 `GLIBC_2.34`**（唯一 2.34 符号是 `dladdr1@GLIBC_2.34`；`clock_gettime@GLIBC_2.17`、`__stack_chk_fail@GLIBC_2.4`、`__ctype_*_loc@GLIBC_2.3`、其余 `GLIBC_2.2.5`）。
- **精确边界结论**：进程**实际加载的 `libc.so.6` 必须 ≥ 2.34**。低于 2.34（例如 glibc 2.31）时，`RTLD_NOW` 和 `RTLD_LAZY` 都会在加载阶段因 `.gnu.version_r` 版本检查失败于 `dladdr1`（lazy 不豁免符号版本绑定）。不编造历史 Proton 版本号与 glibc 的对应数字；若用户手动切回老 runtime，判断依据是容器内实际生效的 libc（含 pressure-vessel override）版本是否 ≥ 2.34。

### 10.3 容器内外实测结果【实锤】

- **宿主（glibc 2.39）**：
  - 对 v4 build `.so` 与生产 prefix 实际 `.so` 路径分别跑 `host_dlopen`：均 `HOST_DLOPEN_NOW_OK`、5 个 `HOST_DLSYM Load/GetSelectedDevice/BeginEvents/CheckEvents/Shutdown OK`（非 0 地址）、`HOST_DLOPEN_RESULT PASS`（rc=0）。
- **SteamLinuxRuntime_4 容器（`_v2-entry-point --verb=run --`，容器内实测 glibc `2.41`）**：
  - 容器内 `container_probe.py` 打印：`gnu_get_libc_version: 2.41`、`ldd (Debian GLIBC 2.41-12+deb13u4) 2.41`，容器内文件 `sha256` 为 `e8c5382b...`（确认测的是 v4 同一文件）。
  - 对 v4 build `.so` 和**生产 prefix 内实际 `.so` 路径**：C 加载器 `c_loader`（`dlopen(RTLD_NOW)` + 5 个 `dlsym`）均输出 `C_DLOPEN_NOW_OK`、`C_DSYM_OK` × 5（地址低位偏移与 `nm` 完全吻合）、`C_LOADER_RESULT PASS`（rc=0，见 `dlopen_prod_prefix_v4.log`）。
  - Python `ctypes` 对 v4 build `.so`：`RTLD_NOW|LOCAL` 与 `RTLD_LAZY|LOCAL` 两种模式均 `DLOPEN_OK`、5 个 `DSYM_OK`、`RESULT_SUMMARY ... PASS`；`ldd` 返回 `LDD_RC 0` 且无任何 `not found`（`libxcb` 来自 `/usr/lib/pressure-vessel/overrides/...`，`libxcb-xinput` 来自容器 `/lib/x86_64-linux-gnu/...`）。
- **裸 glibc 2.31 loader 测试（sniper/soldier 原生 `ld-2.31.so` + `libc-2.31.so`，非容器 override）【实锤】**：
  - 陷阱说明：直接跑 sniper/soldier `_v2-entry-point` 容器会被 pressure-vessel 注入宿主 glibc **2.39** override，测不到原生 2.31。因此直接用 platform 原生 `ld-2.31.so` 运行 loader，并用原生 `libc-2.31.so` 打印横幅确认版本：sniper 为 `Debian GLIBC 2.31-13+deb11u14` **2.31**，soldier 为 `Debian GLIBC 2.31-13+deb11u14~steamrt2.1+bsrt2.0.1` **2.31**。
  - loader `bin/dlo_231_clean`（源码 `src/dlo_231_clean.c`）直接链 `libc-2.31.so` 编译，`objdump -T` 确认自身只依赖 `GLIBC_2.2.5` 符号。
  - 在 sniper 与 soldier 两个原生 2.31 平台结果完全一致（`logs/glibc231_loader_v4.log`）：
    - **阳性对照**：同 2.31 platform 的 `libxcb.so.1`（`xcb_connect`）与 `libxcb-xinput.so.0`（`xcb_input_query_device_state`）均 `NOW=OK SYM_OK LAZY=OK`（`positive rc=0`），证明 2.31 环境本身能正常加载 XCB 库。
    - **被测 v4 helper**：`RTLD_NOW` 与 `RTLD_LAZY` 均 `FAIL(.../libc.so.6: version 'GLIBC_2.34' not found (required by .../XWinTabHelper.dll.so))`，`v4_on_2.31 rc=1`。
  - 结论【实锤】：当前生产容器 `SteamLinuxRuntime_4`（glibc 2.41）与宿主（glibc 2.39）均 100% 可加载；原生 glibc 2.31 环境（无 ≥2.34 libc override）不能加载，原因是精确版本要求 `GLIBC_2.34`。

---

## 11. v4 Sanitizer 汇总与测试侧修正记录

### 11.1 v4 最终版结果汇总（全部 0 LSan suppress）

| 测试项（均对应 v4 源码 `c2f1e7cd...`） | 日志 | rc | ASan / UBSan / LSan |
|---|---|---|---|
| OpenDevice 线级 `od_wire` mode 0..5 | `logs/od_wire_v4_mode0..5.log` | 全 0 | 全 0（对照 v3 mode 1/2/5 为 OOB rc=23） |
| OpenDevice 紧凑 fork 复现 | `logs/od_oob_summary_v4.log` | 子进程全 0 | `oob=0/2`，子进程 stderr 文件全 0B |
| QDS 线级 `qds_wire` mode 0..5 | `logs/qds_wire_v4_mode0..5.log`、`qds_wire_v4_summary.log` | 全 0 | 全 PASS，0 漏 |
| QDS 紧凑 fork 复现 | `logs/qds_oob_summary_v4.log` | 子进程全 0 | `oob=0/4`，5 个 stderr 文件全 0B |
| 30 万紧凑 QDS 参考模型 fuzz | `logs/qds_tight_fuzz_v4.log` | 0 | `mismatches=0`，0 sanitizer |
| 选设备回归（65/65 + 10 万紧凑 fuzz） | `logs/selection_regression_v4.log` | 0 | 0 sanitizer |
| `rem` bug 最小复现回归 | `logs/bug_minimal_repro_v4.log` | 2（测试三元设计码） | 0 sanitizer，`bug1` 未复现 |
| 单元/协议矩阵/畸形/25 万 fuzz/15ms/150ms/2s/万包释放 | `logs/units_asan_v4.log` | 0 | 全 `[OK]`，0 sanitizer |
| 真实 Xvfb `:95` E2E（含 `XSendExtensionEvent` A/B/C） | `logs/e2e_real_v4.log` | 0 | `ALL PASSED`，0 sanitizer，FD `4->4` |
| 断连/重连/冻结/杀服 A/B/C | `logs/run_disconnect_tests_v4.out`、`logs/disc_v4/disconnect_summary_v4.json` | 全 0 | 0 sanitizer |
| 宿主 + RT4 容器 `dlopen`（v4 build 与生产 prefix 路径） | `logs/elf_container_v4.log`、`logs/dlopen_prod_prefix_v4.log` | 全 0 | 5 符号全解析，无 `not found` |

### 11.2 测试侧问题修正记录（诚实披露，均非被测代码 bug）【实锤】

1. **大缓冲掩盖越界**：早期 20 万 QDS fuzz 分配了 269KB 大缓冲给解析器，掩盖了 v2 的紧凑 reply 越界读；改用精确 `malloc(32+4*length)` 才暴露。此后 QDS/OD/`check_devices` 畸形测试全部按 libxcb 精确分配大小构造 ASan redzone。
2. **线级 fake server 协议细节**：
   - X11 请求 wire 头不带 sequence，`libxcb` 按发出的第 N 个请求（含 void 与扩展请求，`Setup` 握手不占号）匹配回复 `sequence`（offset 2），fake server 必须逐请求 `seq++` 写入所有 reply/error，不能硬编码 0 或 2。
   - `QueryExtension` 只对 `"XInputExtension"`（**15** 字符，非 14）回 `present=1, opcode=131, first_event=66`，其余（含 `BIG-REQUESTS`）回 `present=0`，否则 `BIG-REQUESTS Enable` 收到 QDS 回复导致队列串台。
   - 回复 `length` 必须严格等于实际 wire 字节 `(bytes-32)/4`，服务端按 `32+4*length` 精确分配后 `write`；只把 `req[0]==opcode && req[1]==30`（QDS）或 `req[1]==3`（OpenDevice）当目标请求，其它回正确 seq 的 X error；加 `alarm` 防挂死、`pthread_join` 前关 socket。
3. **裸 2.31 loader 测试器**：宿主 gcc 默认链接的 loader 自带 `__libc_start_main@GLIBC_2.34` 无法在 2.31 运行，故改用直接链 `libc-2.31.so` 的自包含 `_start` loader（只依赖 `GLIBC_2.2.5`）；`dlerror()` 必须取后立即打印再做下一次 `dlopen`（避免错误缓冲区被覆写）；阳性对照路径须用真实存在的 `.so.1` 链接名。
4. **LSan 配置与源码目录**：`ASAN_OPTIONS` 与 `LSAN_OPTIONS` 的 `exitcode` 共享 common flag 故统一设 `23`；为每个版本建独立源码编译目录并 `nm` 校验符号与函数大小，杜绝 `#include` 搜到旧版源码。

---

## 12. 证据分级边界与未覆盖清单（【实锤】/【机制推断】/【待验证】）

1. **【实锤】已闭环的核心现网问题**：v1 `input_itr.rem` 条数误比字节数导致选不到笔（Bug 1）——有反汇编、最小复现、真机主控探针交叉印证，v2 修复并在 v4 完整回归通过（65/65、10 万 fuzz、`:95` 与真机 id=10 选中）。这是「启动看脸选不到设备」的根因修复。
2. **【实锤】纵深防御加固（非现网 bug 根因）**：v2 QDS 越界读/非原子更新（Bug 2）与 v3 `OpenDevice` `num_classes` 越界读（Bug 3）均已用线级 libxcb 真实分配与紧凑 malloc 实证并在 v4 归零。**正常 X server 不发送畸形回复**，这两处与用户现网选设备/断笔问题无因果关联，属于防御恶意/异常 server 或代理的加固。
3. **【机制推断】已知边界行为**：
   - **glibc 下界 ≥ 2.34**：由 `dladdr1@GLIBC_2.34` 符号版本决定（实测 2.41 可载、2.31 不可载）；若容器通过 override 提供 ≥2.34 libc 则可运行。
   - **本地 `DeviceValuator` / `XSendEvent` 伪造边界**：同 display 本地客户端可用 `XSendExtensionEvent` 投递 `rt=xiEventBase` 的 `DeviceValuator` 污染坐标缓存并被后续真实按键带出（无越界写、下一帧真实 valuator 即恢复）。这是 X11 同 display 互信模型的固有限制，不跨权限；`0x80` `SendEvent` 标志本身会被 `ev_type` 范围检查拦截。
   - **`XWINTAB_DEVICE`**：大小写敏感完整全名精确匹配，平时默认不设。
   - **`xiEventBase` 高位**：`ev_type` 用 int 减法无回绕 UB，配合 `response_type >= xiEventBase` 预过滤，高字节不会引入越界解析。
4. **【待验证】本 Track 未覆盖、留待生产冒烟/特定环境验证的项**：
   - 大端 / byte-swapped（`client->swapped`）XI1 客户端连接未测。
   - 真实 Xvfb 设备无 `ProximityClass`，故隔离 `:95` 未实测 X server 原生 `ProximityIn/Out` 硬件投递（已由合成 `handle_event` 与源码核对覆盖；真机 Prox 订阅/投递由主控生产冒烟确认）。
   - 物理 USB 拔插与真实压感曲线未由 A2 直接操作（用杀/重启隔离 X server、`BadDevice` 与 `SIGSTOP` 模拟，物理拔插与压感由主控真机冒烟验证）。
   - 完整 Wine/PE `wintab32.dll` v2（`e9e10140...`）+ Qt `hsjpro.exe` 内连续绘制与 `WTClose` 端到端联调由主控统一冒烟负责（A2 已做 `WTClose` 5s 拒释放源码审阅与 worker 模型等效冻结验证）。
   - `query_device_state_sync` 对永久 `SIGSTOP` 冻结 server 的同步阻塞没有 socket 级超时取消，依赖 `WTClose` 5s 安全拒释放防 UAF，server 退出/断开后约 31ms 内恢复（已实测）。

---

## 13. 收尾与现场清理确认【实锤】

- 本代理启动的 Xvfb **`:95` 已关闭**：`/tmp/.X95-lock` 与 `/tmp/.X11-unix/X95` 均不存在；`:93` 从未启动 server；假服务器 socket `/tmp/.X11-unix/X193` 不存在；`:94` lock/socket 亦不存在（完全空闲留给主控，未占用）。
- 收尾核验时 `pgrep -a Xvfb` **无任何 Xvfb 进程**在运行；`pv-var-v4-*` 临时目录均已用 Python 清理；本代理无遗留测试进程。
- 生产 prefix、`outputs/`、A/D 目录全程对 A2 只读（v4 部署由主控执行，A2 只 `sha256sum` 与只读 `dlopen`）；未写 `:0`/`:1`/`:97`；未用 `uinput`/OTD/`git commit`；未使用 shell `rm`。
- 本报告已做敏感信息自动扫描：无任何真实登录令牌、JWT 或个人私密配置项取值。
