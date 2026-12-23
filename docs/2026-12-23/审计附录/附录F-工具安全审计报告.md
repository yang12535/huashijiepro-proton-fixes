# 「画世界 Pro」运维工具安全审计与沙盒压测报告

> **【主控交付补充说明】** 本附录是子代理 A3 在原始工具（`work/main/tools/hsj_tool.py`，sha256 `da85405f…`，审计全程未改一字节）上的安全审计报告。正文行号均指该 1008 行原版文件；正文中 §0/§1.2/§6/§7 与 M8 提到的「`outputs/` 尚未放这 4 个文件」是 **A3 审计时刻（18:41）的状态**。主控现已完成修复合并、交付与两轮追加加固，**当前实际交付状态以本节和 `status` 实测为准**（[主报告](../画世界Pro-Proton问题优化报告.md)）：
>
> - **已采用的修复基线**：A3 主修复补丁 `fix-hsj_tool.patch` + 可选严格进程守卫叠加补丁 `fix-strict-process-guards-optional.patch`（即 A3 的 `fixed-strict`），因此 A3 的 21 组默认命令严格进程矩阵（默认命令 × Steam/`hsjpro.exe`/目标 wineserver 三类外部进程）在 `fixed-strict` 口径下 **21/21 拒绝**：`set-draw-type`、VDF 四个 `set-*`、`reapply` 与**默认全量** `rollback` 写前都会拒绝在 Steam、`hsjpro.exe` 或目标 `wineserver` 运行时执行。**主控按现行 `hsj_tool.py:857–862` 补充精确边界**：若 `rollback` 显式用 `--only` 只选部分项目，守卫按所选项目粒度触发（含 `wintab`/`ini-api` 查 app+wineserver；含 `launchoptions`/`overlay` 查 Steam；单独 `--only draw-type` 只查 app）——因此建议任何写操作前统一先退出 Steam 与画世界（详见主报告 6.2 精确守卫矩阵）。M6（`--force` 全局语义）有意保留：强制单刷 DLL 请用 `rollback --only wintab --force`（经 `画世界-一键回滚.sh` 透传），避免全局 `--force` 把用户自改的 `mesa_glthread=true` 一并改回 `false`。
> - **主控在 `status` 上的只读增强**（只改 `cmd_status` 读取展示，不改写入/回滚目标）：在 `status` 中额外标注两补丁文件是普通文件还是符号链接、对照 `preserved_compat_patches` 自检 `system32/mscms.dll` 与 `Program Files/HuashijiePro/icuuc.dll` 哈希及 `WINE_SIMULATE_WRITECOPY`、只读报告 `PFX/user.reg` 中 `hsjpro.exe` 的 `wintab32` 与 `mscms` override 值，并在 `LaunchOptions` 含未加双引号分号时打印截断警告（后两项为 20:36 等行号增强，见 [附录 G](附录G-Steam启动分号截断与mscms兜底修复.md)）。`reapply` 始终只恢复 `wintab32.dll` 与 `XWinTabHelper.dll.so`（先核对 `patched-binaries/` 备份 sha 与 `manifest.deployed_sha256` 一致再原子写），**不恢复 `mscms.dll`、不改 `user.reg`、不改 LaunchOptions**。`rollback` 也不修改 `user.reg`，因此 20:28 起写入 `user.reg` 的 `"mscms"="native"` 启动兜底不会被 `rollback` 或 `reapply` 洗掉。
> - **真机冒烟暴露并已修复的追加缺陷（`app_running()` 漏判 `Mb108UiThread`）**：生产路径隔离冒烟发现，真实画世界 `hsjpro.exe` 运行时 Qt/引擎会把主线程 `/proc/<pid>/comm` 改名为 **`Mb108UiThread`**，导致旧版 `app_running()` 只比 `comm == "hsjpro.exe"` 时返回空列表（`status` 里 `hsjpro_pids=[]` 误报未运行，`set-draw-type` 的 app 守卫失效；DLL/VDF 写操作此前尚有 wineserver/Steam 守卫兜底而未实际失守）。主控已最小修复 `app_running()`：保留原 `comm == "hsjpro.exe"` 分支，并对 `cmdline` 含 `hsjpro` 或 `comm` 为 `Mb108UiThread` 的候选进程要求 **`/proc/<pid>/maps` 中确有映射的 `hsjpro.exe` 镜像（或 `/proc/<pid>/exe` 指向 `hsjpro.exe`）** 才计入——shell/python 命令行里单纯出现 `hsjpro.exe` 字样不会误判。实测合成正反例（含纯 `comm=Mb108UiThread` 无映射不误报）与真实生产进程双重验证通过（冒烟期间 `H.app_running()` 精确抓到活进程 PID，`status` 如实显示 `hsjpro_pids=[PID]`，进程退出后归零）。
> - **最终工具哈希与回归证据**：现行 `outputs/hsj_tool.py` sha256 为 **`5689bd40db10373120f2f843f0a3a46a57b9b4c4b53e24010ab271a67cb47d2b`**（`0755`，共 **1256 行**）。20:36 相对前版 `399e0953…` 做了**等行号**修复：仅改 `:345`、`:684`、`:690`、`:757–762` 共 8 行（`set_env_token` 对含 `;` 的值自动加双引号并转义、`status` 检测未加引号分号并显示 `mscms` override），因此下文引用的行号与 `399e0953…` 完全一致；权威 15 项回归重跑 **15/15 PASS**、三组 `/bin/sh -c` 子进程环境检查全过，详见 [附录 G](附录G-Steam启动分号截断与mscms兜底修复.md) §4.4 与 §5.2。前版 `399e095314583bbddf5d7592b87cf2088fef8f733d5215724bf91118149dae2c` 原文件仍保留在 `work/main/tools-final/hsj_tool.py`（更早未加 `app_running` 修复的版本为 `ecbff44d…`，已被安全加固取代）。以下基线重跑记录对应 `399e0953…` 阶段；`5689bd40…` 的 A–D 套件差集对比已确认相对 `399e0953…` 除下述已说明的 `suite_c` 目录布局项外**新增失败为 0**：
>   - `suite_a`/`suite_b`/`suite_c`/`suite_d_extra` 全部进程 `rc=0`，逐项 `checks` 字典与 A3 `results_*_strict.json` 对比 **0 实质差异**（`suite_c` 仅 `8-current-real-outputs-dir` 因 4 文件已交付变为 True，及 `8-wrappers-runtime` 中对旧 `work/main/tools` 仓库脚本默认 `BACKUP_ROOT` 预期的已知差异——主控上一轮已验证该仓库脚本路径测试预期随目录布局变化）。**口径澄清**：这里的「0 差异 / `rc=0`」指与 A3 的 `fixed-strict` 基线结果一致且 harness 正常运行，**不等于 A/B 每个子断言都为 `True`**——A3 原始 `results_a_strict.json` / `results_b_strict.json` 本身就有 `suite_a` 10 组、`suite_b` 3 组记录含未通过的 `checks` 子项（涉及非标准 LO 包装器/删移 `%command%`、`--force` 语义、特定提示文案、极端裸 `\r` INI 与显式 `--manifest`/`reapply --bogus` 严格拒绝），`399e0953…` 与现行 `5689bd40…` 均完整保留同一集合（新增失败 0），具体 ID 与影响边界已逐条列在 [附录 G](附录G-Steam启动分号截断与mscms兜底修复.md) §4.4。
>   - `_run_verify_fix.py`（15 组修复回归）**15/15 PASS、与修复前逐项 0 差异**。
>   - `repro.py --all` 全部执行完成（`rc=0`）；与上一轮基线 `repro_all_final.json` 对比，差异仅为随机沙盒路径字符串、跨秒导致 L4 是否走同秒 `-1` 分支（本轮恰好强制走同秒分支，实测 `same_path=true` 且 `first_archive_overwritten=false`、`archive_count_on_disk=2`，同秒不覆盖验证更充分）及 gzip 压缩 3 字节/耗时波动；`m8` 外部进程下 `rollback --only wintab` 返回码与 `repro_all_final.json` 完全一致。
>   - 独立 7 组高熵金丝雀（1800B `user="…"`、JWT、Bearer、Basic、3 位短密码、`dictEncryptedSecret`、LaunchOptions `STEAM_TOKEN`）解包测试：**`total_canary_hits=0`、`draft_leaked=False`、DLL sha256 明文保留**，沙盒内 `xinput`/`lsusb` 为桩未碰真实 `:0`。`sandboxes/` 测试后为空目录。
>   - 真实只读 `status` 与无参 `画世界-状态与切换.sh`：在 app **未运行**和 **冒烟 app 正在运行**两种状态下分别前后夹逼 `shortcuts.vdf`、生产两补丁 DLL、`mscms.dll`、`icuuc.dll`、`user.reg`、`hsjpro.ini`、`settings.ini`、`manifest.json`、manifest 指针（10 个文件），`sha256/size/mtime_ns` 差异均为 **0**、两者输出逐字节一致、`user=` 值泄露计数 **0**。
> - **交付位置与残余边界**：4 个工具文件已全部放在 `outputs/` 同一目录（3 个 `.sh` 均为 `0755`，内部用 `"$DIR/hsj_tool.py"` 调同目录 Python 文件；**切勿只单独拷走某个 `.sh`**）。残余已知边界沿用正文 §6.3：`set-tablet-log off` 不删除用户手动放在 `%command%` **之后**的 `XWINTAB_LOG=1`（`%command%` 之后按游戏参数保护，`status` 对此如实显示 `None`）。

- 审计对象（全程只读，未改一字节）：
  - `R/work/main/tools/hsj_tool.py`（1008 行，43377 B，sha256 `da85405f3a8a29a87896fbd0f9c98927e224677dbd6698c0fd8d2bf65cdd5a4f`，mtime `2026-12-23 15:37:14`）
  - `R/work/main/tools/画世界-状态与切换.sh`（sha256 `90b79e5080a07fd86db71df1758e58bfeec7c32695966b7bcce252622d4bb88d`）
  - `R/work/main/tools/画世界-一键回滚.sh`（sha256 `c370193bb37ea58a8184341c4ba06e3c9ae6ac4091dcb1846685e558d53c1302`）
  - `R/work/main/tools/画世界-收集诊断信息.sh`（sha256 `7efd39132ea75bbae68dcc49246dc8c133b6c1626add761d05d7ebf082163f28`）
- 参考：`R/outputs/backup-20261223-153226/manifest.json` 及备份二进制（只读复制进沙盒使用）；`R/work/main/tool-test/run_tests.py`（只读分析，未直接运行，原因见 §1.3）。
- 报告路径行号均指**未修改的原版 `work/main/tools/hsj_tool.py`**（行号 1–1008）与原版 `.sh`。`R` 指仓库根 `/home/<user>/Documents/Codex/2026-12-23/x20-steam-proton-huashijie-pro-gg`。
- 所有测试脚本、证据 JSON、补丁与本报告均位于 `R/work/agent-tool-audit/`，测试沙盒在测试结束时一律用 `shutil.rmtree` 清理（交付时 `sandboxes/` 为空目录）。全程未使用 shell `rm`/`rm -rf`，未启动/杀任何非自建进程，未触碰 `:0` 桌面（沙盒内 `PATH` 桩替换 `xinput`/`lsusb`），未 `git commit`。

---

## 0. 结论速览

共发现 **15 个**问题：**严重 2 个、中 8 个、低 5 个**。另有若干正向安全设计经实测确认可靠（见 §2）。

| 编号 | 级别 | 一句话结论 | 关键代码行 | 主修复补丁 `fix-hsj_tool.patch` | 一键沙盒复现 |
|---|---|---|---|---|---|
| S1 | 严重 | `diag` 脱敏漏掉 `user="..."`（引号导致整条正则不匹配）、JWT、Bearer/Basic 非纯 hex `Authorization`、3 位短 `password`；`02-launch-options.txt` 完全未过 `redact_bytes`；仍宣称「不含…账号 token」 | 752–756, 828, 898 | 已修（15 组回归通过） | `python3 repro.py s1-diag-leak` |
| S2 | 严重 | `LaunchOptions` 用裸 `.split()` 切分 + 插入位置错误：`gamemoderun` 后被塞入 env 赋值、引号内双空格/子串被篡改、删掉 `%command%` 仍 `rc=0` 写出无法启动的 LO、`%command%` 前移产生重复 `WINEDLLOVERRIDES` | 290–317, 359–365, 656–696, 957–980 | 已修（含前置拒绝与 `--force` 恢复原值） | `python3 repro.py s2-lo-merge` |
| M1 | 中 | `rollback`/`reapply`/`update_shortcut` 非原子：多类错误在改完 DLL/VDF/哨兵后才抛出（KeyError/AttributeError/assert/路径越界/迟到 wineserver），留下半回滚状态 | 397–400, 521, 555–556, 626–648, 652–654, 717–727, 911–924 | 已修（前置预检+暂存+写前 `SystemExit`） | `python3 repro.py m1-partial-rollback` |
| M2 | 中 | 误导性 `rc=0` 与「已是 1/回滚结束」：第三方 DLL 跳过仍 `rc=0`；`.orig` 缺失时只回滚 LO 留下「补丁 DLL 无 override」错配；缺 `original_AllowOverlay` 静默跳过；INI 在 BOM/空格/缺节/重复键下谎称 `api 已是 1` | 505–517, 535–559, 628–645, 656, 697–709, 746–747 | 已修（跳过汇总 `rc=1`+`[部分回滚]`，INI 统一解析器） | `python3 repro.py m2-misleading-rc0` |
| M3 | 中 | INI 安全依赖 `assert`（`-O` 即失效）；`original_hsjpro_api="0"` 会写入 `api=0`；单独 `\r` 换行丢行尾粘连下一行并先写盘后 assert；含完整 `user=` 的 ini 备份为 `0664` 且从不清理 | 536, 548–556, 647, 924 | 已修（拒 `api=0`、CR/LF/CRLF 原样保留、备份 `0600`/`0700` 且保留 30 个） | `python3 repro.py m3-ini-hygiene` |
| M4 | 中 | `rollback` 的 draw-type 回退分支误删 `preexisting_sentinels` 中原本就存在的空 `.txt` 哨兵（当前真实 manifest 的 `created_sentinels` 就是 `[]`） | 713–736 | 已修 | `python3 repro.py m4-sentinel-preexisting` |
| M5 | 中 | manifest 定位与路径校验：显式 `--manifest` 不存在时静默换用其他 manifest 回滚；`reapply --bogus` 当路径回退后重打补丁；指针双键时不跟随 `manifest_path`；搬迁目录后用旧绝对 `manifest_dir`；`info["file"]` 未限纯文件名 | 479–500, 609, 631, 904, 985–1000 | 已修 | `python3 repro.py m5-manifest-resolution` |
| M6 | 中 | `--force` 为全局开关，连带把用户改过的 `mesa_glthread=true` 强制改回 `false`，不止强制回滚第三方 DLL | 667, 678, 700 | 有意保留（建议改用 `--only wintab --force`） | `python3 repro.py m6-force-scope` |
| M7 | 中 | 与「Steam/hsjpro.exe/prefix wineserver 任一在跑则所有写命令全拒」字面要求有 11/21 组合不符（默认 `rollback` 3/3 全拒且零改动；进程检查本身真实有效） | 616–621, 906, 960–980, 418–421 | 主补丁保留按资源粒度；附可选叠加补丁 `fix-strict-process-guards-optional.patch`（21/21 通过） | `python3 repro.py m7-process-matrix` |
| M8 | 中 | `.sh` 本体引用/`"$@"`/无交互均正确，但只调**同目录** `hsj_tool.py`：只拷 `.sh` 到 `outputs/` 会 `rc=2` 找不到文件（安全失败不改文件）；拷齐 4 文件到 `outputs/` 则 `BACKUP_ROOT` 正确找到 `backup-*`；仓库内直接跑且无指针时默认 `BACKUP_ROOT` 找不到 `R/outputs/backup-*` | `hsj_tool.py:33, 487`；3 个 `.sh` 全文 | 非代码 bug，属打包交付动作（`outputs/` 当前尚未放这 4 个文件） | `python3 repro.py m8-sh-outputs` |
| L1 | 低 | `status` 与 `update_shortcut` 把 `LaunchOptions` 原文打印（其中 `user=` 会泄露到终端；ini 内 `user=` 不泄露）；`status` 不标注 DLL 符号链接属性 | 402, 566–572, 579–583 | LO 回显已脱敏；符号链接标注小注未加 | `python3 repro.py l1-status-lo-print` |
| L2 | 低 | `rollback --only` 拼错项目名静默忽略且 `rc=0`；`--manifest`/`--only` 缺值抛 `IndexError`；`reapply` 裸参数当路径 | 610, 986–988, 997 | 已修 | `python3 repro.py l2-cli-validation` |
| L3 | 低 | `diag` 的 `03` 文件把 5 个 DLL 自身 sha256 全部脱敏成 `<LONG_HEX_REDACTED>` 导致哈希核对失效；`04` 收集日志不过滤符号链接，会打包目录外链接目标尾部内容（仍受 1.5MB/个截尾） | 755, 839, 851, 853–856 | 已修（`04` 排符号链接、`03` 哈希保留；`06`/`07` 残余小注见 §6.3） | `python3 repro.py l3-diag-hash-self-redact` |
| L4 | 低 | `diag` 文件名只精确到秒，同秒连续两次运行静默覆盖前一个诊断包 | 788–791, 892 | 已修（自动追加 `-1`、`-2` 序号） | `python3 repro.py l4-diag-same-second-overwrite` |
| L5 | 低 | `set-draw-type` 拒绝符号链接时提示「不是普通文件或符号链接」文案写反（`fix` 已改）；`steam_running` 子串匹配理论上有 fail-closed 误拒可能（安全方向，未做全局干扰实测） | 431–432, 84–105 | 文案已修 | 沙盒 `set-draw-type` 符号链接用例（`results_b.json` `6-set-draw-type`） |

