# 机器可读证据与原始日志摘录（`docs/2026-12-23/evidence/`）

本目录收录 2026-12-23 修复与审计过程中最关键、可机器复核的结构化结果 JSON 与原始日志原文行，用来支撑报告中以行内代码 `` `work/...` `` 标注的中间存档结论。

## 脱敏说明

- JSON 内所有字符串递归替换：`/home/yangtim` → `<HOME>`，剩余 `yangtim` → `<user>`。因此 JSON 里形如 `<HOME>/.../work/...` 或 `<HOME>/.local/...` 的路径是作者机器采样当时的记录文本，不是公开仓路径。
- 所有 JSON 中记录的生产文件 SHA256、测试返回值、计数器、布尔结论、`unified_diff` 与原始日志行文本**均未改动**（除路径中的用户名脱敏外）。
- 已对全部文件做生产真实 `user=` token、JWT 模式与账号 SteamID 扫描（0 命中）。

## JSON 对照表

| 文件 | 原 `work/` 路径（作者本机行内路径，仅溯源） | 内容 |
| --- | --- | --- |
| [`probe_lo_and_reg_results.json`](probe_lo_and_reg_results.json) | `work/main/lo_mscms_fix/probe_lo_and_reg_results.json` | Wine 探针 T1/T2/T3 对照（坏 LO 无注册表 mscms、坏 LO + 注册表 mscms=native、带引号 LO） |
| [`e2e_bad_lo_result.json`](e2e_bad_lo_result.json) | `work/main/lo_mscms_fix/e2e_bad_lo_result.json` | 真实 hsjpro.exe + 线上原坏 LO 经 /bin/sh -c 的 57 秒端到端测试记录 |
| [`prod_user_reg_mscms_update.json`](prod_user_reg_mscms_update.json) | `work/main/lo_mscms_fix/prod_user_reg_mscms_update.json` | 生产 user.reg 离线单行插入 mscms=native 的前后 sha、备份路径与 unified diff（仅 1 行） |
| [`final_tool_regression_summary.json`](final_tool_regression_summary.json) | `work/main/lo_mscms_fix/final_tool_regression_summary.json` | hsj_tool.py 新版 5689bd40… 的 15/15 权威回归、sh -c 子进程环境与 LO 格式汇总 |
| [`fix-verification-new.json`](fix-verification-new.json) | `work/main/lo_mscms_fix/fix-verification-new.json` | 15 项权威回归逐条明细结果 |
| [`suite_differential_vs_399e0953.json`](suite_differential_vs_399e0953.json) | `work/main/lo_mscms_fix/suite_differential_vs_399e0953.json` | 新版工具相对旧版 399e0953… 的 A/B/C/D 测试套件差集对比 |
| [`vdf_non_target_check.json`](vdf_non_target_check.json) | `work/main/lo_mscms_fix/vdf_non_target_check.json` | shortcuts.vdf 非目标快捷方式与目标字段变化核对（Steam 重写 LastPlayTime 说明） |
| [`final_delivery_verification.json`](final_delivery_verification.json) | `work/public_repo_prep/final_delivery_verification_pre_live_27of27.json` | 20:44 本地交付前 27 项文档/链接/sha/只读 status 总核验历史快照（all_pass=true，固定存档不随会话覆盖） |
| [`post_live_session_delivery_verification.json`](post_live_session_delivery_verification.json) | `work/public_repo_prep/post_live_session_delivery_verification.json` | 21:59 用户正常退出后的同一核验脚本复跑结果（26/27：唯一差异为 Wine 自身刷新 user.reg 的 Fonts #time= 时间戳，mscms=native 仍在，26 项含全部安全/链接/sha/只读项全过） |
| [`mscms_20261221_patch_ab_probe.json`](mscms_20261221_patch_ab_probe.json) | `work/public_repo_prep/mscms_20261221_patch_ab_probe.json` | mscms 20261221 补丁首次 A/B 隔离探针记录（原型脚本输出，键名含版本与哈希前缀） |
| [`verify_mscms_ab_probe_20261221_result.json`](verify_mscms_ab_probe_20261221_result.json) | `work/public_repo_prep/verify_mscms_ab_probe_generalized_run.json` | 公开仓正式脚本 scripts/verify_mscms_ab_probe.py 在 Proton 20261221 上的实跑输出（--display :98 --work-dir /dev/shm/hsj_mscms_ab_probe） |
| [`live_steam_acceptance_20261223.json`](live_steam_acceptance_20261223.json) | `work/public_repo_prep/live_steam_acceptance_20261223.json`（由生产 `/proc` 白名单变量、映射 DLL sha 与应用日志行号直接只读采集） | **真实 Steam UI 点击启动与实笔验收快照（含退出与 `user.reg` 持久化复核）**：21:08:32 带原坏 LO 启动、运行约 51 分钟后正常关闭（`exit code 0` / `exitEngine true`）、活体 env 证实 `wintab32=n,b` 截断与 `WINEDLLOVERRIDES` 丢项、maps 证实 `mscms.dll`/`wintab32.dll`/helper 全为补丁 sha、16 次画布 `stylus press`、0 `no pressure data`、0 Fatal，wineserver 退出回写后 `user.reg` 双 `native` 仍在 |

## 原始日志摘录

- [`log-excerpts-2026-12-23.txt`](log-excerpts-2026-12-23.txt)：按文件与行号摘录 10 条关键原文，覆盖：
  1. `content_log.txt`：Proton `20261221`（BuildID `27566432`）在 20:11:22–20:11:45 自动更新提交的过程；
  2. `console_log.txt` L39207 与 L39965 对照：12-11 正常 LO（`WINEDLLOVERRIDES=mscms=n WINE_SIMULATE_WRITECOPY=1`）经 `/bin/sh -c` 执行 vs 20:12 故障 LO（`WINEDLLOVERRIDES=mscms=n;wintab32=n,b`）经 `/bin/sh -c` 执行；
  3. `console-linux.txt` L50993/L51002/L51087：`mesa_glthread` 生效但 `mscms.dll.WcsCreateIccProfile` 两次在同一调用地址 `00006FFFFFBFD927` abort；
  4. `hsjpro_20261223.log` L471：`[Fatal] Cannot create window: no screens available`。

## `mscms` A/B 验证复现

公开仓收录了可直接运行的隔离验证脚本 [scripts/verify_mscms_ab_probe.py](../../../scripts/verify_mscms_ab_probe.py)（与 [patch_mscms_proton.py](../../../scripts/patch_mscms_proton.py) 联动）。它会在 `/dev/shm` 下新建一次性测试 prefix 并启动独立 Xvfb（默认 `:98`，强制要求显示号 ≥ 10 以防误连真实桌面 `:0`/`:1`），对比未打补丁 builtin 与本地生成补丁的表现，结束后自动清理测试进程、wineserver、Xvfb 与临时目录，不修改共享 Proton runner。

```sh
# 在仓库根目录运行；需要先安装 python3、Xvfb、xdpyinfo、x86_64-w64-mingw32-gcc
mkdir -p local-state
python3 -B scripts/verify_mscms_ab_probe.py --display :98 --work-dir /dev/shm/hsj_mscms_ab_probe --out local-state/ab-check.json
```

运行完成后读取 `local-state/ab-check.json`，`all_pass` 应为 `true`。`verify_mscms_ab_probe_20261221_result.json` 就是用上述命令在作者机器 `Proton experimental-11.0-20261221-x86_64` 上实际跑出 `all_pass: true` 的原始输出。
