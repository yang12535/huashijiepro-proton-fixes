# 审计附录索引与版本哈希总表（画世界 Pro / Steam Proton）

> **公开仓阅读说明**：本目录为原 `outputs/审计附录/` 的公开版副本，Markdown 链接已改为 GitHub 仓内相对路径，用户名已脱敏为 `<user>`。工具位于 `tools/`、加固二进制位于 `dist/`、两份 `patched-source/` 合并收录于 `src/xwintab-hardened/`；`work/...` 行内代码为作者本机中间存档路径（关键机器可读证据见 `../evidence/`）。历史演进 v1/v2/v3 中间二进制与 Proton/Wine `mscms.dll` 二进制不随仓分发（见对应说明页），原 `.orig` 的 XWinTab v0.5.0 官方二进制在 `vendor/XWinTab/release/`。

本目录与 `outputs/` 根目录的工具、备份清单共同构成交付物。**先看主报告**：[画世界Pro-Proton问题优化报告.md](../画世界Pro-Proton问题优化报告.md)。

## 0. 阅读口径与证据分级

- 主报告统一使用三级标签：**【实锤】**（文件哈希、反汇编指令、源码行号、真实线级 socket/libxcb 运行或日志原文直接证明）、**【机制推断】**（由实锤机制推导、强度已注明但未在真机画布做完整对照）、**【待验证】**（需在真实桌面或画布做 A/B 验收）。
- 附录 A–F 由不同独立审计/验证任务产出，正文保留各自的标签写法（如【已证实】/【已验证】、【推断】/【机制推断】、【未验证】/【待验证】）与原始工作目录路径（`work/...` 仅作证据溯源文本，不是交付链接）。**每篇附录顶部的「主控交付补充说明」优先级高于正文旧口径**，用于说明最终部署版本与该篇基线快照的差异。附录 G 是主控针对 2026-12-23 20:12 Steam 启动失败新增的根因、复现与修复记录（20:42 落盘）。
- 所有 Markdown 链接均指向 `outputs/` 下真实存在的文件。中间测试日志与运行目录保留在仓库 `work/` 下供离线复核，未打包进交付链接。

## 1. 附录 A–F 索引