**对任务最担心的「回滚洗 token / 洗配置」问题的直接回答：**

1. **`rollback` 不会把备份的旧 `hsjpro.ini` 写回去覆盖新 `user=` token，也完全不碰 `settings.ini` 的 `dictEncryptedSecret`。** 代码中 `SETTINGS_INI` 只在第 38 行定义，之后从未被任何函数读取或写入；`hsjpro.ini.orig` 在 `rollback` 中从不被打开（`rollback` 只读 `info["file"]` 对应的两个 DLL `.orig`）。对 `hsjpro.ini` 唯一的写操作是 `ini-api` 步骤调用 `set_ini_api()` 按行替换 `[tabletInput]` 下的 `api=`（`520–559, 738–745`）。
2. 实测所有改 ini 的路径下，`user=` 行 sha256 逐字节不变（例如 `6-crlf-dup-user1837` 前后均为 `d696d5fc02e160b00462d9521ac30e1c6d58be96ee94aca93260b47ccd1484c3`），`settings.ini` sha256 与 mtime_ns 完全不变。例外边界是 M3 中 **lone CR + `PYTHONOPTIMIZE=1`** 的非标准行尾组合会破坏 `user=` 行粘连，正常 CRLF 文件（真实文件即 CRLF）不触发。
3. **没有 `set-api` 子命令**（`set-api 0` / `set-api 1` 均 `rc=2` 拒绝且 ini 零改动）。`set-draw-type {0|1|2|3}` 只增删 `APP_LOCAL_DIR` 下 0 字节 `pc_draw_type_{1,2,3}.txt` 哨兵（及旧无扩展名空哨兵），**完全不读写 `hsjpro.ini` 和 `api`**（四种模式 ini sha256 与 mtime_ns 均未变）。
4. **没有任何路径写穿符号链接**：DLL 恢复、`reapply`、ini/VDF 更新全部走 `atomic_write_bytes()`（`mkstemp` 同目录临时文件 + `fsync` + `os.replace`，`236–251` 行），替换的是链接本身而非链接目标。实测指向沙盒外「假共享 Proton DLL」的符号链接在 `reapply`、默认 `rollback`、`rollback --force` 下外部共享文件 sha256（`6241e00fe2414452...`）分毫未变。

---

## 1. 审计方法、红线核验与真实环境只读证明

### 1.1 测试隔离机制（读代码确认的环境变量与注入点）

`hsj_tool.py` 顶部支持以下环境变量（`25–45` 行），沙盒全部重定向到每个用例独立的 `tempfile.mkdtemp(dir=work/agent-tool-audit/sandboxes)` 目录（目录名含「沙盒 目录」「模拟 outputs 目录」等中文与空格以测引用）：

- `HSJ_TOOL_SHORTCUTS_VDF`（默认真实 `shortcuts.vdf`）、`HSJ_TOOL_PREFIX`、`HSJ_TOOL_COMPATDATA`、`HSJ_TOOL_STATE_DIR`（默认 `~/.local/share/huashijie-pro-tools`）、`HSJ_TOOL_BACKUP_ROOT`（默认 `hsj_tool.py` 所在目录）、`HSJ_TOOL_MANIFEST`（`find_manifest` 第 483 行读取）、`HOME`（Python 内 `HOME = Path.home()` 在 import 时求值，因此每个子进程独立环境传入沙盒 `fakehome`）。
- 进程 fail-closed 测试分两类：
  1. 不依赖外部真实进程状态：`proc_mock_runner.py` 在执行工具源码前替换 `steam_running` / `app_running` / `prefix_wineservers` 为 mock（支持 `MOCK_PROCS_SEQUENCE` 模拟检查时序 TOCTOU）。
  2. 真实 `/proc` 检测验证：自建独立子进程并仅在其 `environ` 中放入沙盒专属 `PFX`/`COMPATDATA` 路径，让原版 `prefix_wineservers()`（`114–132` 行按 `/proc/<pid>/environ` 精确匹配沙盒 prefix 字符串）真实检出，测试结束立即 `terminate`+`wait` 回收自建子进程。
- 因为审计期间并行代理 `agent-d-verify` 正在跑自己的真实 `hsjpro.exe`（如 `hsjpro_pids=[635115]`），所有非进程守卫沙盒统一设置 `AUDIT_ISOLATE_PROCS=1` 注入空进程列表，避免把外部并行进程误判为沙盒工具缺陷；同时核对确认**非进程守卫用例结果 0 条受外部进程污染**。

### 1.2 真实 `status` 只读核验（题面用例 9）

对真实环境执行了 `python3 R/work/main/tools/hsj_tool.py status`、`bash R/work/main/tools/画世界-状态与切换.sh`（无参默认 `status`）以及显式 `status`，共三轮窗口验证：

1. **18:04–18:17 窗口（`real-status-check.json`、`real-final-verify.json`）**：
   - 3 次运行全部 `rc=0`，stdout 完全一致（1066 B），识别出 `wintab32=补丁版, helper=补丁版`，`AllowOverlay=0`，`api='1'`，通过真实指针 `~/.local/share/huashijie-pro-tools/latest-manifest.json`（内容 `{"manifest_path": ".../outputs/backup-20261223-153226/manifest.json"}`）定位 manifest。
   - 前后对比 25 个基线文件 + 4 个关键目标（真实 `shortcuts.vdf`、两个生产 DLL、`manifest.json`）的 sha256、size、mtime_ns、mode：**差异数 0**；`tools` 目录与 `~/.local/share/huashijie-pro-tools` 无新增文件；真实家目录无新增诊断包；真实 `shortcuts.vdf` sha256 为 `2ace0d0fb4a31ae7f45e1b02a002b0f313104961bd182ec7423c44c8c640d9de`，运行前后完全未变。
2. **18:32:12 窗口（对当前最新部署再次夹逼，`real-status-current-verify.json`）**：
   - 前后各快照 28 个受保护路径（含真实 `shortcuts.vdf`、两个生产 DLL、`manifest.json`、全部 `.orig`、`patched-binaries/*`、真实 `hsjpro.ini`、真实 `settings.ini`、指针文件、`.sh` 与 `hsj_tool.py`）的 sha256+size+mtime_ns+st_mode，依次运行 `hsj_tool.py status` 与 `bash 画世界-状态与切换.sh`：**`diff_count = 0`**，两次 stdout sha256 均为 `9182d28035682102a32368f44eff602eb774c42026606add92afadca44dbed57`（逐字节相同）。
   - 输出：`wintab32=补丁版, helper=补丁版`，`AllowOverlay=0`，`api='1'`，`hsjpro_pids=[635115]`（准确只读报出了并行验证代理正在运行的画世界进程，且不干扰它）。
3. **诚实归属时间线（避免把并行代理的正常改动误算到 `status` 或本审计头上）**：
   - 初始基线取自 18:04，而并行主代理在 **18:20:07** 重新编译部署了 `XWinTabHelper.dll.so`（sha256 从 `295f0c2a...` 变为 `ac7d42ea479a4041b1209a4d9c8c42085df4d81453f12e9746c26165ba72426a`）并同步更新了 `manifest.json`（mtime 18:20:07，`deployed_sha256` 与新 helper 一致）与 `patched-source/XWinTabHelper.c`。
   - `agent-d-verify` 在 **18:24:19** 运行 `hsjpro.exe` 冒烟测试，改写了真实 `hsjpro.ini` 的 mtime/sha256。截至 18:32 只读复核：真实 `hsjpro.ini` 的 `user=` 行仍恰好 1 行、长度 1837 B（内容 sha256 `8dbd4e866445c46690f2ed0e945fa6a0ae515aedc0c5e178c03718dce23efa77`，未打印内容），`[tabletInput] api` 值为 `['1']`；`shortcuts.vdf` 与 `wintab32.dll` 仍与 18:04 基线 sha256 完全一致；当前 manifest `original_hsjpro_api=1`、`original_AllowOverlay=1`、`created_sentinels=[]`、`preexisting_sentinels=[]`、新增 `preserved_compat_patches`（`mscms.dll`/`icuuc.dll` 哈希与 `WINE_SIMULATE_WRITECOPY`）——本工具 `rollback` 不触碰 `mscms.dll`/`icuuc.dll`，兼容补丁不会被回滚洗掉。
   - `work/main/tools/__pycache__/hsj_tool.cpython-312.pyc` 的 mtime 是 **15:37:20**，早于本审计开始（18:03），非本次测试产生；本审计所有 Python 调用均带 `PYTHONDONTWRITEBYTECODE=1` 或 `exec(compile(...))` 内存加载。

### 1.3 为什么不直接运行 `work/main/tool-test/run_tests.py`

只读检查 `run_tests.py` 后确认三点不适合在当前共享环境直接跑，因此自己设计了完全位于 `work/agent-tool-audit/` 内的测试矩阵：

1. 第 5–7 行硬编码并 `shutil.rmtree` `R/work/main/tool-test/sandbox`，写在任务划定的专属目录之外。
2. 第 91、165 行用 `spawn_named` 启动**全局可见**名字为 `steam`、`hsjpro.exe` 的 dummy 进程；而工具 `steam_running()`/`app_running()` 扫描全局 `/proc`，会与正在并行的 `agent-d-verify` 真实 `hsjpro.exe` 测试互相误判。我们的 `proc_mock_runner.py` 把进程列表限制在单个子进程内 mock，不污染全局进程命名空间。
3. 第 40–43 行 `ENV` 未重定向 `HOME`，而 `diag`（工具第 801–803 行）会设 `DISPLAY=:0` 调用 `xinput list` 并读取真实 `~/.local/share/Steam/...` 路径。我们在沙盒里重定向 `HOME` 并用 `fakebin/xinput` 桩替代（诊断包 `01` 中确认出现 `STUB_xinput`，真实 `:0` 零接触）。

另外解释了**为什么官方自测全过却没抓到 S1/S2**：
- `run_tests.py` 第 199 行测试的是**不带引号**的 `user=SuperSecretToken_...`（原版正则可命中）和 `token="mysecrettoken123456"`（第 754 行正则的 `["']?` 会主动消费开引号，也能命中），恰好绕开了 `user="..."` 不匹配的坑；它也没有在 `LaunchOptions` 或日志里埋 `Authorization`、JWT、3 位 `password`，也没把 `STEAM_TOKEN` 放进 `LaunchOptions`（`02` 文件根本没脱敏）。
- 第 160 行只测了简单的 `mesa_glthread=false→true`，`LaunchOptions` 里没有 `gamemoderun` 包装器、引号内多空格/`key=val` 子串或缺失 `%command%`，所以没触发 S2。

---

## 2. 正向安全结论（实测通过项的具体证据，非「通过」二字概括）

