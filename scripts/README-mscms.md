# `mscms` 本地补丁脚本说明（`WcsCreateIccProfile` NULL 回退）

本目录有两个 `mscms` 补丁脚本，**都不要求也不允许分发 Wine/Proton 的 `mscms.dll` 二进制**。

## 两个脚本的区别

| 脚本 | 支持的 Proton 原版 | 模式 | 说明 |
| --- | --- | --- | --- |
| [`patch_mscms.py`](patch_mscms.py) | 仅 `experimental-11.0-20261014-x86_64`（原版 sha `3793ea74…`） | `--target`（默认只读 inspect，`--apply` 写入，`--restore` 恢复） | 2026-10-21 归档原版，**一字未改** |
| [`patch_mscms_proton.py`](patch_mscms_proton.py) | `20261014`（`3793ea74…`）**和** `20261221`（`513d013b…`） | 上述三种 `--target` 模式 + 离线 `--patch-in` / `--patch-out` | 2026-12-23 新增，兼容 Proton 自动更新后的新版 builtin |

## 修改原理与已知哈希白名单

画世界 Pro 3.4.6 使用 Qt 6.12，在启动创建 ICC 色彩配置相关上下文时会调用 `WcsCreateIccProfile`。旧版 Proton 自带的 Wine builtin `mscms.dll` 把 `WcsCreateIccProfile` 编成了直接调用 `wine_stub` abort 的桩函数（Wine 日志表现为 `Call from 00006FFFFFBFD927 to unimplemented function mscms.dll.WcsCreateIccProfile, aborting`），导致 Qt 报 `Cannot create window: no screens available` 退出。