| 附录 | 一句话内容 | 阅读时注意 |
| --- | --- | --- |
| [附录 A：原生 Helper 测试与内存安全验证](附录A-原生Helper测试与内存安全验证.md) | 原生 `XWinTabHelper.dll.so` 的选设备根因（`input_itr.rem` 条数误比字节数）、QDS/OpenDevice 线级 ASan 越界与加固、30 万次紧凑 fuzz、真机 `:0` 只读选中 `id=10`、断连/冻结与容器 glibc 加载边界 | 最终生产部署是 **helper v4 `e8c5382b…`**；v1/v2/v3 为历史演进版本，顶部说明给出了版本对照 |
| [附录 B：历史日志与触控异常时间线审计](附录B-历史日志与触控异常时间线审计.md) | 71 个去重会话（`LIVE`+`RESC`）的触控形态 A（笔变鼠标）/形态 B（有 stylus 事件但压力贴 0/1）、`activeApi=1 success=true` 判据局限、启动/退出与异常时间线、花屏与崩溃日志定位 | **部署前基线快照**：正文「当前」指审计基线时刻（当时 `wintab32.dll` 为原版 `80d415cb…`） |
| [附录 C：Proton/Wine/WinTab 与兼容补丁审计](附录C-Proton-Wine-WinTab与兼容补丁审计.md) | `mscms.dll`（native）+`mscms=n`、`icuuc.dll` 转发、`WINE_SIMULATE_WRITECOPY=1` 三项原有兼容补丁机制，Proton/GE/Wine 对比，Overlay、Mesa glthread 与 Proton prefix 更新/降级源码审计 | **部署前基线快照**；正文曾建议复制 runner 锁版本，**主控基于 1.5GB 体积与降级风险明确未采纳**（见顶部说明） |
| [附录 D：WinTab 与 Qt 状态机场景验证报告](附录D-WinTab与Qt状态机场景验证报告.md) | 在隔离 Xvfb 上用真 Qt 状态机 harness 对 `wintab32.dll` 做上游/原版/v1/v2/Proton builtin 多场景对照：MouseMode、`pkTime`、Peek/Get、prox 混弹、热插拔、断连、`WTEnable`、dispose 边界 | `t2v2_*` 对应**最终部署 PE v2 `e9e10140…`**，`t1m_p_*` 是 v1 `b00ec1ce…` 对照；PE 事件源为 mock helper，真机物理板识别见附录 A |
| [附录 E：qwindows 渲染几何风暴与 pc_draw_type 审计](附录E-qwindows渲染几何风暴与pc_draw_type审计.md) | 定制 `qwindows.dll` 与 `hsjpro_engine.dll` 反汇编：`pc_draw_type` 0/1/2/3 四档精确 barrier/flush/finish 语义、几何振荡来源、`QT_WINDOWS_GL_*` 开关边界 | **部署前基线快照**；`pc_draw_type` 当前保持默认 `0`，改哨兵后须重启并**打开画布**才会打印验证行 |
| [附录 F：工具安全审计报告](附录F-工具安全审计报告.md) | 工具 15 项安全问题（S1/S2、M1–M8、L1–L5）的沙盒复现与修复补丁，含脱敏、LaunchOptions 合并、原子预检、进程守卫、`diag` 体积与 tar 安全 | 正文行号对应 A3 审计的 1008 行原版工具（`da85405f…`）；**当前交付工具为 `5689bd40…`**（前版 `399e0953…` 经 20:36 等行号引号修复），修复与追加加固清单见顶部说明及附录 G |
| [附录 G：Steam 启动分号截断与 mscms 兜底修复](附录G-Steam启动分号截断与mscms兜底修复.md) | 20:11 Proton 自动更新后两次 Steam 启动报 `mscms.dll.WcsCreateIccProfile` abort 与 `no screens available` 的根因（LO 分号未加引号被 `/bin/sh -c` 截断）、shell/探针 T1–T3 对照、真实 `hsjpro.exe` 56.8 秒端到端、`user.reg` `mscms=native` 兜底与可选 LO 清理 | **当前 Steam 启动已修复、无需退 Steam 或改 VDF 即可直接启动**；`status` 在旧 LO 未手动清理前打印的分号警告属预期提醒；A/B 套件既有未通过子断言的诚实披露亦见本篇 §4.4 |

## 2. 当前生产部署与全量 SHA256 对照（已逐项对磁盘实测）

记：
- `P = /home/<user>/.local/share/Steam/steamapps/compatdata/4071422257/pfx`
- `B = /home/<user>/Documents/Codex/2026-12-23/x20-steam-proton-huashijie-pro-gg/outputs/backup-20261223-153226`

### 2.1 生产运行文件与原有兼容文件