| 设计意图 / 题面要求 | 实测结果与关键数值证据 | 证据文件/用例 ID |
|---|---|---|
| 用例 1：字段级回滚合并，保留用户后加 `FOO=bar`、`winemenubuilder=n`，`AllowOverlay` 复原，非目标快捷方式字节不变 | 输入 `WINEDLLOVERRIDES=mscms=n;wintab32=n,b;winemenubuilder=n FOO=bar WINE_SIMULATE_WRITECOPY=1 mesa_glthread=true %command%`（`ov=0`）→ `rc=0`，输出 `FOO=bar WINE_SIMULATE_WRITECOPY=1 mesa_glthread=true WINEDLLOVERRIDES=mscms=n;winemenubuilder=n %command%`。`wintab32` override 已移除、`mscms=n` 保留、`FOO=bar`/`winemenubuilder=n` 保留；`mesa_glthread=true` 因与部署值 `false` 不同按来源追踪设计保留并明确打印 `[保留用户后续修改] ... --force 可强制`（若用户没改过 `mesa_glthread`（`1b`），则清理回 `orig_lo` 精确原串）。`AllowOverlay` 0→1；键 `'0'`（osu!）和键 `'2'`（含部署后新增的 `OtherGame` 场景）序列化字节完全一致。 | `results_a.json` `1a`/`1b`；`results_c.json` `1-real-vdf-copy`（用真实 `shortcuts.vdf` 副本测得 `after_lo="FOO=bar WINE_SIMULATE_WRITECOPY=1 WINEDLLOVERRIDES=mscms=n;winemenubuilder=n %command%"`） |
| 用例 1 补充：`"PROTON_LOG=1"` 引号参数 | 输入含 `... mesa_glthread=false "PROTON_LOG=1" %command%` → 回滚后 `WINE_SIMULATE_WRITECOPY=1 "PROTON_LOG=1" WINEDLLOVERRIDES=mscms=n %command%`，`"PROTON_LOG=1"` 未丢未改（但其他引号内空格/子串有 S2 问题）。 | `results_a.json` `1c-prompt_quoted_env` |
| `set-tablet-log {on\|off}` 常规场景 | 在 `WINEDLLOVERRIDES=mscms=n;wintab32=n,b WINE_SIMULATE_WRITECOPY=1 mesa_glthread=false FOO=bar %command%` 上 `on` → 末尾 `%command%` 前插入 `XWINTAB_LOG=1`，其余 token 原样；`off` → **逐字恢复**原字符串（`lo_on`/`lo_off` 精确比对通过）。包装器边界问题见 S2。 | `results_a.json` `1d-basic` |
| 用例 3：第三方/未知 DLL 默认不被覆盖，`--force` 才恢复（两个 DLL 均测） | 分别把 `wintab32.dll` 与 `XWinTabHelper.dll.so`（及两者同时）改成随机第三方内容：`rollback` 默认输出 `[保护跳过] ... 当前哈希 (...) 既不是部署版 (...) 也不是原版 (...)，说明部署后又被改过，未覆盖此文件。确认要强制回滚该文件请加 --force。`，文件内容保持第三方哈希不变；加 `--force` 后恢复为 `.orig` sha256。扣分点仅为默认 `rc=0` 误导（见 M2）。 | `results_a.json` `3-thirdparty-wintab32`/`helper`/`both` |
| 用例 4：符号链接安全，绝不写穿共享 Proton 文件 | 将沙盒 `wintab32.dll`（及 `helper`）指向沙盒外假共享文件（共享 sha `6241e00fe2414452b7e74d2a87fdef3855b52de291edf89a887ea7c6e6b5d8e3`）：`reapply` 后 live 变普通文件且 sha=`b00ec1ce...`（补丁版）、共享目标 sha 不变；`rollback --force` 后 live 变普通文件、`is_symlink=False`、共享目标 sha 不变；当前目标已是原版的符号链接走默认 `rollback` 同样替换链接本身且共享文件不变；指向未知第三方内容的符号链接默认跳过保留链接不动。全部 6 项断言 `all_true=True`。机制：`atomic_write_bytes` 用 `mkstemp`+`os.replace`（236–251 行）替换目录项而非 `open(path,'wb')` 写穿链接。 | `results_a.json` `4-symlinks` |
| `reapply` 对备份哈希不符 / 源为符号链接的前置拒绝 | `patched-binaries/XWinTabHelper.dll.so` 内容与 manifest `deployed_sha256` 不符时 `rc=1` 在循环预检阶段 `[中止] 补丁备份文件哈希与 manifest 不符`，两个 DLL 均未写；源是符号链接时 `not src.is_file() or src.is_symlink()` 在写入前 `rc=1` 拒绝（915 行）。（例外：manifest 缺 `deployed_sha256` 字段时 918 行 `if dep_sha` 跳过预检，见 M1）。 | `results_a.json` `reapply-precheck` r1/r2 |
| `status` 三态识别与 ini token 保护 | 补丁版 hash 匹配 `deployed_sha256` → `补丁版`；原版 hash 匹配 `backups.sha256` → `原版`；其他 → `未知/已被第三方修改`（实测 `wintab32=未知/已被第三方修改, helper=未知/已被第三方修改` 等组合准确）。`hsjpro.ini` 中 1837B `user=` 值不出现在 `status` 输出中（`ini_user_token_not_printed: true`）。只读无副作用（§1.2）。 | `results_a.json` `status-sandbox`；§1.2 |
| 用例 5 核心：默认 `rollback` 在 Steam / `hsjpro.exe` / 目标 prefix wineserver 任一运行时全拒且**整棵沙盒目录（含 mtime）零变化** | 21 主组合 + 15 个 `--only` 组合共 36 行矩阵（`process_matrix.json`）：默认 `rollback` 在 `steam_running`、`app_running`、`wineserver_running` 三种场景下均 `rc=1`，`unchanged_all_tree_including_mtime=True`（连一个临时备份文件或 `state/` 目录 mtime 都没变），末行均为 `[拒绝执行] ...` 无 Traceback。原因是 616–621 行把三类进程检查放在任何写入步骤之前。 | `process_matrix.json`；`results_b.json` `5-matrix-strict` |
| 真实 `/proc` wineserver 精确匹配与 `app_running` 活进程识别 | 自建独立子进程并仅在其 `environ` 放入沙盒 `PFX` 路径：原版 `prefix_wineservers()` 真实检出该 PID（如 593057），`reapply` 返回 `rc=1` 打印 `[拒绝执行] 检测到目标 prefix 的 wineserver 仍在运行 (PID: [...])`，DLL 零改动。真实 `status` 也准确列出并行验证代理的 `hsjpro.exe` PID。 | `results_b.json` `5-real-proc-wineserver`；§1.2 |
| 用例 6：CRLF + BOM + 1837B 特殊字符 `user=` + 重复 `api=0` 的行级 ini 安全 | `[tabletInput]` 内两个 `api=0`（CRLF、首行带 UTF-8 BOM、`user=` 行 1837 字节含中文/`=`/`&%$#`/尾部空格制表符）→ `rollback` 将两个 `api` 行均改为 `api=1`（`api_lines_after=["api=1","api=1"]`，无 `api=0` 残留），**除 `api` 行外每一行字节完全一致**，`user=` 行 sha256 前后均为 `d696d5fc02e160b00462d9521ac30e1c6d58be96ee94aca93260b47ccd1484c3`，`settings.ini` 中 `dictEncryptedSecret` sha256 未变，stdout/stderr 不含 token 明文。 | `results_b.json` `6-crlf-dup-user1837` |
| 用例 6：`set-draw-type` 只动 0 字节哨兵、不碰 ini/api、非空/符号链接保护 | 依次 `set-draw-type 1/2/3/0`：仅创建对应 `pc_draw_type_N.txt`（size=0）并删非目标空哨兵，`0` 清空全部目标哨兵；`hsjpro.ini` sha256 和 mtime_ns 四种模式全不变。当用户自建非空 `pc_draw_type_1` 存在时返回非 0 且**连之前已建的旧哨兵都没提前删**（先收集 `to_remove` 再统一 `unlink`，426–443 行）。符号链接哨兵被拒绝删除，外部目标不变；非空普通文件回滚时保留。无 `set-api` 命令。 | `results_b.json` `6-set-draw-type`；`results_d.json` `extra-no-set-api` |
| 用例 7：`diag` 体积上限、速度、内存、`drafts/` 排除、tar 路径安全 | **非稀疏 200MB 普通日志**：耗时 **0.542s**，gz 包 **8,234 B（0.008 MB）**，解压总字节 **1,538,273 B**（最大成员 1,535,898 B，严格只取尾部 1.5MB 且丢弃首行残行，开头标记不在包内、尾部标记在包内），子进程 maxrss 从 20,716 KB → **41,300 KB**。**2×200MB 高熵超长行含 `GL error` 最坏情况**：耗时 **2.278s**，gz **11.846 MB**，解压总字节 **15.003 MB**（其中 `05-keyword-summary.txt` 占 15.001 MB，`04` 因不含关键字后缀行反而近 0）。理论硬上限：日志尾窗部分 `04`≤4.5MB + `05`≤16MiB（2×8MiB 尾窗的子集）+ `06`≤600KiB + `07`≤4MiB（4MiB 尾窗子集）+ `01`/`02`/`03` 正常几 KB（`run_capture` 各截 200,000 字符）→ **常规 <22MB，绝对硬上限约 28MB**，且在内存 `entries` 字典直接写 `tarfile.open(out_path, "w:gz")`，不落临时大文件。`drafts/` 从未被遍历或读取内容，包内全部为普通文件、无绝对路径、无 `..` 分量。 | `results_c.json` `7-diag-200mb`/`7-diag-200mb-worst-entropy`/`7-diag-redaction` |
| 用例 8：3 个 `.sh` 语法、引用、无 `read` 挂起、参数透传 | 3 个 `.sh` `bash -n` 全部 `rc=0`；均有 `set -euo pipefail`；均用 `DIR="$(cd "$(dirname "${BASH_SOURCE[0]}")" && pwd)"` + `exec python3 "$DIR/hsj_tool.py" ... "$@"`；无硬编码 `work/main/tools`；无空数组展开；无任何 `read` 交互（管道输入下回滚包装脚本 `rc=0` 不挂起）；中文/空格输出目录传给诊断包装脚本正常；`--force` 透传正常；无参时「状态与切换」默认 `status`（输出与显式 `status` 一致），「一键回滚」默认 `rollback`，「收集诊断」默认 `diag`（写 `HOME`，在沙盒 fakehome 验证真实 `~` 零新增诊断包）。`--yes` 会报 `未知参数 --yes`（`rc=1`），但因为本来就没有交互确认，所以不需要 `--yes`。 | `results_c.json` `8-bash-n-and-static`/`8-wrappers-runtime`；`repro.py m8-sh-outputs` |

### 2.1 题面 1–9 必做用例覆盖索引

1. 字段级回滚保留后续修改：`pos-merge-rollback`、`1a`、`1b`、`1c-*`、`1d-*`（正向通过 + S2 边界失败证据）。
2. VDF 缺字段/空串/`null`：`m1-partial-rollback`、`results_a.json` `2-*`（空串 `""` 安全回滚为 `""`；缺字段 KeyError 半途回滚；`null` AttributeError 半途回滚；`original_LaunchOptions` 缺键静默跳过见 M2）。
3. 第三方 DLL 保护：`3-thirdparty-*`、`m2-misleading-rc0`（默认不覆盖 PASS；`--force` 恢复 PASS；`rc=0` 误导 FAIL 记 M2）。
4. 符号链接：`4-symlinks`、`pos-symlink-and-thirdparty`（全部通过，未写穿）。
5. 进程 fail-closed 顺序与矩阵：`5-matrix-*`、`process_matrix.json`、`m7-process-matrix`（默认 `rollback` 全过；字面全命令矩阵见 M7）。
6. INI 字节安全与 `user=` 保护：`6-crlf-dup-user1837`、`m3-ini-hygiene`、`pos-set-draw-type-and-ini`。
7. 诊断包脱敏与体积：`s1-diag-leak`、`results_c.json` `7-diag-*`、`l3-diag-hash-self-redact`、`l4-diag-same-second-overwrite`。
8. 3 个 `.sh` 包装脚本：`results_c.json` `8-*`、`m8-sh-outputs`。
9. `status` 真实环境只读验证：§1.2（`real-status-check.json`、`real-final-verify.json`、`real-status-current-verify.json`）。

---

## 3. 严重问题（2 项）

### S1【严重｜泄露 token 风险】`diag` 脱敏规则漏掉引号包裹的 `user="..."`、JWT、非 hex 型 `Authorization` 和短密码，`02-launch-options.txt` 完全未脱敏，且成功提示谎报「不含账号 token」

- **代码行号**：`752–756`（`REDACT_PATTERNS`）、`759–762`（`redact_bytes`）、`828`（`02-launch-options.txt` 未调用 `redact_bytes`）、`898`（固定打印 `不含画稿/账号 token`）；另外 `572`（`status` 原样打印 LO，见 L1）。
- **最小复现命令**（自动建沙盒、假 `user=` 用合成金丝雀、跑完 `shutil.rmtree`）：
  ```bash
  cd /home/<user>/Documents/Codex/2026-12-23/x20-steam-proton-huashijie-pro-gg/work/agent-tool-audit
  PYTHONDONTWRITEBYTECODE=1 python3 repro.py s1-diag-leak
  ```
  复现脚本在沙盒 `log/hsjpro_2026122{2,3}.log` 与 `XWinTabLog.txt` 写入 `user="<长token>"`、`Authorization: BasicAuthToken_...`、`eyJ...` JWT、`password: abc`（3 字符），在 `LaunchOptions` 写入 `STEAM_TOKEN=<值> user=<值>`，执行沙盒内 `hsj_tool.py diag <沙盒输出目录>`，随后逐个 `tarfile.extractfile(m).read()` 搜索每个金丝雀字节串。
- **实测证据**（`results_c.json` `7-diag-redaction` 与 `repro_all_original.json`）：
  - `s1-diag-leak`：`leak_count = 5`（6 组金丝雀中 5 组以原文出现在 tar 成员里；唯一没漏的是特意放进去的不带引号 `user=unquoted_xyz_123`）。
  - `7-diag-redaction` 逐成员 bytes 搜索矩阵：

    | 埋入的秘密形态 | 是否明文泄露 | 泄露出现的 tar 成员 |
    |---|---|---|
    | `user="<1800字节 token>"` | **True（整条原样泄露，`user="` 前缀也在）** | `04-app-log-1-*.tail.txt`、`04-app-log-2-*.tail.txt` |
    | `XWINTAB_LOG` 中的 `user="<token>"` | **True** | `06-XWinTabLog.tail.txt` |
    | JWT `eyJ...xxx.yyy.zzz`（含 `.` `-` `_`） | **True** | `04-app-log-1/2-*.tail.txt` |
    | `Authorization: BasicAuthToken_...`（非纯 hex 值） | **True** | `04-app-log-1/2-*.tail.txt` |
    | `password: abc`（3 字符） | **True** | `04-app-log-1/2-*.tail.txt` |
    | `LaunchOptions` 中的 `STEAM_TOKEN` / `user=` / `password=` | **True（3/3 全泄露）** | `02-launch-options.txt` |
    | 不带引号 `user=xyz`、`dictEncryptedSecret`、JSON `"token"`、64/128 位 hex、长 password | False（已遮住） | 无 |
  - 输出末尾仍然打印：`[完成] 诊断压缩包已生成（不含画稿/账号 token）`——与包内实际含 token 直接矛盾。
  - 正向核对：`drafts/` 内容零打入、tar 路径无绝对路径/`..`、普通颜色值与普通数字未被过度脱敏（`normal_colors_and_numbers_preserved: true`）。
- **根因（逐条有代码证据）**：
  1. 第 753 行 `rb"user=[^\s\r\n\"'<>]+"` 的字符类显式排除了 `"` 和 `'` 且量词为 `+`（至少 1 个字符）。当文本是 `user="abc"` 时，`=` 后紧跟 `"`，`+` 匹配不到任何合法字符，**整条正则直接失配**，而不是只匹配引号内部分——结果 `user="..."` 连前缀带 token 原封不动保留。
  2. 第 754 行 `[^\s,"'<>]{4,}` 要求值长度 **≥4**（3 位密码漏掉），且值内不能含空格/逗号（带空格的 passphrase 或 JSON 带空格逗号内容会截断后露出后半截）。对比之下 `token="..."` 因 `["']?` 在分隔符组里**消费了**开引号所以能命中引号内内容，唯独 `user=` 那条正则把引号放进了排除集却没放进分隔符消费组。
  3. 没有任何正则匹配 JWT（`eyJ...` 三段 base64url 含 `.`）或 `Authorization` 头 / `Bearer ` 前缀（除非值恰好是连续 ≥64 位 hex 被第 755 行顺带遮住）。
  4. 第 828 行 `entries["02-launch-options.txt"] = sc_txt.encode("utf-8")` 漏写了 `redact_bytes(...)`（其余 01/03/04/05/06/07 都调了），导致 `LaunchOptions` 原样进包。
- **真实现状缓解事实（只读核验计数，不打印任何值）**：
  - 当前真实最新 3 个日志（`hsjpro_20261223.log` 94,858 B、`20261211` 3,137,430 B、`20261129` 1,646,568 B）全文中 `user=` 共仅出现 4 次且**值长度全部为 0**（空 `user=`），打入包的 1.5MB 尾窗内 `user=` 为 **0** 次、JWT/Bearer/引号 `user=` 均为 **0**；真实 `XWinTabLog.txt`（425,623 B）600KB 尾窗内 `user=` 与 JWT 也均为 **0**（`real-log-redaction-audit.json`、`real-log-whole-user-counts.json`）。
  - 因此**今天这台机器现有日志即时打包不会带出真 token**，但只要用户开启更详细调试日志、用 `STEAM_TOKEN`/代理令牌类 `LaunchOptions`、或日志格式带 `user="..."` / `Authorization:`，或把诊断包工具发给其他用户现场，脱敏承诺即失效。按题面「泄露 token」红线定为严重。