Wine 上游后来加入了 Qt 可回退的修复（见 [wine commit `6bf850b5815f3339ee306e8550aa2427f80e5849`](https://github.com/wine-mirror/wine/commit/6bf850b5815f3339ee306e8550aa2427f80e5849)），Proton 这两个 build 尚未包含。本地补丁只改两处，不动任何其他字节：

1. 将 `WcsCreateIccProfile` 函数开头 3 字节由 `48 83 ec`（完整桩开头为 `48 83 ec 28`）改为 `31 c0 c3`（`xor eax, eax; ret`）：函数直接返回 `NULL` / `0`，让 Qt 走自己的无 ICC 回退分支。
2. 将 PE 偏移 `[64:80]` 的 16 字节标记由 `Wine builtin DLL` 改为 `Local repair DLL`（纯标记，方便识别这是本地补丁副本；Wine 加载不依赖这个字符串）。

脚本多重校验：
- 输入必须是白名单内两个原版 `sha256` 之一；
- 解析 PE 导出表精确定位 `WcsCreateIccProfile`，确认其 RVA 恰为 `0x12e8`（文件偏移 `4840`）且前 4 字节恰为 `48 83 ec 28`、标记恰为 `Wine builtin DLL`；
- 修改后计算补丁文件 sha256 并与该 build 的预期补丁 sha256 比对，不一致立即报错。

| Proton 版本 | 原版 SHA256 | 补丁后 SHA256 | 大小（两者相同） |
| --- | --- | --- | --- |
| `experimental-11.0-20261014-x86_64` | `3793ea7418e8cf26160a4c1d5e140fb4c94cd8de5e3567d22355f17ae31656c8` | `68c9e587468c3e82f072ece3869fe6a50f1f215a3c8c0be1c9181eb8c3c50083` | 649,121 B |
| `experimental-11.0-20261221-x86_64` | `513d013bc733f069b1a841352997726ceba882554c5403e0349584a5ba34ebbf` | `9495968abc33a864a86fce9538bf83cd657d9b1eaab7d6f8504063188a39648c` | 649,121 B |

> 作者生产 prefix 里的 `mscms.dll` 是 `20261014` 时代生成的 `68c9e587…`，在 `20261221` 下加载和画世界启动均正常（`loaddll` 显示 native）。`9495968a…` 是为 `20261221` 本机原版准备的同逻辑补丁，方便 prefix 被重建或在新机器部署时使用。

## 命令行用法

### 1. `--target` 模式（操作 prefix 内的 `mscms.dll` symlink）

只接受**当前仍是指向共享 Proton 的 symlink** 的目标；若目标已是普通文件会拒绝执行（防止重复打补丁或覆盖来路不明的文件）。绝不以写模式打开共享 runner 文件。

```sh
MSCM="$HOME/.local/share/Steam/steamapps/compatdata/<AppID>/pfx/drive_c/windows/system32/mscms.dll"

# 只读 inspect（默认）：输出 JSON，不创建任何文件
python3 -B scripts/patch_mscms_proton.py --target "$MSCM"

# 写入：先完全退出画世界与 Steam（确认无 wineserver）！
# 备份原 DLL 到 --state-dir（0700），文件 0600；若备份或清单已存在则拒绝覆盖
python3 -B scripts/patch_mscms_proton.py --target "$MSCM" --state-dir "$PWD/local-state/mscms" --apply

# 恢复：核对目标补丁哈希、共享 runner 原哈希与 original_link 指向一致（全部写前预校验通过）后才恢复原 symlink
python3 -B scripts/patch_mscms_proton.py --restore "$PWD/local-state/mscms/mscms-patch.json"
```

### 2. `--patch-in` / `--patch-out` 离线模式（生成新普通文件，不碰 symlink）

输入必须是普通文件（不能是 symlink），输出路径必须不同于输入且**尚不存在**（使用 `xb` 独占创建，绝不覆盖已有文件）。失败时自动清理本次刚创建的不完整输出文件。

```sh
mkdir -p local-state
cp "$HOME/.local/share/Steam/steamapps/common/Proton - Experimental/files/lib/wine/x86_64-windows/mscms.dll" local-state/src-mscms.dll
python3 -B scripts/patch_mscms_proton.py --patch-in local-state/src-mscms.dll --patch-out local-state/mscms-patched.dll
```

## 让补丁生效的 DLL override（重要）

Wine 不会仅因为 prefix `system32/` 里有同名普通文件就必然优先于 `builtin` 加载（不同 DLL 默认 load order 不同）。必须给 `mscms` 配 `native`：

- `user.reg`（推荐，最稳）：在 `[Software\\Wine\\AppDefaults\\hsjpro.exe\\DllOverrides]` 下加 `"mscms"="native"`。
- 启动选项：如 `WINEDLLOVERRIDES="mscms=n;wintab32=n,b" ... %command%`（**分号必须在双引号内**，否则被 Steam 的 `/bin/sh -c` 截断导致 `mscms=n` 丢失——这就是 [附录 G](../docs/2026-12-23/审计附录/附录G-Steam启动分号截断与mscms兜底修复.md) 复盘的 2026-12-23 20:12 启动失败根因）。

## 测试

单元测试全部只在 `tempfile.TemporaryDirectory()` 临时目录里操作副本，绝不修改真实 prefix 或 runner：

```sh
# 基础测试（不提供参考原版 DLL 时，依赖参考 DLL 的用例会按设计 skip）：
# 共 9 项：5 通过、4 跳过
python3 -B -m unittest discover -s tests -v

# 提供本机 Proton 20261221 原版共享 mscms.dll 路径（只读读取，不写入）：
# 9 项中 8 通过；剩余 1 项旧 20261014 参考测试因 MSCMS_REFERENCE 未提供而跳过
MSCMS_20261221_REFERENCE="$HOME/.local/share/Steam/steamapps/common/Proton - Experimental/files/lib/wine/x86_64-windows/mscms.dll" \
python3 -B -m unittest discover -s tests -v

# 若你还保留着 20261014 原版 mscms.dll（sha 3793ea74…）备份，可同时传入 MSCMS_REFERENCE 与 MSCMS_20261221_REFERENCE 实现 9/9 全跑
```

## 隔离 A/B 端到端验证脚本

[`verify_mscms_ab_probe.py`](verify_mscms_ab_probe.py) 用 Proton 自带的 `proton` Python 模块在一次性目录里 `wineboot --init` 建全新测试 prefix，编译一个小探针 `probe.exe`（改名 `hsjpro.exe` 放到 `C:\probe\` 下）：

- **A 组（未打补丁）**：保持 prefix `system32/mscms.dll` 指向共享 Proton 原版 symlink，去掉 `mscms=` override 让其按默认/builtin 加载并调用 `WcsCreateIccProfile(NULL, NULL, 0, NULL)`。预期：`rc != 0`、出现 `unimplemented function mscms.dll.WcsCreateIccProfile`。
- **B 组（打补丁）**：在**测试 prefix 内**将 `system32/mscms.dll` symlink unlink 后写入 `patch_mscms_proton.py` 生成的补丁普通文件，设 `WINEDLLOVERRIDES=mscms=n`。预期：`rc == 0`、`loaddll` 显示 `mscms.dll ... native`、函数字节前 6 字节为 `31c0c328488d`、打印 `CALL_RETURNED=0`、0 unimplemented、0 page fault。

安全守卫：
- `--display` 强制要求 `:N` 且 `N >= 10`（拒绝 `:0`、`:1` 等真实桌面），启动前检查 X lock 与 socket 不存在；
- `--work-dir` 必须是 `/dev/shm` 或系统临时目录下**尚不存在**的子目录，且强制拒绝位于 `$HOME` 内；
- `--out` 必须在 `--work-dir` 之外（按解析后真实路径判定），且**绝不位于 Proton 目录内、绝不接受符号链接**（即使加 `--force-out` 也拒绝符号链接目标）；默认不覆盖已有文件，写入采用同目录临时文件 + `os.replace` 原子替换（只替换路径本身，绝不写穿符号链接）；
- 结束时对该测试 prefix 调 `wineserver -k`、终止本次 Xvfb、按 `/proc/<pid>/maps` 匹配测试目录路径清理残留测试子进程、只删除本次运行时间窗口内生成的 X lock/socket，最后 `shutil.rmtree` 测试目录；
- 校验共享 runner `mscms.dll` 前后 sha256 完全一致。

在仓库根目录运行（需已安装 `Xvfb`、`xdpyinfo`、`x86_64-w64-mingw32-gcc`）：

```sh
mkdir -p local-state
python3 -B scripts/verify_mscms_ab_probe.py --display :98 --work-dir /dev/shm/hsj_mscms_ab_probe --out local-state/ab-check.json
```

作者机器在 Proton `20261221` 上的实测输出见 [verify_mscms_ab_probe_20261221_result.json](../docs/2026-12-23/evidence/verify_mscms_ab_probe_20261221_result.json)（`all_pass: true`，A 组 3 条 unimplemented / rc=1，B 组 `CALL_RETURNED=0` / rc=0 / native，清理检查全 False，共享 sha 不变）。首次原型实验记录见 [mscms_20261221_patch_ab_probe.json](../docs/2026-12-23/evidence/mscms_20261221_patch_ab_probe.json)。