| 对象 | 完整路径 | 大小（B） | 权限 | SHA256 | 状态说明 |
| --- | --- | --- | --- | --- | --- |
| 生产 PE `wintab32.dll`（最终 **v2**） | `P/drive_c/windows/system32/wintab32.dll` | 249,142 | `0664` 普通非 symlink | `e9e101405e72974aeb9e63f268a480ba0fb80c7a9383d6b6f4987a852f2264b4` | 已部署生效；与 `B/patched-binaries/wintab32.dll` 及 manifest `backups.wintab32.deployed_sha256` 一致 |
| 生产原生 `XWinTabHelper.dll.so`（最终 **v4**） | `P/drive_c/windows/system32/XWinTabHelper.dll.so` | 101,688 | `0664` 普通非 symlink | `e8c5382b7bc2c966b6d073f8852d47b92518b20e93e843e71ada77c48e7ad313` | 已部署生效；与 `B/patched-binaries/XWinTabHelper.dll.so` 及 manifest `backups.helper.deployed_sha256` 一致 |
| Proton 共享 `wintab32.dll` | `/home/<user>/.local/share/Steam/steamapps/common/Proton - Experimental/files/lib/wine/x86_64-windows/wintab32.dll` | 113,413 | `0555` 普通非 symlink | `7c35360aaf3ed10868924e947d51bc18040099e2e38419698620fe8653b3e033` | **本任务全程未写入共享 runner**；当前为 Steam 于 2026-12-23 20:11:38 自动更新 Proton Experimental（`20261209`→`20261221`，BuildID `27566432`）后的官方 builtin（更新前 sha `db35e6fe…` 同为 113,413 B、`0555`） |
| 原兼容补丁 `mscms.dll` | `P/drive_c/windows/system32/mscms.dll` | 649,121 | `0664` | `68c9e587468c3e82f072ece3869fe6a50f1f215a3c8c0be1c9181eb8c3c50083` | 原有兼容补丁，工具 `rollback`/`reapply` 均不动它 |
| `mscms.dll` 额外保险备份 | [mscms.dll（公开仓说明）](../backup-20261223-153226/compat-patches-backup/mscms.dll-未收录说明.md)（说明见 [README.txt](../backup-20261223-153226/compat-patches-backup/README.txt)） | 649,121 | `0600` | `68c9e587468c3e82f072ece3869fe6a50f1f215a3c8c0be1c9181eb8c3c50083` | 防备同 prefix 降级触发 `remove_tracked_files()` 删除 `mscms.dll` |
| 原兼容补丁 `icuuc.dll` | `P/drive_c/Program Files/HuashijiePro/icuuc.dll` | 6,127 | `0775` | `3cbf90e9370ee8a010e6181931a4d2110573f480e28c88b0914a6a02cd63111c` | 原有兼容补丁，不在 Proton `tracked_files` 内，工具不动它 |

### 2.2 原版备份与历史演进二进制（留档溯源，非当前部署）

| 版本/文件 | 留档位置（均相对 `B`） | SHA256 | 演进原因 / 用途 |
| --- | --- | --- | --- |
| 任务前基线 XWinTab v0.5.0 `wintab32.dll` | `wintab32.dll.orig`（manifest `backups.wintab32.sha256`） | `80d415cbde608f528a5b5976074d49d40272e047c8282278ebeb0c1715d560ca` | 回滚目标；`rollback` 用它恢复 `wintab32.dll`（注意这是**任务前已装的 XWinTab 官方原版**，不是 Proton 自带 builtin `db35e6fe…`） |
| 任务前基线 `XWinTabHelper.dll.so` | `XWinTabHelper.dll.so.orig`（manifest `backups.helper.sha256`） | `359a26ba6a3ef02bc13513b60919c73495c0adf6f1aaea829586367e258736fd` | 回滚目标；`rollback` 用它恢复 helper（对应 XWinTab v0.5.0 配套 helper） |
| PE 补丁 v1 | `history-v1-rem-bug/wintab32.dll.v1` | `b00ec1cebcb65ec232ff65b8f452370cae2ed530b4ffabbc8892263e273febc1` | 有热插拔/pre-leave 等能力，但全局光标同步标志竞争、`pkTime` 未来漂移、Peek/Get 截断不一致 → 被 **PE v2** 取代 |
| Helper v1（首版补丁，`rem` bug） | `history-v1-rem-bug/XWinTabHelper.dll.so.v1` | `295f0c2a5e2c9ac36d464f502d1c5d095868501adae6464ff4b695a676308175` | 把 `input_info` 的 `.rem`（剩余 class 条数）误比 `sizeof` 字节数 → 「启动看脸」选不到真笔 → 被 v2 取代 |
| Helper v2（修 `rem` 中间版） | `history-v1-rem-bug/XWinTabHelper.dll.so.v2` | `ac7d42ea479a4041b1209a4d9c8c42085df4d81453f12e9746c26165ba72426a` | 修复 `rem` 步长与枚举预校验（源码 `ec89444f…`）；QDS/OD reply 解析仍有越界读面 → 被 v3 取代 |
| Helper v3（修 QDS 中间版） | `history-v1-rem-bug/XWinTabHelper.dll.so.v3` | `b8ccdda7f3966f25e7bb875519b01990b7cf7e72a74088b2e9f3d2ca22a19b44` | QDS 改为纯整数预校验+原子 fail-closed（源码 `57babd10…`）；OpenDevice `num_classes` 未校验 → 被 v4 取代 |