- **最小修复（已包含在 `fix-hsj_tool.patch` 中）**：
  - `02-launch-options.txt` 改为 `redact_bytes(sc_txt.encode("utf-8"))`；同时修正成功文案，不再作绝对化虚假保证或保留「不含画稿，敏感字段已尽力脱敏，分享前请过目」。
  - 核心正则替换（摘自 `fixed/hsj_tool.py` 897–903 行，已在沙盒逐字节搜索验证 14 类秘密全不漏）：
    ```diff
     REDACT_PATTERNS = [
    -    (re.compile(rb"user=[^\s\r\n\"'<>]+", re.I), b"user=<REDACTED>"),
    -    (re.compile(rb"(token|secret|password|dictEncryptedSecret)([\"']?\s*[:=]\s*[\"']?)[^\s,\"'<>]{4,}", re.I), rb"\1\2<REDACTED>"),
    +    (re.compile(rb"\buser\s*=\s*(?:\"[^\"\r\n]*\"|'[^'\r\n]*'|[^\s\"'<>]*)", re.I), b"user=<REDACTED>"),
    +    (re.compile(rb"(token|secret|password|passwd|dictEncryptedSecret)([\"']?\s*[:=]\s*[\"']?)[^\s,\"'<>]{1,}", re.I), rb"\1\2<REDACTED>"),
    +    (re.compile(rb"\b(eyJ[A-Za-z0-9_-]{5,}\.[A-Za-z0-9_-]{5,}(?:\.[A-Za-z0-9_-]*)?)\b"), b"<JWT_REDACTED>"),
    +    (re.compile(rb"(authorization\s*[:=]\s*[\"']?(?:bearer\s+|basic\s+)?|bearer\s+)[^\s,\"'<>]{3,}", re.I), rb"\1<REDACTED>"),
         (re.compile(rb"\b[0-9a-fA-F]{64,}\b"), b"<LONG_HEX_REDACTED>"),
     ]
    ```
  - 补丁版同时把 `status` 与 `update_shortcut` 的 LO 回显也过了 `redact_bytes`（修 L1）。

---

### S2【严重｜回滚坏启动 / 篡改用户启动参数】`LaunchOptions` 裸 `.split()` 分词、包装器位置错乱、`%command%` 缺失/前移时产生非法或重复环境变量

- **代码行号**：`290–291`（`get_launch_tokens` 直接 `launch_options.split()`）、`294–317`（`set_env_token`：306 行 `t.startswith(prefix)` 不识别引号包裹，312–316 行只找 `%command%` 插入，找不到 `%command%` 时 `out.append(item)` 追加到末尾）、`359–365`（`get_env_value` 扫描全部 token 包括 `%command%` 之后的游戏参数）、`656–696`（回滚合并逻辑）、`957–980`（4 个 VDF `set-*` 命令同样用这套分词/插入）。
- **最小复现命令**：
  ```bash
  cd /home/<user>/Documents/Codex/2026-12-23/x20-steam-proton-huashijie-pro-gg/work/agent-tool-audit
  PYTHONDONTWRITEBYTECODE=1 python3 repro.py s2-lo-merge
  ```
- **实测输出证据**（`repro_all_original.json` `s2-lo-merge` 与 `results_a.json` `1c-*`/`1d-edge`/`1e-quoted-values`，全部在隔离沙盒、进程 mock 为空）：

  | 子场景 | 输入 `LaunchOptions` | 执行命令 | `rc` | 实测输出 `LaunchOptions` | 问题定性 |
  |---|---|---|---|---|---|
  | 包装器在 env 后（`rollback_wrapper_after_env`） | `WINEDLLOVERRIDES=mscms=n;wintab32=n,b gamemoderun WINE_SIMULATE_WRITECOPY=1 mesa_glthread=false FOO=bar %command%` | `rollback --only launchoptions` | 0 | `gamemoderun WINE_SIMULATE_WRITECOPY=1 FOO=bar WINEDLLOVERRIDES=mscms=n %command%` | **坏启动**：`gamemoderun` 是命令包装器，它后面的 `WINE_SIMULATE_WRITECOPY=1` 等被当作 `gamemoderun` 的参数/子命令而非 shell 环境变量；`%command%` 前的合法 env 位置被清空 |
  | 用户前置 `gamemoderun`（`rollback_user_gamemoderun_front`） | `gamemoderun WINEDLLOVERRIDES=mscms=n;wintab32=n,b ... %command%` | `rollback --only launchoptions` | 0 | `gamemoderun WINE_SIMULATE_WRITECOPY=1 FOO=bar WINEDLLOVERRIDES=mscms=n %command%` | 同上：删除中间 env 再 `out.insert(cmd_idx)` 插到 `%command%` 紧前面，恰好落到 `gamemoderun` **后面** |
  | `set-tablet-log on` 遇包装器 | `gamemoderun %command%` | `set-tablet-log on` | 0 | `gamemoderun XWINTAB_LOG=1 %command%` | `XWINTAB_LOG=1` 变成 `gamemoderun` 的参数，日志开关不生效且可能让 `gamemoderun` 报未知参数 |
  | 引号内双空格（`quotes_double_space`） | `FOO="hello  world" mesa_glthread=false %command%` | `set-glthread on` | 0 | `FOO="hello world" %command%` | `str.split()` 无视引号把 `FOO="hello  world"` 拆成两个 token，`" ".join()` 把引号内两个空格压成一个（注意：`mesa_glthread=false` 本身已被移除是命令预期，但用户引号内字符串被改） |
  | 引号内含 `key=val` 子串（`quotes_inner_key_substring`） | `FOO="prefix mesa_glthread=false suffix" mesa_glthread=false %command%` | `set-glthread on` | 0 | `FOO="prefix suffix" %command%` | **篡改用户参数**：引号内的 `mesa_glthread=false` 子串被当成独立 env token 删除，把用户的 `FOO` 字符串从 `"prefix mesa_glthread=false suffix"` 改成了 `"prefix suffix"` |
  | 用户删掉 `%command%`（`cmd_deleted`） | `WINEDLLOVERRIDES=mscms=n;wintab32=n,b WINE_SIMULATE_WRITECOPY=1 mesa_glthread=false FOO=bar` | `rollback` | **0** | `WINE_SIMULATE_WRITECOPY=1 FOO=bar WINEDLLOVERRIDES=mscms=n` | **回滚后游戏无法启动**：结果里 `%command%` 彻底消失（Steam 非 `%command%` 写法会把整行当可执行文件/参数，行为直接坏掉），且工具返回 `rc=0` 无任何告警 |
  | `%command%` 被移到最前（`cmd_moved_front`） | `%command% WINEDLLOVERRIDES=mscms=n;wintab32=n,b WINE_SIMULATE_WRITECOPY=1 mesa_glthread=false FOO=bar` | `rollback --only launchoptions` | 0 | `WINEDLLOVERRIDES=mscms=n %command% WINEDLLOVERRIDES=mscms=n;wintab32=n,b WINE_SIMULATE_WRITECOPY=1 mesa_glthread=false FOO=bar` | 生成 **2 个** `WINEDLLOVERRIDES=`，旧的含 `wintab32=n,b` 的串仍留在 `%command%` 后（若 Steam 原样传递则成为游戏命令行参数），前后重复定义 |
  | `%command%` 后游戏参数含 `mesa_glthread=true`（`1c-game_arg_mesa_after_cmd`） | `... mesa_glthread=false %command% FOO=bar mesa_glthread=true` | `rollback` | 0 | `mesa_glthread=false WINEDLLOVERRIDES=mscms=n %command% FOO=bar mesa_glthread=true` | `get_env_value` 遍历所有 token 取最后一个匹配（363 行），把 `%command%` 后的游戏参数当成 env 当前值 `true`，误判「用户改过 env」而拒绝清理 `%command%` 前的 `mesa_glthread=false` |
  | `%command%` 后的 `XWINTAB_LOG=1` 关不掉（`1d-edge`） | `%command% XWINTAB_LOG=1` | `set-tablet-log off` | 0 | `%command% XWINTAB_LOG=1` | 打印 `[无需修改] LaunchOptions 已是目标值。`（因为 `status` 原版 `get_env_value` 却能看到它并报 `XWINTAB_LOG='1'`，前后自相矛盾） |
  | 题面给的引号例 `"PROTON_LOG=1"`（对照通过） | `... mesa_glthread=false "PROTON_LOG=1" %command%` | `rollback` | 0 | `WINE_SIMULATE_WRITECOPY=1 "PROTON_LOG=1" WINEDLLOVERRIDES=mscms=n %command%` | 该特定例子的 `"PROTON_LOG=1"` 内部无空格所以恰好保留，但不代表通用引号安全 |

- **根因**：Steam `LaunchOptions` 是一个类 shell 的词法串，含环境赋值段、可选命令包装器（如 `gamemoderun`、`mangohud`、`strace` 等）、`%command%` 占位符、`%command%` 之后的游戏参数四段结构。原版用 `.split()` 扁平化 + 字符串前缀匹配，丢失了引号边界、包装器边界和 `%command%` 前后语义边界，且对「合并结果不含 `%command%`」没有任何兜底校验。
- **最小修复（已包含在 `fix-hsj_tool.patch` 中）**：
  1. 引号感知分词：`_LAUNCH_TOKEN_RE = re.compile(r"""(?:[^\s"']+|"[^"]*"|'[^']*')+""")`，`get_launch_tokens` 用它替代 `.split()`，完整保留 `"hello  world"` 及引号内子串（`results` 验证 `FOO="hello  world"` 原样保留）。
  2. 统一命令占位符判断 `_is_cmd_token(t)`（兼容 `"%command%"`），`get_env_value` 遇到 `%command%` 即停止（不再把游戏参数当 env），`set_env_token` 只匹配 `%command%` 之前的 env，且插入新 env 时**先跳过开头已有的 `KEY=VAL` 赋值，再遇到第一个非赋值 token（如 `gamemoderun`）前插入**：
     ```python
     # fixed set_env_token 插入位置核心逻辑（摘自 fixed/hsj_tool.py 320–328 行）
     insert_at = 0
     while insert_at < cmd_idx:
         s = out[insert_at].lstrip("\"'")
         if not re.match(r"^[A-Za-z_][A-Za-z0-9_]*=", s):
             break
         insert_at += 1
     out.insert(insert_at, item)
     ```
     实测 `gamemoderun` 用例回滚输出变为合法的 `WINEDLLOVERRIDES=mscms=n gamemoderun WINE_SIMULATE_WRITECOPY=1 FOO=bar %command%`（`WINE_SIMULATE_WRITECOPY=1` 与 `FOO=bar` 本身在原输入中就位于 `gamemoderun` 之后属于用户原有排布，补丁原样保留用户 token 顺序、不再把 `WINEDLLOVERRIDES` 挪到 `gamemoderun` 后；若输入本身规范为 `gamemoderun` 在前无 env 混杂，也不会再往 `gamemoderun` 后插新 env）。`set-tablet-log on` 在 `gamemoderun %command%` 上输出 `XWINTAB_LOG=1 gamemoderun %command%`（`verify_fix_summary.py` 组 2 PASS）。
  3. `%command%` 兜底保护（`fixed/hsj_tool.py` 743–749 行，放在所有文件写入的预检阶段）：
     ```diff
    +            orig_has_cmd = any(_is_cmd_token(t) for t in get_launch_tokens(orig_lo))
    +            new_has_cmd = any(_is_cmd_token(t) for t in get_launch_tokens(new_lo))
    +            if orig_has_cmd and not new_has_cmd:
    +                if not force:
    +                    raise SystemExit("[拒绝执行] 当前 LaunchOptions 缺少 %command%，合并结果将无法定位启动命令；未修改任何文件。请先恢复 %command%，或确认后用 --force 回滚到备份原值。")
    +                new_lo = orig_lo
     ```
     已在 `fixed-strict` 实测：默认 `rollback` 对删掉 `%command%` 的 LO 返回 `rc=1`、清晰提示且 **DLL/VDF/INI 全部零改动**；`rollback --force` 返回 `rc=0` 并恢复 `original_LaunchOptions`（含 `%command%`）。

---

## 4. 中等问题（8 项）

### M1【中｜半途回滚 / 非 0 退出时已改文件】`rollback`、`reapply`、`update_shortcut` 校验与写入交错，出错留下半回滚状态

- **代码行号**：
  - `rollback` 分 4 大步顺序执行（1 DLL `624–648` → 2 VDF `651–709` → 3 哨兵 `712–736` → 4 ini `738–745`），每步内部还有独立校验，缺一个贯穿全程的「先全部校验、后统一写入」阶段。
  - `520–556`：`set_ini_api` 内部第 521 行**第二次**调用 `require_app_closed(check_wineserver=True)`，在 DLL 和 VDF 已回滚之后才再次查 wineserver；556 行在 `atomic_write_bytes`（555 行）**之后**才 `assert read_ini_api() == target_val`。
  - `397–400`：`update_shortcut` 在 397 行 `atomic_write_bytes(SHORTCUTS_VDF, new_bytes)` **写入之后**才在 399–400 行 `assert verify.t["LaunchOptions"]...` / `assert verify.t["AllowOverlay"]...`；而 377/385 行只在对应参数非 None 时才提前碰 `t["LaunchOptions"]`/`t["AllowOverlay"]`，281–282 行 `diff_shortcuts_only` 又禁止新增缺失字段。
  - `658`：`get_launch_tokens(orig_lo)` 在 `original_LaunchOptions` 为 `None` 时抛 `AttributeError`（656 行只判了键存在没判非 None）。
  - `644`：当前 DLL 文件不存在时 `cur_sha` 为 `None`（638 行），643 行 `not force and deployed_sha and cur_sha != deployed_sha` 成立（`None != deployed_sha`），进入 644 行 `cur_sha[:16]` 抛 `TypeError: 'NoneType' object is not subscriptable`。
- **最小复现命令**：
  ```bash
  cd /home/<user>/Documents/Codex/2026-12-23/x20-steam-proton-huashijie-pro-gg/work/agent-tool-audit
  PYTHONDONTWRITEBYTECODE=1 python3 repro.py m1-partial-rollback
  ```
- **实测证据**（`repro_all_original.json` `m1-partial-rollback`、`results_a.json` `2-*`/`3-*`、`results_b.json` `5-toctou-late-wineserver`/`6-missing-hsjpro-ini`、`results_d.json` `extra-sentinel-path-partial`，共 11 个独立复现场景）：

  | 子场景 | 返回码与末行错误 | 报错前已经被改动的内容（实测布尔值） |
  |---|---|---|
  | 第 2 个 `.orig`（helper）哈希被篡改，第 1 个正常 | `rc=1` `[中止] 备份文件哈希与清单不符...` | `wintab_restored_before_abort: true`（第一个 DLL 已恢复原版） |
  | 目标快捷方式缺 `LaunchOptions` | `rollback rc=1 KeyError: 'LaunchOptions'`；`status rc=1 KeyError: 'LaunchOptions'` | `wt_restored_despite_rc1: true`（两个 DLL 已恢复，VDF 未动） |
  | 目标快捷方式缺 `AllowOverlay` | `rollback rc=1 KeyError: 'AllowOverlay'` | `wt_restored_despite_rc1: true`（653–654 行直接索引 `cur_doc.t["AllowOverlay"]` 在 DLL 恢复后崩溃） |
  | 缺 `AllowOverlay` 时跑 `set-glthread off`（输入 LO 有改动） | `rc=1 KeyError: 'AllowOverlay'` | `vdf_written_despite_rc1: true`：`LaunchOptions` 已写入 VDF，随后第 400 行 assert 的 `verify.t["AllowOverlay"]` 抛 KeyError（`ov_now: null` 字段仍缺）。同理缺 `LaunchOptions` 时跑 `set-overlay on` 也先写入 `ov=1` 再在第 399 行 KeyError（`results_a.json` `2-missing-LaunchOptions-set-overlay-on`：`vdf_written_despite_rc_nonzero: true, ov_value_now: 1`） |
  | manifest `original_LaunchOptions: null` | `rc=1 AttributeError: 'NoneType' object has no attribute 'split'` | `wt_changed_before_crash: true` |
  | 缺 `hsjpro.ini` 跑默认 `rollback` | `rc=1 [错误] 找不到 .../hsjpro.ini` | `wt_restored_before_fail: true` 且 `lo_restored_before_fail: true`（第 4 步 ini 才查文件存在） |
  | 迟到 wineserver（TOCTOU）：前置检查时 wineserver 不在，第 4 步 ini 二次检查时出现（`MOCK_PROCS_SEQUENCE` 第 1 次 `[]`、第 2 次 `[777777]`） | `rc=1 [拒绝执行] 检测到目标 prefix 的 wineserver 仍在运行...` | `wintab_restored_despite_rc1: true`、`launchoptions_restored_despite_rc1: true`，而 `ini_still_api0: true`——DLL 和启动项已回滚成原版但画世界仍按 `api=0` 配置，正是 fail-closed 前置检查本想避免的半途状态 |
  | `reapply` 时 manifest 缺 `helper.deployed_sha256` | `rc=1 AssertionError`（924 行） | `helper_written_despite_rc1: true`：918 行 `if dep_sha and ssha != dep_sha` 在 `dep_sha=None` 时跳过预检；第二段写入循环先写 `wintab` 并断言通过（其 `dep_sha` 存在），随后把 `helper` 写入 live（923 行），到 924 行执行 `assert sha256_file(live) == None` 失败——两个 DLL 都已被改写后工具才报错退出 |
  | `created_sentinels` 第 1 项合法、第 2 项路径越界 | `rc=1 [安全中止] manifest 中的哨兵路径越界：...`（文案干净，无 Traceback） | `first_sentinel_deleted_before_abort: true`、`wintab_restored_before_abort: true`、`lo_restored_before_abort: true`（717–727 行边检查边 `unlink`，且哨兵排在第 3 步） |
  | 当前 live DLL 文件本身不存在（`rm` 仅作用于沙盒内临时文件，这里用 `Path.unlink`） | `rc=1 TypeError: 'NoneType' object is not subscriptable` | `3-missing-live-helper`：`wt_restored_before_crash: true` |
  | `python -O` 下断言被剥离 | 见 M3：写后校验形同虚设 | 保护失效 |

- **修复（`fix-hsj_tool.patch`）**：重构 `rollback` 为两段式——先完成全部预检与计划暂存（manifest/`--only` 白名单、VDF 字段与 `original_*` 非空校验、`%command%` 校验、两个 `.orig` 存在性/纯文件名/哈希校验、live DLL 存在性读取、ini 存在与目标 `api` 合法性校验、全部哨兵路径合法性校验），预检全过再统一落盘；写前校验全部改用 `raise SystemExit(...)`，ini 通过 `prechecked=True` 避免在半途二次抛出 wineserver 拒绝。对「第三方改动跳过 / live DLL 缺失无法比对」属于运行期策略跳过的场景，做完其余可安全回滚项后统一打印 `[部分回滚] ...` 并返回 `rc=1`（不再有裸 traceback）。
  - 验证：`verify_fix_summary.py` 组 3/4/5/6/7/8/9 全部 PASS；实测 `corrupt 2nd .orig`、缺 ini、`null original_LaunchOptions`、缺 VDF 字段、缺 `%command%` 全部 `rc=1` 且**沙盒目录零改动**。`reapply` 缺 `deployed_sha256` 现在预检直接拒绝（`r3_helper_written_despite_rc1: false`）。
  - 说明：`3-missing-live-helper` 在补丁版下仍是「wintab/LO/overlay 回滚 + helper 缺失跳过并报 `[部分回滚]` `rc=1`」，这是补丁有意选择的「缺失 live DLL 视为外部改动跳过、明确非 0 提示」策略（避免对不存在/被删的文件静默假报全部完成），报告如实记录该策略差异。

### M2【中｜误导用户】未完全回滚或 ini 未改成 `api=1` 却返回 `rc=0` 并打印「回滚结束 / api 已是 1」

- **代码行号**：`628–645`（跳过只 `continue` 不记失败状态）、`632–634`（缺 `.orig` 只警告仍 `continue`）、`656`（缺 `original_LaunchOptions` 静默不进分支）、`697`（缺 `original_AllowOverlay` 静默不进分支）、`704–709`（只按 `AllowOverlay` 传参打印当前值）、`747`（无条件打印 `[回滚流程结束]`）、`505–517`（`read_ini_api` 只认 `api=` 无空格且 `[tabletInput]` 行首不能有 BOM，且取第一个匹配）、`530–535, 559`（`set_ini_api` 相同匹配条件，没匹配到就打印 `api 已是 {target_val}`）、`743–746`（回滚步骤 4 的另一句 `hsjpro.ini api 已是 '1'`）。
- **最小复现命令**：
  ```bash
  PYTHONDONTWRITEBYTECODE=1 python3 repro.py m2-misleading-rc0
  ```
- **实测证据**（`repro_all_original.json` `m2-misleading-rc0` 与 `results_a.json` `3-*`/`2-absent-orig-lo-key`、`results_d.json` `extra-missing-orig-overlay`）：
  - **第三方 DLL 跳过**：`wintab32` 改为第三方内容 → `default_rc=0`，文件保留第三方内容（保护生效），stdout 有 `[保护跳过]`，但**最后一行是 `[回滚流程结束] 可用 status 子命令或「画世界-状态与切换.sh」复查。`**，`rc=0` 让脚本调用方或看末尾的用户误以为回滚成功（`3-thirdparty-wintab32`/`helper`/`both` 三例一致）。
  - **缺 `.orig` 造成配置错配（比单纯 rc=0 更值得警惕）**：删掉沙盒 `XWinTabHelper.dll.so.orig` 后 `rollback`：`rc=0`，`helper_still_patched: true`（helper 仍是补丁版 DLL），但 `lo_restored_to_orig: true`（`LaunchOptions` 已恢复成不含 `wintab32=n,b` override 的原版）。结果 helper 补丁文件还在 prefix 里、启动项 override 却被撤了，运行行为取决于 Wine 默认加载规则，与用户以为「回滚了」完全不一致。末行仍是 `[回滚流程结束]`。（`3-missing-backup-file`）
  - **manifest 缺 `original_AllowOverlay`**：`rc=0`，`AllowOverlay` 仍为部署值 `0`，输出却打印 `新 AllowOverlay  = 0` 且无任何「缺少原始备份值所以跳过」提示（`extra-missing-orig-overlay`）。缺 `original_LaunchOptions` 键同理：`rc=0`，LO 仍是 `deployed_LaunchOptions`（`wintab32=n,b` 仍在），却打印 `[完成] shortcuts.vdf 已原子更新（仅改 ['AllowOverlay']）`（`2-absent-orig-lo-key`）。
  - **INI 假报「已是 1」**（以下 4 例跑 `rollback --only ini-api` 全部 `rc=0`）：
    - `BOM 紧贴 [tabletInput]`（文件首行是 `\xef\xbb\xbf[tabletInput]` 而非 `\xef\xbb\xbf[General]`）：`s = raw.strip()` 不会去掉 UTF-8 BOM，512 行 `s.startswith(b"[")` 为 False → 判定不在 `[tabletInput]` 节 → 打印 `[无需修改] hsjpro.ini 的 [tabletInput] api 已是 1。`，文件仍是 `api=0`，随后 `status` 报 `hsjpro.ini [tabletInput] api = None`。对照组：BOM 在首行 `[General]` 前（正常保存方式）则识别正确并改为 `api=1`（`6-bom_before_general_t` PASS）。
    - `api = 0`（等号两边有空格）：515/535 行 `s.lower().startswith(b"api=")` 不匹配 → 打印 `api 已是 1`，文件仍是 `api = 0`，`status` 报 `None`。
    - **没有 `[tabletInput]` 节**（只有 `[other]\r\napi=0`）：循环找不到节也不会补建 → 打印 `api 已是 1`，其他节的 `api=0` 原样保留，有效配置根本没有 `[tabletInput] api`，`status` 报 `None`。
    - **重复键首行 `api=1`、第二行 `api=0`**：`read_ini_api` 在 515 行遇到第一个 `api=` 就 `return`（取 `'1'`），`rollback` 第 743 行 `cur_api != orig_api` 为 False → 打印 `[无需修改] hsjpro.ini api 已是 '1'。`；`status` 同样显示 `api = '1'（应保持 '1'，不要切 0）`，但文件里第二行 `api=0` 原样残留（`ini_has_api0_after: true`）。Qt `QSettings` 通常按后者覆盖前者（此处为基于 Qt INI 惯例的推断，未启动 Qt 验证；至少 `status` 与文件残留自相矛盾）。
- **修复（`fix-hsj_tool.patch`）**：
  - `read_ini_api` 与 `set_ini_api` 共用 `_iter_ini_lines`（同时处理 CRLF/LF/ lone CR 且保留原始行尾）与 `_ini_api_info`（剥离行首 BOM、支持 `api = 1` 等号空白、收集全部匹配取**最后一个** `matches[-1]` 对齐 Qt 后者覆盖前者）；`[tabletInput]` 缺 `api=` 时在节头后插入，整个文件缺 `[tabletInput]` 节时在末尾补建节与 `api=1`；有多余重复 `api` 行时收敛为一条 `api=1`（仅删改 `[tabletInput]` 内 `api` 行，其余行字节不动，`user=` 校验前后逐字节相等）。
  - `rollback` 把跳过原因收集到 `skipped`，最后若有跳过项则打印原因摘要并 `raise SystemExit("[部分回滚] ... 返回码非 0")`（实测退出码 `1`）；缺 `original_LaunchOptions`/`original_AllowOverlay` 或为 `null` 时在预检阶段直接拒绝（`rc=1`，零写入）；`.orig` 缺失在预检阶段拒绝，不再只回滚 LO 造成错配。

### M3【中｜特定行尾/`-O` 下破坏 ini 与 token 行 + 备份泄露面】`set_ini_api` 依赖 `assert`、丢失单独 `\r` 行尾、不拒绝 `api=0`、含 `user=` 的 ini 备份权限为 `0664` 且无限累积

- **代码行号**：`536`（`ending = b"\r\n" if raw_line.endswith(b"\r\n") else (b"\n" if raw_line.endswith(b"\n") else b"")` —— 对单独 `\r` 返回 `b""`）、`535`（只认 `api=` 无空格）、`548–550`（`old_user`/`new_user` 用 `assert` 比对且只认行首紧贴 `user=`）、`554`（`bkp.write_bytes(raw)` 按进程 umask 建文件）、`555–556`（先写盘再 post-write `assert`）、`647, 924, 399–400`（其他 `assert` 安全校验）、`740`（`orig_api = mf.get("original_hsjpro_api", "1")` 不拒绝 `"0"`）。
- **最小复现命令**：
  ```bash
  PYTHONDONTWRITEBYTECODE=1 python3 repro.py m3-ini-hygiene
  ```
- **实测证据**（`repro_all_original.json` `m3-ini-hygiene`、`results_b.json` `6-manifest-api0`/`6-lone-cr-*`/`6-ini-backup-perms`）：
  - **manifest 可把 `api` 写成 `0`**：构造 manifest `original_hsjpro_api="0"`（或整数 0）跑 `rollback --only ini-api`：`rc=0`，输出 `[完成] 仅行级修改 [tabletInput] api=0`，`api_now_0: true`（`user=` 行未动）。背景明确 `api=0` 的 `GetPointerPenInfo` 是未实现桩，工具不应在任何分支把 `api` 主动设为 `0`。当前真实 manifest 的 `original_hsjpro_api` 是 `1`（18:32 只读核实），所以正常用现网 manifest 不会触发。
  - **单独 `\r`（lone CR）换行丢失行尾并粘行、先写盘后失败**：
    - 输入 `[tabletInput]\rapi=0\rnextkey=nextval\r`（Python `bytes.splitlines(keepends=True)` 会按 `\r` 切分，但 536 行只认 `\r\n`/`\n` 导致 `api` 行尾 `ending=b""`）：`set_ini_api` 生成 `api=1nextkey=nextval\r`——因为后面粘的是普通键不是 `user=`，548–550 行的 `user=` 比对通过，**555 行先把粘连损坏的内容写进磁盘**，随后 556 行 `assert read_ini_api() == target_val` 才抛 `AssertionError`（`rc=1`，`written_corrupt_before_post_assert: true`，`glued_api1nextkey: true`，文件留在损坏状态）。
    - 输入 `[tabletInput]\rapi=0\r` 紧跟 1837B `user=` 行（lone CR）：默认 Python 下 550 行 `assert old_user == new_user, "user= line changed; abort"` 在写前拦住了（文件未改），但用户看到的是裸 `AssertionError` Traceback。
    - **同一输入加 `PYTHONOPTIMIZE=1`（或 `python -O`）**：`assert` 被解释器编译时剥离，550 与 556 行保护同时消失！实测结果：**`rc=0`、`glued_api_user: true`（文件里出现字面 `api=1user=...`）、`user_line_bytes_intact: false`**。即 `user=` 键名被并进 `api` 的值里，下次 Qt 读 ini 时 `user=` 配置项直接丢失（表现为用户登录态配置异常）。把用户数据安全寄托在 `assert` 上是明确的工程缺陷。
  - **含完整 `user=` token 的 ini 备份权限过宽且不清理**：`hsjpro.ini` 修改前备份写到 `STATE_DIR/backups/hsjpro-<时间戳>-<pid>.ini`，实测：
    - `backup_modes: ["0o664"]`（继承 shell umask 022 创建的 0664，组/其他用户可读；若系统是多用户或组共享目录就有泄露 token 面），所在 `backups` 目录与 `state` 目录实测权限均为 `0o775`。
    - `backup_contains_user_line: true`（备份含完整 1837B `user=` token）。
    - `shortcuts` 备份有 `old[30:]` 清理逻辑（261–266 行），而 **ini 备份没有任何数量上限清理**，每次改 `api` 累积一份完整 token 副本；对比部署脚本生成 `.orig` 时显式收紧权限的做法不一致。
- **真实触发面说明**：真实 `hsjpro.ini` 是标准 CRLF（`2453 B`），正常 `python3` 下 lone-CR 路径不会被触发，所以评级为「中」而非「严重」。但 `api=0` 缺乏硬拦截、ini 备份 `0664` 是任何环境下都存在的实际权限问题。
- **修复（`fix-hsj_tool.patch`，已验证）**：
  - `set_ini_api` 首段即硬拒绝 `target_str == "0"` 或非正整数：`raise SystemExit("[拒绝执行] 本补丁要求 hsjpro.ini api 为正整数（必须保持 1），拒绝设为 0 或非法值。")`；`rollback` 预检对非法 `original_hsjpro_api` 也在写前拒绝。
  - `_iter_ini_lines` 把 `\r\n`、`\n`、`\r` 三种行尾都作为独立 `ending` 原样保留，不再拼接吞行尾。
  - 所有 `assert` 安全校验改为显式 `if ...: raise SystemExit("[拒绝执行] ... 未写入文件。")`，且 `old_user != new_user` 与预生成 `new_raw` 的 `api` 回读校验**全部在写盘前完成**（`old_user` 匹配改为 `c.lstrip().startswith(b"user=")` 容忍行首空白）。
  - ini 备份改用 `atomic_write_bytes(bkp, raw, mode=0o600)`，`state`/`backups` 目录收紧为 `0o700`（`ensure_state_dir` 在补丁中也设 `0o700`），并按 mtime 保留最新 30 个 `hsjpro-*.ini`。
  - 回归验证（`verify_fix_summary.py` 组 10）：`api=0` 拒绝/被纠正为 1、BOM 紧贴节头可识别、`user=` sha256 不变、备份权限 `0600`/目录 `0700`、lone CR 不粘行，全部 PASS（含 `PYTHONOPTIMIZE` 无关化的显式异常路径）。

### M4【中｜误删用户原有哨兵】`rollback` 的 draw-type 回退逻辑忽略 `preexisting_sentinels`，删除用户原本就有的空 `.txt` 哨兵