> `history-v1-rem-bug/` 目录权限为 `0700`，目录内 [README.txt](../backup-20261223-153226/history-v1-rem-bug/README.txt) 记录了完整演进说明。**该目录仅供审计，工具 `reapply` 与 `rollback` 绝不读取它。**

### 2.3 交付源码、构建脚本、补丁与运维工具

两处交付 `patched-source/`（内容一致）：
- [备份目录 patched-source](../../../src/xwintab-hardened/BUILDING.md)
- [审计附录 patched-source](../../../src/xwintab-hardened/BUILDING.md)

| 文件 | SHA256 | 权限 / 说明 |
| --- | --- | --- |
| `WinTab.c`（PE v2 源码） | `7da9ac87980e3c0376e732cc11dfe873a23b8af033b831121a1effabdb3bb041` | `0644`；对应生产 `wintab32.dll` v2 |
| `XWinTabHelper.c`（helper v4 源码） | `c2f1e7cdacd9dfa547766732a8160babe7076cbdc0ed6a183f096cd678f2bb30` | `0644`；对应生产 `XWinTabHelper.dll.so` v4 |
| `rebuild.sh` | `3b450f974e03ec16fddf0a46ba90b59d73c3ce30debc92c4ad3b05d53964e974` | `0755`；脚本内无 shell `rm`，只写指定输出目录 |
| `fix-v1-to-v2.patch` | `3b8b730b440e1a2e85e66c8fd59301ca091a9799498187d85c1613bffad7d1e5` | PE v1 → v2 差异补丁 |
| `helper-v3-to-v4.patch` | `b920b5911a9c598fb8918c2a9e41b731b44c589ddd400b0bf32982eebe275591` | helper v3 → v4 的 OpenDevice 4 行守卫差异补丁 |
| `BUILDING.md` | `1a8f566c8da94cba63dba6e11dd4043010e651b6f5cd7e5995522b5477ba86b4` | 构建与可复现性说明 |
| [hsj_tool.py](../../../tools/hsj_tool.py) | `5689bd40db10373120f2f843f0a3a46a57b9b4c4b53e24010ab271a67cb47d2b` | `0755`；当前交付运维工具（共 1256 行；20:36 相对 `399e0953…` 等行号仅改 8 行：`set_env_token` 自动给含 `;` 的值加双引号、`status` 检测未加引号分号并同时显示 `mscms` override；15 项权威回归重跑 15/15 PASS，见附录 G） |
| [画世界-状态与切换.sh](../../../tools/画世界-状态与切换.sh) | `90b79e5080a07fd86db71df1758e58bfeec7c32695966b7bcce252622d4bb88d` | `0755`；无参=`status`，有参透传给 `hsj_tool.py` |
| [画世界-一键回滚.sh](../../../tools/画世界-一键回滚.sh) | `c370193bb37ea58a8184341c4ba06e3c9ae6ac4091dcb1846685e558d53c1302` | `0755`；调用 `rollback` 并透传参数 |
| [画世界-收集诊断信息.sh](../../../tools/画世界-收集诊断信息.sh) | `7efd39132ea75bbae68dcc49246dc8c133b6c1626add761d05d7ebf082163f28` | `0755`；调用 `diag` 并透传输出目录参数 |

## 3. 可复现构建摘要（【实锤】）

详细命令、环境变量与工具链回退路径见 [BUILDING.md（备份目录副本）](../../../src/xwintab-hardened/BUILDING.md) 与 [BUILDING.md（审计附录副本）](../../../src/xwintab-hardened/BUILDING.md)。