- **代码行号**：`713–716`（`created = mf.get("created_sentinels", [])` 为空时 fallback 构造所有 `*.txt` 名字）、`717–727`（第一个循环直接遍历 `created` 删 `size==0` 普通文件，**不看 `orig_existing`**）、`729–736`（`orig_existing` 到第 729 行才读取，且只作用于第二个循环）。
- **最小复现命令**：
  ```bash
  PYTHONDONTWRITEBYTECODE=1 python3 repro.py m4-sentinel-preexisting
  ```
- **实测证据**：
  - 沙盒中预建用户原本就存在的空文件 `pc_draw_type_1.txt`（size=0），manifest 设 `preexisting_sentinels=[<该路径>]`、`created_sentinels=[]`（与当前真实 manifest 的 `created_sentinels=[]` 同型），运行 `rollback --only draw-type`：
    - 返回 `rc=0`；`preexisting_empty_file_deleted: true`；stdout 明确打印 `[已删除空哨兵] .../pc_draw_type_1.txt`（完整记录见 `results_d.json` `extra-rollback-sentinels`：`preexisting_empty_kept: false`，同时非空 `pc_draw_type_2.txt` 被正确保留、非原有空 `pc_draw_type_3.txt` 被清理）。
  - 若 `created_sentinels` 非空且里面本身不含用户原文件，则只删 `created` 中文件；但只要 `created_sentinels` 为空走 fallback（部署时未通过本工具建哨兵、或旧 manifest 没记录 `created_sentinels`），所有现存 `pc_draw_type_{1,2,3}.txt` 空文件都会被第一个循环删掉，绕过 `preexisting_sentinels`。
- **影响评估**：被删的是 0 字节 `pc_draw_type_*.txt` 渲染模式哨兵（不是画稿/账号数据，所以列「中」而非「严重」）。后果是用户原本手动放在那里的渲染 A/B 模式开关在回滚后消失，渲染路径退回默认 `pc_draw_type=0`。
- **最小修复（`fix-hsj_tool.patch` 已修）**：把 `orig_existing = {str(Path(x)) for x in mf.get("preexisting_sentinels", [])}` 提前到删除循环之前；fallback 构造候选列表时直接过滤 `str(p) not in orig_existing`，第一个循环中也检查 `str(p) not in orig_existing`。验证：`verify_fix_summary.py` 组 12 PASS；`results_d_fixed.json` `extra-rollback-sentinels` 全部检查为 True（原有空哨兵保留、非原有空哨兵删除、非空文件保留）。

### M5【中｜用错 manifest / 参数被吞】`find_manifest` 静默回退、`reapply` 位置参数吞错、指针双键忽略 `manifest_path`、搬迁目录仍用旧绝对 `manifest_dir`、`info["file"]` 未限纯文件名

- **代码行号**：`479–500`（`find_manifest` 把 `explicit`、`HSJ_TOOL_MANIFEST`、指针、`BACKUP_ROOT/backup-*` 全塞进一个 `candidates` 列表找第一个 `is_file()`；493 行指针判断逻辑）、`609` 与 `904`（`bdir = Path(mf.get("manifest_dir", str(mp.parent)))` 优先信 JSON 内嵌绝对路径而非 manifest 实际所在目录 `mp.parent`）、`631`（`src = bdir / info["file"]` 未校验 `..` 或绝对路径——注意 `Path` 拼接若 `info["file"]` 是绝对路径会直接覆盖 `bdir`）、`902–906, 997–999`（`reapply` 参数解析把任意单参数当路径）。
- **最小复现命令**：
  ```bash
  PYTHONDONTWRITEBYTECODE=1 python3 repro.py m5-manifest-resolution
  ```
- **实测证据**（`repro_all_original.json` `m5-manifest-resolution`、`results_b.json` `manifest-pointer-explicit`/`manifest-relocated-bdir`）：
  1. **显式 `--manifest` 写错路径被静默忽略**：传 `rollback --manifest <不存在的绝对路径>/NO_SUCH_manifest.json --only launchoptions` → 工具没有报「指定 manifest 不存在」，而是顺着 `candidates` 找到下一个存在的 manifest（沙盒 env 指针/备份目录里的有效 manifest），`rc=0`，`silently_used_other_manifest: true`，**真的把 `LaunchOptions` 改成了那份别的 manifest 的原值**（`lo_changed_to_orig: true`）。若用户有多个历史备份，写错目录名会把 A 备份的 `original_LaunchOptions` 套到 B 现场。
  2. **`reapply --bogus` 当路径解析后回退**：`reapply` 第 997 行 `mp = args[1] if len(args)==2 and args[0]=="--manifest" else (args[0] if len(args)==1 else None)` 把 `--bogus` 当路径传给 `reapply("--bogus")`，`find_manifest` 发现 `Path("--bogus").is_file()` 为 False 后**回退到默认 manifest**，`rc=0` 把沙盒里已还原为原版的 `wintab32.dll` **重新替换成了补丁版**（`installed_patched_wt: true`）。用户本想敲 `--help` 或打错选项，结果被执行了重打补丁。
  3. **指针同时有 `manifest_path` 和 `manifest_dir` 时不跟随**：`latest-manifest.json` 写 `{"manifest_path": "<其他备份>/manifest.json", "manifest_dir": "<其他备份>"}` → 493 行 `if "manifest_path" in data and not (bdir_is_real := data.get("manifest_dir")):` 因 `manifest_dir` 非空而短路不跟进 `manifest_path`，直接把指针小 JSON 当成 manifest 返回 → `status` 报 `wintab32=未知/已被第三方修改, helper=未知/已被第三方修改`（实际 DLL 是原版/补丁版，只是备份信息读错了文件）。当前真实指针只有 `manifest_path` 单键（493 行走 `rp` 分支，实测正常），所以现网单键指针工作正常；一旦未来部署脚本往指针里多写一个 `manifest_dir` 字段就会踩中。
  4. **备份目录搬迁后找不到同级文件**：把整个 `backup-*` 目录 `shutil.move` 到新位置，显式 `--manifest <新位置>/manifest.json` 调用：JSON 里 `manifest_dir` 还是旧绝对路径 → `reapply` `rc=1` 报 `[中止] 补丁备份二进制缺失：<旧路径>/patched-binaries/wintab32.dll`（尽管新目录里明明有 `patched-binaries/`）；`rollback` 里若 helper 当前非原版则打印 `[警告] 备份文件缺失 <旧路径>/...orig` 并跳过（叠加 M2 的 rc=0 误导）。
  5. **manifest 内文件名未限目录内**：`rollback` 第 631 行 `src = bdir / info["file"]` 与 `reapply` 的 `pbdir / fname`（后者 `fname` 是硬编码常量所以安全，前者来自 JSON）。由于 636 行要求 `bsha == info["sha256"]`，只有能同时篡改 manifest 的本地攻击者才能利用 `../` 或绝对路径喂入另一个已知哈希文件写进 `system32`，属纵深防御缺口而非远程漏洞；补齐纯文件名校验成本极低。
- **最小修复（`fix-hsj_tool.patch` 已修并验证）**：
  - `explicit`（或 `HSJ_TOOL_MANIFEST`）指定后若文件不存在直接 `raise SystemExit` 拒绝，绝不回退其他 manifest；`--manifest` 缺值 `SystemExit`。
  - `reapply` 参数解析改为仅接受空参或 `--manifest PATH`，其他一律 `raise SystemExit("reapply 用法：reapply [--manifest PATH]")`。
  - 指针处理改为优先读取 `manifest_path`（存在且为文件时加载之，不再要求 `manifest_dir` 缺席）；`rollback`/`reapply` 统一 `bdir = mp.parent`（manifest 实际所在目录），忽略失效的内嵌 `manifest_dir`。
  - 对 `info["file"]` 校验 `Path(fname).name == fname` 且非 `.`/`..` 空串，否则写前 `SystemExit` 拒绝。
  - 验证：`verify_fix_summary.py` 组 11 与组 13 PASS；`results_b_fixed.json` 中 `r1_rc=1` 且 `r1_lo_changed_to_orig: false`，`reapply --bogus` 返回 `rc=1` 用法提示，搬迁目录 `reapply` 正常找到同级 `patched-binaries`。

### M6【中｜`--force` 作用域过大】想强制回滚第三方 DLL 的 `--force` 会顺手覆盖用户后来改的 `mesa_glthread` 等启动项设置

- **代码行号**：`667`（`if force or cur_v == dep_v:`）、`678`（`if force or cur_wt == dep_wt:`）、`700`（`if force or cur_ov == dep_ov:`）。
- **最小复现命令**：
  ```bash
  PYTHONDONTWRITEBYTECODE=1 python3 repro.py m6-force-scope
  ```
- **实测证据**：
  - 输入 LO 为 `WINEDLLOVERRIDES=mscms=n;wintab32=n,b;winemenubuilder=n FOO=userkeep WINE_SIMULATE_WRITECOPY=1 mesa_glthread=true %command%`（用户后加了 `FOO=userkeep`、`winemenubuilder=n`，并把 `mesa_glthread=false` 改成 `true`）：
  - `rollback --force --only launchoptions` 实测 `after_lo` = `FOO=userkeep WINEDLLOVERRIDES=mscms=n %command%` —— `FOO=userkeep` 和 `winemenubuilder=n` 保住了，但用户改的 `mesa_glthread=true` **没有任何单独提示就被静默改回部署前原值 `false`**（`3-force-scope` 与 `repro_all_original.json` 一致）。不带 `--force` 时（`1a`）工具明明能识别并保留 `mesa_glthread=true`，一加 `--force` 就把来源追踪保护全关了。
- **为什么这是问题**：题面场景「第三方/Proton 更新 DLL 后想加 `--force` 回滚」是用户最常接触 `--force` 的理由。工具对 `--force` 的文案只强调「确认要强制回滚该文件请加 --force」（644 行只提文件），用户跑 `rollback --force` 时会以为只是强制覆盖第三方 DLL，实际上连自己后来调的 `mesa_glthread` / `AllowOverlay` / `wintab32` 也一并回退。
- **处理状态与最小规避/改法**：
  - `fix-hsj_tool.patch` **有意保留** `--force` 既有语义（避免偷偷改变用户显式要求强制回滚的语义），并在 `--force` 下丢失 `%command%` 时强制用 `original_LaunchOptions` 兜底（S2）。
  - **给用户的立即可用规避命令**：只想强制恢复两个 DLL 时运行
    `bash 画世界-一键回滚.sh --only wintab --force`
    这样完全不碰 `LaunchOptions` 和 `AllowOverlay`。
  - **若希望代码层面收窄 `--force`**（可选最小 diff，未并入主补丁以免改变既定语义）：
    ```diff
    --- a/work/main/tools/hsj_tool.py
    +++ b/work/main/tools/hsj_tool.py
    @@ rollback 参数解析与调用处
    -        rollback(mp, only, force)
    +        # 将“强制覆盖第三方文件”与“忽略用户后续配置改动”解耦；保留 --force-all-config 给确需整段回退的人
    +        rollback(mp, only, force, force_config=("--force-config" in args))
    ```
    或在 `rollback` 的 667/678/700 三处把 `if force or cur_v == dep_v:` 改为按 `only == "all"` 与否区分（`only` 仅含 `wintab` 时本来就不进 LO 分支）。建议主代理采用文档提示 `--only wintab --force` 即可。

### M7【中｜与题面严格进程守卫口径不一致】按资源粒度做前置进程检查，11/21 组合在指定进程运行时仍会修改对应资源（默认 `rollback` 3/3 全拒且零改动）

- **代码行号**：`rollback` 前置检查 `616–621`（按 `selected` 涉及的资源项分别决定调用 `require_app_closed(check_wineserver=True)` / `require_app_closed(check_wineserver=False)` / `require_steam_closed()`）；`reapply` `906`（只有 `require_app_closed(check_wineserver=True)`，无 `require_steam_closed()`）；`set_draw_type` `421`（只有 `require_app_closed()`，默认 `check_wineserver=False`，无 Steam 检查）；4 个 VDF `set-*` 最终调 `update_shortcut` 的 `370–371`（只查 `require_steam_closed()`）。
- **最小复现命令**：
  ```bash
  PYTHONDONTWRITEBYTECODE=1 python3 repro.py m7-process-matrix
  # 完整 36 行（21 主命令 + 15 个 --only）及 mtime/全树快照证据：
  cat process_matrix.json
  ```
- **实测结果**：
  - `repro.py m7-process-matrix`（独立复现）与 `process_matrix.json`（主套件）结果完全一致：`main_strict_pass = 10/21`（11 格不满足「非 0 且全树零变化」严格口径）。
  - **默认 `rollback`（题面主命令）表现完全达标**：`steam_running`、`app_running`、`wineserver_running` 三种场景下全部 `rc=1`、`unchanged_all_tree_including_mtime=True`、`unchanged_core_hashes=True`（连 `state/` 目录 mtime 都没变，说明 `require_*` 在任何 `backup_shortcuts`/`ensure_state_dir` 之前执行，因为 `state` 目录已在测试前预建）。未发生「Steam 在跑却已提前换掉一个 DLL」的情况。
  - 3×7 主命令严格判定矩阵（`✓` = `rc!=0` 且全树 sha/mtime 零改动；`✗` = `rc=0` 且改动了文件；括号内为实测改动文件）：

    | 运行中的进程（mock 注入） | `rollback` | `reapply` | `set-draw-type` | `set-glthread` | `set-overlay` | `set-tablet-log` | `set-refresh-client-area` |
    |---|---|---|---|---|---|---|---|
    | Steam（PID 90101） | ✓ | **✗**（两个 DLL 被改写为补丁版） | **✗**（哨兵+`state.json` 改动） | ✓ | ✓ | ✓ | ✓ |
    | `hsjpro.exe`（PID 90102） | ✓ | ✓ | ✓ | **✗**（`shortcuts.vdf` 改动） | **✗**（VDF 改动） | **✗**（VDF 改动） | **✗**（VDF 改动） |
    | prefix `wineserver`（PID 90103） | ✓ | ✓ | **✗**（哨兵+`state.json` 改动） | **✗**（VDF 改动） | **✗**（VDF 改动） | **✗**（VDF 改动） | **✗**（VDF 改动） |
  - 补充 `rollback --only <分项>`（15 格）：同样有 8 格按「其他进程在跑」放行（如 Steam 在跑时 `--only wintab` / `--only draw-type` / `--only ini-api` 执行成功；app 或 wineserver 在跑时 `--only launchoptions` / `--only overlay` 执行成功）——这是 `616–621` 行按 `selected` 精确裁剪进程检查的必然结果，裁剪本身保证 `--only launchoptions` 在 Steam 在跑时一定被拦下（实测 `steam_running` 下 `only_launchoptions` 与 `only_overlay` 均 `rc=1` 零改动）。
  - 真实 `/proc` 验证（非 mock）：自建仅含沙盒 prefix 路径的 dummy `wineserver` 进程时，`reapply` 被真实拦截（`rc=1`），`set-draw-type` 未被 wineserver 拦截（`rc=0` 创建哨兵，`results_b.json` `5-real-proc-wineserver`）。这证明**进程检测函数本身不是摆设**，差异纯粹是「哪些命令检查哪几类进程」的策略选择。
- **客观设计权衡与风险判断**：
  - 工具的按资源模型有其合理性：改 VDF 只需 Steam 退出（防 Steam 退出时把内存旧 VDF 写回覆盖），画世界在不在跑与 VDF 写入不冲突；`reapply` 只原子替换两个 DLL 文件不碰 VDF，Steam 在跑不会覆盖这两个 DLL（但画世界/app 在跑时替换 DLL 有风险，已被 `app_running`/`wineserver` 拦住）；`set-draw-type` 只建删哨兵文件，运行时改哨兵不会写坏 ini/VDF，若画世界只在启动时读取哨兵则下次启动生效（未在画世界二进制中验证读取时机）。
  - 但与题面「**所有进程检查前置到任何文件修改之前……在每种情况下执行 rollback、reapply、各 set-* 写命令，断言返回码非 0 且所有受管文件 sha256/mtime 前后完全没变**」的字面口径不符，因此如实列为中等级发现供主代理决策，不替主代理悄悄放宽标准。
- **修复方案**：
  - **主补丁 `fix-hsj_tool.patch`** 保留按资源粒度模型（默认 `rollback` 3/3 全拒已达标），只修复 M1 中 `set_ini_api` 在半途二次检查 wineserver 导致的部分回滚问题。
  - **可选叠加补丁 `fix-strict-process-guards-optional.patch`**（已生成、已做 `git apply` 链字节一致性验证、已跑完全部回归）在 `fix-hsj_tool.patch` 之上叠加 6 处小改动，使 **21/21 主矩阵严格全部通过**，且套件 A–D 与主补丁版的 `ok` 断言结果 **0 差异**（无回归）：
    - `set_draw_type` 的 `require_app_closed()` 改为 `require_steam_closed()` + `require_app_closed(check_wineserver=True)`；
    - `reapply` 在 `require_app_closed(check_wineserver=True)` 前加 `require_steam_closed()`；
    - `main` 中 4 个 VDF `set-*` 分支在 `load_shortcuts()`/`update_shortcut()` 前加 `require_app_closed(check_wineserver=True)`（只加在 CLI 分支，不影响 `rollback` 内部多步回滚调用 `update_shortcut` 的既有流程）。
    - 代价提示：加上该叠加补丁后，即使用户 Steam 开着但想跑 `reapply` 重打两个 DLL 也会被拒（更保守更安全，符合 fail-closed 偏好）。若只想默认命令严格而允许 `rollback --only` 按资源粒度执行，本叠加补丁正好就是这个行为（`--only` 保留资源粒度：21/21 主命令全过，8 个非对应资源的 `--only` 仍可单独执行；若要连 `--only` 也全部拦截任何进程，只需在 `rollback` 616–621 处改为无条件执行三项 `require_*`）。

### M8【中｜部署/打包交付路径陷阱】`.sh` 正确引用同目录 `hsj_tool.py`，但 `outputs/` 必须 4 文件同拷；单独跑仓库内脚本且无指针时默认 `BACKUP_ROOT` 找不到 `R/outputs/backup-*`

- **代码/脚本位置**：3 个 `.sh` 全文（`画世界-状态与切换.sh:5–10`、`画世界-一键回滚.sh:10–15`、`画世界-收集诊断信息.sh:5–6`）、`hsj_tool.py:33`（`BACKUP_ROOT = Path(os.environ.get("HSJ_TOOL_BACKUP_ROOT", str(Path(__file__).resolve().parent)))`）、`487`（`BACKUP_ROOT.glob("backup-*")`）。
- **最小复现命令**：
  ```bash
  PYTHONDONTWRITEBYTECODE=1 python3 repro.py m8-sh-outputs
  ```
- **实测证据**：
  1. **`.sh` 本身写得正确（静态+动态均验证）**：
     - 三个脚本 `bash -n` 全部 `rc=0`；都有 `set -euo pipefail`；`DIR` 取脚本自身所在目录并 `cd`+`pwd` 解析真实路径，调用写的是 `python3 "$DIR/hsj_tool.py"`（**不是写死 `work/main/tools`**），参数用 `"$@"` 原样透传（路径含空格/中文均实测正常）。
     - 无 `read` 二次确认，不会管道挂起；无数组展开（不存在 `set -u` 下 `"${arr[@]}"` 空数组报错问题）；回滚 `--force`、`--only` 透传实测正常；`--yes` 透传后工具报 `未知参数 --yes`（`rc=1`），因无确认交互所以不需要 `--yes`（如想兼容外部自动化脚本可加 `--yes` 无害忽略别名，非必须）。
  2. **只拷 3 个 `.sh` 到 `outputs/`（漏拷 `hsj_tool.py`）→ 全部失败，但安全失败不改文件**：用系统真实 `python3`（绕过测试桩）在沙盒模拟只拷 `.sh` 的 `outputs/` 目录：
     - `bash .../outputs/画世界-状态与切换.sh` → **`rc=2`**，stderr `python3: can't open file '.../outputs/hsj_tool.py': [Errno 2] No such file or directory`；
     - `bash .../outputs/画世界-一键回滚.sh` → **`rc=2`**，同样找不到 `hsj_tool.py`；
     - `shortcuts.vdf` sha256 前后完全未变（`vdf_unchanged: true`）。
  3. **把 `hsj_tool.py` 与 3 个 `.sh` 一起放进 `outputs/` → 默认 `BACKUP_ROOT` 与 manifest 查找均正确**：在沙盒创建含中文空格的 `模拟 outputs 目录/`，放入 4 个文件与同级的 `backup-20261223-153226/`（清掉 `HSJ_TOOL_MANIFEST` 与指针、不设 `HSJ_TOOL_BACKUP_ROOT`）：
     - `status` `rc=0`，输出 `补丁识别（依据 .../模拟 outputs 目录/backup-20261223-153226/manifest.json）: wintab32=补丁版, helper=补丁版`（`finds_sibling_backup_root: true`）。所以拷到 `outputs/` 后 `BACKUP_ROOT` **完全能找到 `outputs/backup-*/manifest.json`**。
  4. **当前真实 `R/outputs/` 尚未放置这 4 个文件**：18:16 与 18:37 只读检查，`R/outputs/` 下仅有 `backup-20261223-153226/`（权限 `0700`）与 `审计附录/` 两个目录，**既没有 `.sh` 也没有 `hsj_tool.py`**。也就是说现在直接运行 `bash R/outputs/画世界-一键回滚.sh` 会报文件不存在；主代理交付前必须把这 4 个文件一起拷入 `outputs/`。
  5. **在仓库 `work/main/tools/` 下直接跑且无指针时 `BACKUP_ROOT` 指向工具目录**：`BACKUP_ROOT` 默认是 `__file__` 所在目录（`work/main/tools`），那里没有 `backup-*` 子目录（真正的备份在 `R/outputs/backup-*`）。沙盒模拟无指针、`HSJ_TOOL_BACKUP_ROOT` 未设时从 `work/main/tools` 跑包装脚本：`status` 输出 `补丁识别: 未找到 manifest（可能未通过本工具部署）。`；若执行 `rollback`/`reapply` 则 `find_manifest` `SystemExit` 拒绝（不会拿错文件，但命令不可用）。真实现场因为存在 `~/.local/share/huashijie-pro-tools/latest-manifest.json` 指针（`find_manifest` 第 486 行优先于 `BACKUP_ROOT` 查找）所以现网正常；换机只拷脚本而忘拷隐藏状态目录时就会遇到。
- **最小修复/交付建议**（不需要改 `.sh` 代码，主代理交付时执行即可）：
  - **发布打包**：把 `hsj_tool.py` 和 3 个 `.sh` **4 个文件原样一起放进 `R/outputs/`**（若把 4 个文件同时拷进每个交付子目录也可以，因为 `hsj_tool.py` 的 `BACKUP_ROOT` 按 `__file__` 自己所在目录算，与 `.sh` 同目录即可自洽）。建议顺手 `chmod 755` 或文档注明 `bash outputs/画世界-一键回滚.sh` 运行。
  - **可选代码加固**（若希望从任意位置运行都能找到仓库 `outputs/` 备份而不依赖指针，可在 `find_manifest` 的 `candidates` 里加一条开发仓库路径候选，但对外分发包不应依赖 `work/main` 结构，优先推荐上面的「同目录 4 文件 + 指针」方案）。

---

## 5. 低级问题（5 项）

### L1【低】`status` 与 `update_shortcut` 原样打印 `LaunchOptions`；`status` 不标注 DLL 符号链接

- **代码行号**：`572`（`print(f"LaunchOptions: {lo!r}")`）、`402`（`print(f"  新 LaunchOptions = {verify.t['LaunchOptions'][1]!r}")`）、`579–583`（`status` 打印 DLL `p.stat().st_size` 与 sha，未提示 `p.is_symlink()`）。
- **最小复现命令**：
  ```bash
  PYTHONDONTWRITEBYTECODE=1 python3 repro.py l1-status-lo-print
  ```
- **实测证据**（`repro_all_original.json` `l1-status-lo-print`、`results_a.json` `status-sandbox`）：
  - 沙盒 `LaunchOptions` 设为含合成标记的 `user=LOUSER_CANARY_1234567890 mesa_glthread=false %command%`：`status` `rc=0`，`lo_user_canary_printed_verbatim: true`（`user=...` 在终端明文回显）。同一沙盒 `hsjpro.ini` 内的 `user=INIUSER_CANARY_...` 则 `ini_user_canary_printed: false`（ini 的 token 没被打印）。
  - 当前真实 `LaunchOptions` 是 `WINEDLLOVERRIDES=mscms=n;wintab32=n,b WINE_SIMULATE_WRITECOPY=1 mesa_glthread=false %command%`（已只读确认不含 `user`/`token`/`password`），所以现网 `status` 不会泄露 token。若用户自行在 LO 里加带 token 的环境变量，`status` 或 `diag`（`02` 文件，见 S1）会带出来。
  - `status` 对 DLL 若为符号链接会跟随链接哈希并当普通文件显示，不提示链接属性（不影响 `status` 只读性，仅信息不完整）。
- **修复状态**：`fix-hsj_tool.patch` 已把 572 行与 402 行两处 LO 回显都改为先经 `redact_bytes` 脱敏（`results_a_fixed.json` `status-sandbox` 全部检查通过）。DLL 符号链接标注小注未加（低优先级，补丁后 `rollback`/`reapply` 行为本身已确认安全）。

### L2【低】CLI 参数校验不严格：`--only` 拼错静默 `rc=0`、选项缺值抛 `IndexError`

- **代码行号**：`610`（`selected = set(only.split(","))` 无白名单核对）、`986`（`mp = args[i + 1]` 无 `i+1 < len(args)` 判断）、`988`（`--only` 同样缺值风险）、`997`（`reapply` 裸位置参数）。
- **最小复现命令**：
  ```bash
  PYTHONDONTWRITEBYTECODE=1 python3 repro.py l2-cli-validation
  ```
- **实测证据**（`repro_all_original.json` `l2-cli-validation`、`results_a.json` `2-cli-args`）：
  - `rollback --only typo-item`：`rc=0`，打印 `本次回滚项目：['typo-item']` 后直接走到 `[回滚流程结束]`——用户以为自己执行了某项回滚，实际什么都没做还返回成功。
  - `rollback --only wintab,typo-item`：同样 `rc=0`，只执行 `wintab` 并忽略拼错的 `typo-item`。
  - `rollback --manifest`（不给路径）：`rc=1`，stderr 末行 `IndexError: list index out of range`（裸 traceback，而非友好用法提示）。
  - （`reapply` 单裸参数 `rc=0` 回退打补丁的严重后果已在 M5 记录，不重复计数。）
- **修复状态（`fix-hsj_tool.patch` 已修）**：新增 `ALLOWED_ROLLBACK_ITEMS = {"wintab", "launchoptions", "overlay", "draw-type", "ini-api"}` 白名单，未知项或空集在写前 `raise SystemExit("[拒绝执行] --only 含未知回滚项目...")`（`rc=1`）；`--manifest`/`--only` 缺值均给清晰 `SystemExit` 提示；`reapply` 严格校验参数。`verify_fix_summary.py` 组 11 PASS。

### L3【低】`diag` 把 5 个 DLL 自身的 sha256 全部误脱敏导致哈希核对失效；`04` 收集日志跟随符号链接

- **代码行号**：`755`（64+ 位 hex 正则）、`839`（拼 DLL sha256 行）、`851`（对 `03` 整段调 `redact_bytes` 把刚算的哈希又抹掉）、`853–856`（`LOG_DIR.glob("hsjpro_*.log")` 用 `p.stat().st_mtime` 排序且不过滤 `is_symlink()`，`tail_bytes` 用 `open()` 跟随链接）。
- **最小复现命令**：
  ```bash
  PYTHONDONTWRITEBYTECODE=1 python3 repro.py l3-diag-hash-self-redact
  ```
- **实测证据**（`repro_all_original.json` `l3-diag-hash-self-redact`、`results_c.json` `7-diag-redaction`）：
  - 沙盒造齐 5 个 DLL 文件后跑 `diag`：解压 `03-dll-and-registry-hashes.txt` 看到 5 行全是 `wintab32.dll: exists=True sha256=<LONG_HEX_REDACTED>`、`XWinTabHelper.dll.so: ... sha256=<LONG_HEX_REDACTED>` 等（`placeholder_count_in_03: 5`，`wintab_real_sha_in_03: false`）。诊断包本来是用来核对「现场 DLL 是不是补丁版」的，哈希被遮后运维只能靠包外 `status`，自相矛盾。而普通颜色值/短数字没有被误伤。
  - 在 `log/` 内放符号链接 `hsjpro_20261223.log -> <沙盒 log 目录外的 outside_target.log>`：`04-app-log-0-hsjpro_20261223.log.tail.txt` 被创建，且 `symlink_outside_target_content_packed: true`（目录外目标文件的内容被读进了诊断包）。体积仍被 `tail_bytes` 限制在 1.5MB 以内（不会撑爆磁盘），但如果有人把日志目录里放了指向其他含敏感信息文件的软链，会扩大收集范围。
- **修复状态（`fix-hsj_tool.patch` 已修主要两项）**：
  - `03` 改为：DLL sha256 行直接拼接不再过 hex 脱敏；`user.reg` 的 `DllOverrides` 节选用 `redact_bytes` 单独脱敏后再并入。验证：`verify_fix_summary.py` 组 14 确认 `wsha_in=True`（真实 DLL sha256 保留在 03 中）。
  - `04` 过滤条件加上 `p.is_file() and not p.is_symlink()`，符号链接日志不再被打包（`fixed` 套件 `7-diag-redaction` 的 `symlink_log_target_outside_logdir_not_included` 通过）。
  - 残余小注：`06-XWinTabLog.txt` 与 `07` 的 `STEAM_CONSOLE_LOG` 是固定绝对路径，补丁版仍未额外检查 `is_symlink()`（正常环境不会是符号链接；如需极致严谨可把 `XWINTAB_LOG.exists()` 改为 `XWINTAB_LOG.is_file() and not XWINTAB_LOG.is_symlink()`）。

### L4【低】同一秒内连续运行两次 `diag` 会静默覆盖前一个诊断包

- **代码行号**：`66–67`（`now_stamp()` 精度到秒 `%Y%m%d-%H%M%S`）、`788–791`（`out_path = dest_dir / f"huashijie-proton-diag-{ts}.tar.gz"` 直接覆盖）、`892`（`tarfile.open(out_path, "w:gz")` 写模式截断同名文件）。
- **最小复现命令**：
  ```bash
  PYTHONDONTWRITEBYTECODE=1 python3 repro.py l4-diag-same-second-overwrite
  ```
- **实测证据**（`results_c.json` `7-diag-same-second-name`、`repro_all_original.json`）：
  - 连续两次调用（第一次日志内容标记 `first version`，第二次改为 `second version`）：`archive_count_on_disk: 1`，`same_path_returned: true`，`first_archive_content_silently_overwritten: true`——第一个诊断包被无声覆盖。若第一次运行后用户正准备把压缩包发给客服，脚本紧接着跑第二次就会换掉磁盘上那份文件（虽然内容是同机新数据，但若第一次打包时包含了某些现场特定状态就会被覆盖丢失）。
- **修复状态（`fix-hsj_tool.patch` 已修）**：生成 `out_path` 后加 `while out_path.exists():` 循环，自动追加 `-1`、`-2` 递增后缀，绝不覆盖已有归档。验证：`verify_fix_summary.py` 组 15 PASS（同秒产生两个不同归档文件）。