- **Helper v4 字节级 100% 可复现**：两次不同目录 `--helper-only` 构建、以及直接从交付目录跑完整 `bash rebuild.sh <out>`（PE + helper 都建），产出的 `XWinTabHelper.dll.so` 都与生产部署 v4 **逐字节一致**（sha256 `e8c5382b…`），5 个导出 `Load`/`GetSelectedDevice`/`BeginEvents`/`CheckEvents`/`Shutdown` 齐全。
- **PE v2 仅 6 字节时间戳差异**：从交付目录完整重编得到的 `wintab32.dll` 与生产 v2 同为 249,142 B，仅偏移 `[136, 137, 216, 217, 49156, 49157]`（COFF `TimeDateStamp`、`CheckSum`、`.edata` 导出目录 `TimeDateStamp`）共 6 字节不同；`rebuild.sh` 通过 `cd "$OUT_DIR/pe"` 后用相对 `-o wintab32.dll` 规避了 MinGW `ld` 按 `-o` 绝对路径哈希改变 `ImageBase` 的问题。
- **glibc 边界**：helper v4 引用 `dladdr1@GLIBC_2.34`，要求加载环境 **glibc ≥ 2.34**。已实测宿主 glibc 2.39 直接 `dlopen(RTLD_NOW)` + 5 个 `dlsym` 通过，以及当前 Proton 实际运行的 `SteamLinuxRuntime_4` 容器（glibc 2.41）内对生产路径 `.so` 直接 `dlopen` 通过；裸 sniper/soldier 原始 sysroot（glibc 2.31）loader 不能绕开容器直接加载。

## 4. Manifest、回滚指针与目录权限说明

- **主清单**：[manifest.json](../backup-20261223-153226/manifest.json)（权限 `0644`，所在 `backup-20261223-153226/` 目录权限 `0700`）：
  - `backups.wintab32.sha256` = `80d415cb…`（原版，永不改）与 `backups.wintab32.deployed_sha256` = `e9e10140…`（当前部署版，`reapply` 用它做预检）。
  - `backups.helper.sha256` = `359a26ba…`（原版）与 `backups.helper.deployed_sha256` = `e8c5382b…`（当前部署 v4）。
  - `previous_deployed_sha256_history` 保留历史部署哈希供审计；`preserved_compat_patches` 记录 `mscms.dll`、`icuuc.dll` 与 `WINE_SIMULATE_WRITECOPY` 的预期值，供 `status` 只读自检。
  - `original_LaunchOptions` = `WINEDLLOVERRIDES=mscms=n WINE_SIMULATE_WRITECOPY=1 %command%`，`original_AllowOverlay = 1`，`created_sentinels = []`，`preexisting_sentinels = []`，`original_hsjpro_api = '1'`（当前 `api=1` 本来就是这个基线，回滚 `ini-api` 不会改动它；代码 `hsj_tool.py:911–918` 另有保护：万一 manifest 里写成 `'0'` 也会忽略并收敛为 `'1'`，防止把 `api` 写回 0 导致触控失效）。