### L5【低】拒绝符号链接的提示文案语义写反；`steam_running` 子串匹配理论误拒面（fail-closed 方向）

- **代码行号**：`431–432`（`if p.is_symlink() or not p.is_file(): raise SystemExit(f"[拒绝删除] {p} 不是普通文件或符号链接...")`）、`84–105`（`steam_running` 进程名/cmdline 匹配逻辑）。
- **实测/核查证据**：
  - 文案：当哨兵路径是**符号链接**时（`p.is_symlink()` 为 True），打印的报错却是「不是普通文件**或符号链接**」——字面上变成「它既不是普通文件、也不是符号链接」，实际它恰恰是符号链接。行为本身完全正确（拒绝删除且不动外部目标，`6-set-draw-type` 的 `symlink_not_followed_or_deleted_target: true`），只是提示语会让用户困惑。
  - `steam_running`：静态阅读 84–105 行，进程检查基于 `/proc` 下的名称/命令行字符串匹配，理论上若用户终端里跑了命令行含 `steam` 字样的无关脚本可能造成误拒。由于这是 **fail-closed**（宁可拒绝修改也不冒 Steam 覆盖 VDF 的风险），方向安全。为避免在真实 `/proc` 全局制造名为 `steam` 的干扰进程影响并行代理，未做活进程注入实测，仅作静态备注。
- **修复状态**：文案已在 `fix-hsj_tool.patch` 改为 `[拒绝删除] {p} 不是普通文件（或为符号链接），保留不动，请手动检查。`（`fixed` 第 453 行，实测确认）。

---

## 6. 修复补丁说明、应用方式与验证结果

为遵守「绝不直接改原脚本」红线，所有修复都以标准 unified diff 补丁文件交付在 `R/work/agent-tool-audit/` 下，**我们从未把它们应用到 `R/work/main/tools/` 原文件**（原文件 sha256/mtime 与审计开始时完全一致，见报告头部）。

### 6.1 补丁文件清单

| 补丁文件 | 大小 / sha256 | 作用与前提 |
|---|---|---|
| `work/agent-tool-audit/fix-hsj_tool.patch` | 41,982 B / sha256 `7ab8bc24b570162681ab44e9efb1e780a97fab6f1b71a1442163a90201093eb6` | **主修复补丁**。基于原版 `work/main/tools/hsj_tool.py`（`a/work/main/tools/hsj_tool.py` → `b/...`），修复 S1、S2、M1、M2、M3、M4、M5、L1（LO 回显脱敏部分）、L2、L3、L4、L5（文案）。**保留** `--force` 全局语义（M6）与按资源粒度的进程检查（M7）。 |
| `work/agent-tool-audit/fix-strict-process-guards-optional.patch` | 2,388 B / sha256 `7a47ac085fc8e49b7da72c54e0ab0b599d1deec5117449c24b32e60e1da4dbf2` | **可选叠加补丁（需先应用主补丁）**。收紧 `reapply`、`set-draw-type` 与 4 个 VDF `set-*` 的进程守卫，使 M7 的 21 行严格矩阵 21/21 全过（见 M7 取舍说明）。 |

**应用方法（供主代理/用户在决定采用时执行；本审计不执行）**：

```bash
cd /home/<user>/Documents/Codex/2026-12-23/x20-steam-proton-huashijie-pro-gg

# 仅应用主修复补丁：
git apply --check work/agent-tool-audit/fix-hsj_tool.patch
git apply work/agent-tool-audit/fix-hsj_tool.patch

# 或者：主补丁 + 严格进程守卫叠加补丁（依次执行）：
git apply --check work/agent-tool-audit/fix-strict-process-guards-optional.patch   # 需先 apply 主补丁后再 --check
git apply work/agent-tool-audit/fix-strict-process-guards-optional.patch

# 应用后确认语法（内存编译，不写 __pycache__）与 .sh 语法：
PYTHONDONTWRITEBYTECODE=1 python3 -c "compile(open('work/main/tools/hsj_tool.py','rb').read(), 'hsj_tool.py', 'exec'); print('python syntax OK')"
for f in work/main/tools/*.sh; do bash -n "$f"; done
```

3 个 `.sh` 本身无需修改（但发布到 `outputs/` 时必须与 `hsj_tool.py` 一起拷贝，见 M8）。

### 6.2 补丁实测验证证据（不是只写了 diff 没测）

1. **补丁可干净应用且字节一致**：
   - 在独立临时目录 `tempfile.TemporaryDirectory` 复制原版 `work/main/tools/hsj_tool.py`，执行 `git apply fix-hsj_tool.patch`，结果与 `work/agent-tool-audit/fixed/hsj_tool.py` **逐字节相同**。
   - 继续执行 `git apply --check fix-strict-process-guards-optional.patch` 与 `git apply`，结果与 `work/agent-tool-audit/fixed-strict/hsj_tool.py` **逐字节相同**。临时目录已自动清理。
2. **专项回归脚本 `verify_fix_summary.py`**（15 个回归组，`fix-verification.json` 记录 `pass: true` **15/15 全过**）：
   - 覆盖：字段级合并保留 `FOO`/`winemenubuilder`/`mesa=true` 与非目标快捷方式；包装器不插 env 到 `gamemoderun` 后且引号双空格不变；缺 `%command%` 干净拒绝且零改动；缺 ini / 坏第 2 个 `.orig` / `null original_LaunchOptions` / 缺 VDF 字段全部写前拒绝零改动；第三方跳过与缺 live DLL 报 `[部分回滚]` 且 `rc!=0` 无 TypeError；符号链接 + `reapply` 不写穿且缺 `deployed_sha256` 写前拒绝；INI `api=0` 拒绝、BOM/空格/缺节正确处理、`user=` sha 不变、备份 `0600`/`0700`、lone CR 保留；VDF 缺字段 `set-*` 干净添加；指针双键/搬迁目录/`--manifest` 不存在/`reapply --bogus` 行为正确；哨兵 `preexisting_sentinels` 与越界预检；`diag` 14 类秘密零泄露且保留 DLL sha256、`drafts` 排除；同秒诊断包不覆盖。
3. **全套 A–D 测试套件与 `repro.py --all` 在补丁版上复跑**：
   - `results_a_fixed.json`～`results_d_fixed.json`、`results_*_strict.json` 及 `repro_all_fixed_strict.json`：全部测试**无一条 harness 异常（0 Traceback）**，所有沙盒均已清理。
   - 在旧断言脚本里仍显示为 `False` 的个别 check 均已逐条核实为「断言本身按旧错误行为编写」，而非修复引入的缺陷：
     - `1c-cmd_deleted`：旧断言要求 `rc0=True` 同时 `%command%` 保留，但输入本来就没有 `%command%`；补丁版改为**拒绝修改（`rc=1`）且零文件改动**，输入原样未动所以 `wintab32` 仍在未改的原串里，属于预期安全拒绝。
     - `1c-cmd_moved_front_env_after`：输入把 `WINEDLLOVERRIDES=...wintab32...` 放在 `%command%` **之后**（属于游戏命令行参数而非 env），补丁版正确地把 `%command%` 后 token 视为游戏参数保留、只回滚 `AllowOverlay`，不再错误地新造第二个 `WINEDLLOVERRIDES`（原版会造出 2 个）；旧断言在整个字符串里搜 `wintab32` 所以判 False。
     - `5-toctou-late-wineserver`：补丁版在 `rollback` 开头一次性做进程预检（`require_app_closed`），后续 `set_ini_api(..., prechecked=True)` 不在半途再抛进程异常，因此该 mock 序列下三组回滚一致完成并返回 `rc=0`（`all_or_nothing_no_partial_rollback=True`，不再半途回滚），旧 check 期待 stderr 里有「wineserver 仍在运行」所以为 False。
     - `6-lone-cr-user-adjacent`：补丁版正确识别 `\r` 行尾，正常把 `api=0` 改为 `api=1` 且保持 `user=` 行字节不变（`rc=0`，`file_unchanged=False` 是因为目标行 `api` 本来就应该改，不是损坏），旧 check 把「文件完全未变」当通过条件。
     - `3-force-scope`：确认 `--force` 仍覆盖用户 `mesa_glthread=true`（M6 有意保留项）。
     - `5-matrix-strict`：确认主补丁保留按资源粒度进程模型（M7），叠加 `fix-strict-process-guards-optional.patch` 后变为 **21/21 True**（`process_matrix_strict.json`），且严格版相对主补丁版在套件 A–D 中的 `ok` 结果差异列表为 **`[]`（零回归）**。
4. **一键复现验证补丁效果**（无需应用到仓库原文件）：
   ```bash
   cd /home/<user>/Documents/Codex/2026-12-23/x20-steam-proton-huashijie-pro-gg/work/agent-tool-audit
   # 直接对审计目录里已生成并验证过字节一致性的修复副本跑（只写临时沙盒并自动清理）：
   PYTHONDONTWRITEBYTECODE=1 python3 repro.py --tool fixed/hsj_tool.py --all
   PYTHONDONTWRITEBYTECODE=1 python3 repro.py --tool fixed-strict/hsj_tool.py m7-process-matrix
   ```

### 6.3 打满两个补丁后仍存在的低优先级残余项（如实列出，不夸大覆盖率）

1. **`set-tablet-log off` 不清理 `%command%` 之后的 `XWINTAB_LOG=1`**：补丁版 `set_env_token` 把 `%command%` 后 token 当游戏参数保护，因此若用户手动写了 `%command% XWINTAB_LOG=1`，`set-tablet-log off` 仍返回 `rc=0` 打印 `[无需修改] LaunchOptions 已是目标值。`；不过补丁版 `status` 的 `get_env_value` 也已在 `%command%` 处停下，会如实报 `XWINTAB_LOG 自检日志开关: None`（不再出现原版 `status` 报 `'1'` 而 `off` 说已是目标值的矛盾）。若希望清理可提示用户手动删 `%command%` 后该 token。
2. **`--force` 全局语义（M6）与 `rollback --only` 按资源进程粒度（M7 附加矩阵）**：前者保留既定语义（规避：DLL 强刷用 `rollback --only wintab --force`）；后者若希望连 `--only` 也全局拦截任意进程，可在 `rollback` 预检处无条件执行三项 `require_*`（当前 `fix-strict-process-guards-optional.patch` 让 21 个主命令全严格，`--only` 保持资源粒度）。
3. **`diag` 对 `06-XWINTAB_LOG`/`07-STEAM_CONSOLE_LOG` 未加 `is_symlink()` 排除**：正常环境这两个是固定常规文件（实测真实 `XWinTabLog.txt` 是普通文件，非符号链接），仅理论边界。
4. **`status` 未单独显示 DLL 是否符号链接**：`status` 只读哈希识别依然准确，补丁写入也都通过 `os.replace` 替换链接本身，不影响数据安全。
5. **M8 是交付打包动作而非代码补丁能解决的事**：即使补丁打得再全，若往 `R/outputs/` 只拷 3 个 `.sh` 不拷 `hsj_tool.py`，`outputs/*.sh` 依然会因找不到同目录 Python 文件而 `rc=2` 退出。务必 4 个文件一起拷。

---

## 7. 证据文件索引与给主代理的最终行动清单

### 7.1 审计目录内关键产物（均在 `R/work/agent-tool-audit/`）

- 报告与补丁：
  - `REPORT.md`（本报告）
  - `fix-hsj_tool.patch`（主修复补丁，sha256 `7ab8bc24...`）
  - `fix-strict-process-guards-optional.patch`（可选严格进程守卫叠加补丁，sha256 `7a47ac08...`）
  - `fixed/hsj_tool.py`（主补丁应用后的完整文件，与 `git apply` 结果字节一致）
  - `fixed-strict/hsj_tool.py`（主补丁+叠加补丁应用后的完整文件，与 `git apply` 链结果字节一致）
  - `make_fix_patch.py`、`make_optional_strict_patch.py`（可复现生成上述补丁与副本的脚本）
- 一键复现与独立测试套件：
  - `repro.py`（支持 `--list`、`--all`、`--tool PATH`、单个或多个键；所有秘密只比对 sha256/长度/布尔值，绝不打印内容；每次运行自动清理沙盒）
  - `repro_all_original.json` / `repro_all_original.log`（原版 `--all` 全量复现结果，0 harness 异常）
  - `repro_all_fixed_strict.json`（修复严格版 `--all` 对照结果，0 harness 异常）
  - `suite_a.py` / `suite_b.py` / `suite_c.py` / `suite_d_extra.py` → `results_a.json` / `results_b.json` / `results_c.json` / `results_d.json`（原版 37+18+8+4 条结构化记录）
  - `process_matrix.json`（原版 36 行进程守卫矩阵）、`process_matrix_fixed.json`（主补丁版）、`process_matrix_strict.json`（严格叠加补丁版，主 21 行全过）
  - `verify_fix_summary.py` → `fix-verification.json`（15/15 修复回归组通过）
  - `audit_lib.py`、`proc_mock_runner.py`、`pystub_runner.py`（测试基础设施；每个用例独立临时目录 + `shutil.rmtree`）
- 真实环境只读证据（不含任何 token 明文）：
  - `real-baseline-sha256.json`（18:04 初始 25 文件 + 4 目标基线）
  - `real-status-check.json`、`real-final-verify.json`（18:04–18:17 `status` 前后 0 变化证明）
  - `real-status-current-verify.json`（18:32:12 当前最新部署 28 路径前后夹逼 0 差异证明）
  - `real-final-verify-2.json`（18:31 外部并行代理 18:20/18:24 改动归属比对记录）
  - `real-log-redaction-audit.json`、`real-log-whole-user-counts.json`（真实最新 3 日志与 `XWinTabLog.txt` 的计数/长度扫描，证明现网日志目前无真 token 落入脱敏漏网区）

### 7.2 主代理合并/交付前建议动作（按优先级）

1. **决定是否采用补丁**：若追求「不丢配置、不洗补丁、不泄露 token」稳妥上线，强烈建议应用 `fix-hsj_tool.patch`（修掉 S1 脱敏泄露、S2 坏启动合并、M1 半途回滚、M2 误导 rc=0、M3 INI/备份权限、`user=` 保护去 `assert` 化等核心问题）。若产品期望「Steam 或画世界开着时任何写命令一律拒绝」，再叠加 `fix-strict-process-guards-optional.patch`。
2. **若选择不改代码也要知道的底线**：未打补丁的原版工具在当前现场至少存在：
   - `diag` 在日志含 `user="..."` / JWT / `Authorization` 或 `LaunchOptions` 含敏感变量时会**原样打出 token** 且提示「不含账号 token」（虽然当前这份现场最新日志恰好都是空 `user=`，暂不会直接泄现网 token）；
   - 用户在 `LaunchOptions` 用 `gamemoderun` 等包装器、引号内多空格，或手动删过 `%command%` 时，`rollback`/`set-*` 会**写坏启动项**且报 `rc=0`；
   - `rollback` 在部分文件异常时会**半途回滚**返回非 0；第三方 DLL 跳过或备份缺失时**返回 `rc=0` 假成功**。
3. **交付到 `outputs/` 时务必打包 4 个文件**：`hsj_tool.py` + `画世界-状态与切换.sh` + `画世界-一键回滚.sh` + `画世界-收集诊断信息.sh` 放在同一目录（`outputs/` 下已有 `backup-20261223-153226/`，4 文件拷进去后默认 `BACKUP_ROOT` 与真实 `latest-manifest.json` 指针都能直接工作，已实测）。当前 `outputs/` 还没拷这 4 个文件。
4. **回滚第三方补丁 DLL 时提醒用户用分项强刷**：`bash 画世界-一键回滚.sh --only wintab --force`，避免全局 `--force` 把用户后改的 `mesa_glthread=true` 一起洗掉（M6）。