- **外部指针**：`/home/<user>/.local/share/huashijie-pro-tools/latest-manifest.json` 内容为 `{"manifest_path": ".../outputs/backup-20261223-153226/manifest.json"}`，指向上面的有效主清单。工具也支持把 `outputs/` 目录整体搬走后自动定位相邻 `backup-*/manifest.json`（搬迁与双键指针均已在 15 组回归中实测通过）。
- **含 token 的 INI 备份**：回滚工具生成的 `hsjpro.ini` 备份一律 `0600`（所在备份目录 `0700`，保留最近 30 个），采用 `mkstemp` + `os.replace` 原子替换；**绝不把 `.orig` INI 整份写回当前 `hsjpro.ini`**（防止覆盖掉应用后来刷新的 `user=` token），也不触碰 `settings.ini`。
- **`user.reg` 的 `mscms=native` 兜底（2026-12-23 20:28 起生效）**：`P/user.reg` 的 `[Software\\Wine\\AppDefaults\\hsjpro.exe\\DllOverrides]` 内现有 `"wintab32"="native"` 与 `"mscms"="native"`（离线单行插入，其余字节与纯净备份 `work/main/lo_mscms_fix/user.reg.before-mscms-override-20261223-202724.bak` 完全一致）。**`rollback` 与 `reapply` 都不修改 `user.reg`**，因此不会洗掉这条兜底；它保证即使 `LaunchOptions` 里 `mscms=n` 因分号未加引号被 `/bin/sh -c` 吃掉，`mscms.dll` 与 `wintab32.dll` 仍按补丁 native 加载（实测见附录 G）。注意跨 `major.minor` 降级 Proton 会按主报告 5.3 删除并重建 `user.reg`，切勿手动切旧版。

## 5. 只读 `status` 验证指引（随时可跑，不要求退出 Steam）

```bash
python3 "/home/<user>/Documents/Codex/2026-12-23/x20-steam-proton-huashijie-pro-gg/outputs/hsj_tool.py" status
bash "/home/<user>/Documents/Codex/2026-12-23/x20-steam-proton-huashijie-pro-gg/outputs/画世界-状态与切换.sh"
```

两条命令输出应逐字节一致，且在 app 关闭时和 app 运行中均已实测前后 `sha256`/`size`/`mtime_ns` 零改动。正常部署状态下应看到：
- `AllowOverlay=0`；`LaunchOptions` 当前在 VDF 中仍为 `WINEDLLOVERRIDES=mscms=n;wintab32=n,b WINE_SIMULATE_WRITECOPY=1 mesa_glthread=false %command%`；**在按附录 G §6.2 手动清理 LO 之前，`status` 会额外打印一行 `[警告] LaunchOptions 含未加双引号的分号(;)...`——这是新版工具的预期提醒，由于 `user.reg` 已加 `mscms=native` 兜底，不影响正常启动**；清理 LO 后该警告消失。`mesa_glthread=false 生效项: 'false'`；`XWINTAB_LOG` 为 `None`；`pc_draw_type 哨兵: 0`；`api = '1'`。
- `wintab32.dll` 与 `XWinTabHelper.dll.so` 均显示「普通文件」，sha256 分别为 `e9e10140…` 与 `e8c5382b…`，`补丁识别` 两项均为 `补丁版`。
- `既有兼容补丁自检` 显示 `mscms.dll=原兼容补丁完好; icuuc.dll=原兼容补丁完好; WINE_SIMULATE_WRITECOPY='1'`；`user.reg` 行显示 `wintab32 DLL override: 'native'，mscms DLL override: 'native'`；`Proton runner version` 自 2026-12-23 20:11:38 起为 `1797844437 experimental-11.0-20261221-x86_64`。
- `进程状态`：app 运行时 `hsjpro_pids` 能正确抓到主进程（即使其 `/proc/<pid>/comm` 已被 Qt/引擎改名为 `Mb108UiThread`）；app 与 Steam 都完全退出后三项均为 `[]`。

## 6. 工具四个文件的配合使用

`hsj_tool.py` 与 3 个 `.sh` 必须放在同一目录使用（`.sh` 内部调用 `"$DIR/hsj_tool.py"`）。`set-draw-type`、VDF 四个 `set-*`、`reapply` 与默认全量 `rollback` 都要求 Steam、画世界 Pro 与目标 prefix `wineserver` 全部退出；若给 `rollback` 传 `--only` 只选部分项目，则按代码 `:857–862` 只检查所选项目对应的进程（单独 `--only draw-type` 只查 app、`--only launchoptions` 只查 Steam）。为了最稳妥，手动执行任何写操作前请先完全退出画世界并退出 Steam 客户端。详细命令与风险边界见主报告「工具使用与安全审计结论」章节与 [附录 F 顶部说明](附录F-工具安全审计报告.md)。
