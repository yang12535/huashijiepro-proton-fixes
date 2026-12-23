# 运维工具（`hsj_tool.py` + 3 个 shell 包装脚本）

这 4 个文件与 2026-12-23 交付目录 `outputs/` 中的文件**逐字节一致**，对应主报告与[附录索引](../docs/2026-12-23/审计附录/README.md)中登记的哈希。把 4 个文件放在**同一目录**使用（`.sh` 脚本调用同目录的 `hsj_tool.py`，单独拷走 `.sh` 会找不到 Python 脚本而安全失败）。

| 文件 | SHA256 | 说明 |
| --- | --- | --- |
| `hsj_tool.py` | `5689bd40db10373120f2f843f0a3a46a57b9b4c4b53e24010ab271a67cb47d2b` | 核心 Python 工具（1256 行，Python 3.10+，仅用标准库） |
| `画世界-状态与切换.sh` | `90b79e5080a07fd86db71df1758e58bfeec7c32695966b7bcce252622d4bb88d` | 无参等同 `status`，有参透传给 `hsj_tool.py` |
| `画世界-一键回滚.sh` | `c370193bb37ea58a8184341c4ba06e3c9ae6ac4091dcb1846685e558d53c1302` | 调用 `rollback` 并透传参数 |
| `画世界-收集诊断信息.sh` | `7efd39132ea75bbae68dcc49246dc8c133b6c1626add761d05d7ebf082163f28` | 调用 `diag` 并透传输出目录参数 |

## 安全边界（先读再用）

- **`status` 纯只读**：不需要退出 Steam 或画世界，随时可跑。已实测运行前后 10 个受保护文件（`shortcuts.vdf`、`hsjpro.ini`、`settings.ini`、`user.reg`、4 个 DLL/`.so` 等）的 `sha256/size/mtime_ns` 零改动。
- **`rollback` / `reapply` 不改 `user.reg`**：它们既不删除也不会写入 `user.reg` 里的 `"wintab32"="native"` / `"mscms"="native"`。它们也不动 `mscms.dll`、`icuuc.dll`、`drafts/` 画稿，也不会把 `.orig` INI 写回当前 INI。
- **会写配置的子命令**：
  - `set-draw-type {0|1|2|3}`：只改应用目录下的 `pc_draw_type_*.txt` 空哨兵文件（建议保持默认 `0`，要求画世界已退出）。
  - `set-glthread on|off`、`set-overlay on|off`、`set-tablet-log on|off`、`set-refresh-client-area 0|1|default`：修改 `shortcuts.vdf` 的目标快捷方式字段，工具内置 `require_steam_closed()` 守卫（Steam 运行时会拒绝写 VDF）。统一建议**先退出画世界、再从 Steam 托盘完全退出 Steam**后执行。
  - `rollback`：字段级合并回滚，不整份覆盖 `shortcuts.vdf` 或 INI。涉及启动项/overlay 时要求 Steam 已退出；涉及数位板 DLL/INI 时要求画世界与 prefix wineserver 已退出。
  - `reapply`：要求 Steam 已退出、画世界与 prefix wineserver 已退出；从 manifest 所在目录的 `patched-binaries/` 读取补丁二进制并核对哈希后原子替换 prefix 内的 `wintab32.dll` 与 `XWinTabHelper.dll.so`（替换符号链接本身，绝不写穿共享 Proton）。支持可选参数 `reapply --manifest PATH` 指定 manifest；注：为保持与报告 sha256 `5689bd40…` 逐字节一致，脚本内置 `usage()` 帮助字符串中 `reapply` 的简写未展开该可选参数（`main()` 实际支持），这里保留原帮助文本不改。
- 所有写文件均为临时文件 + `os.replace` 原子写，若目标是 symlink 会替换链接本身，不会写穿 symlink 改共享文件。

## 快捷方式匹配规则（换机器/换用户必看）

`ShortcutsDoc` 在 `shortcuts.vdf` 中查找满足以下任一条件且**总数恰好为 1** 的快捷方式：

- `AppName` 精确等于 `HuashijiePro`（大小写敏感）；或
- `appid` 等于 `-223545039`（即作者快捷方式的无符号 AppID `4071422257`）。

**注意**：非 Steam 快捷方式的 `appid` 由 Steam 根据「程序路径 + 启动名称」计算。你在自己 Steam 里添加的画世界快捷方式 `appid` 几乎一定不是 `-223545039`。如果你的快捷方式名称不叫 `HuashijiePro`，直接跑工具会报：

```text
expected exactly 1 HuashijiePro shortcut, found []
```

解决办法（任选其一）：

1. 在 Steam 快捷方式「属性」里把名称改为 `HuashijiePro`（最省事，不用改脚本）；或
2. 在你本地副本中把 `hsj_tool.py` 的 `TARGET_APP_NAME` 改成你的快捷方式名（改后 `sha256` 自然不再等于上表）；或
3. 若机器上有多个 Steam 账号目录，用 `HSJ_TOOL_SHORTCUTS_VDF` 指向目标账号的 `userdata/<ID>/config/shortcuts.vdf`。

## 环境变量覆盖（全部 6 个）

| 环境变量 | 默认值 | 用途 |
| --- | --- | --- |
| `HSJ_TOOL_COMPATDATA` | `~/.local/share/Steam/steamapps/compatdata/4071422257` | 非默认 AppID / 其他 Steam 库路径时指定 compatdata 目录 |
| `HSJ_TOOL_PREFIX` | `$HSJ_TOOL_COMPATDATA/pfx` | 显式指定 prefix 根目录 |
| `HSJ_TOOL_SHORTCUTS_VDF` | `~/.local/share/Steam/userdata/<目录号>/config/shortcuts.vdf` | 指定当前账号的 `shortcuts.vdf`（`hsj_tool.py` 第 31 行源码默认值里是作者的 Steam 本地目录号，**你的机器必须按需指定**） |
| `HSJ_TOOL_STATE_DIR` | `~/.local/share/huashijie-pro-tools` | 工具状态/指针 manifest 目录（`0700`） |
| `HSJ_TOOL_BACKUP_ROOT` | `hsj_tool.py` 所在目录 | 自动查找 `backup-*/manifest.json` 的根目录 |
| `HSJ_TOOL_MANIFEST` | 空（按上述默认规则查找） | 显式指定本次 `status` / `rollback` / `reapply` 使用的 `manifest.json` |

manifest 查找顺序：`rollback`/`reapply --manifest` 参数 → `HSJ_TOOL_MANIFEST` → `$STATE_DIR/latest-manifest.json` → `$BACKUP_ROOT` 下按名字倒序的 `backup-*/manifest.json`。

## 只读自检示例

在仓库根目录执行（`status` 找不到 manifest 也能正常跑，只是跳过补丁来源比对）：

```sh
# 1. 最简只读自检（用 HSJ_TOOL_SHORTCUTS_VDF 指定你自己的 userdata 目录）
HSJ_TOOL_SHORTCUTS_VDF="$HOME/.local/share/Steam/userdata/<你的目录号>/config/shortcuts.vdf" \
python3 -B tools/hsj_tool.py status

# 2. 用作者的 2026-12-23 清单核对作者当时的部署预期（只读，适合复现报告中的 status 输出）
HSJ_TOOL_SHORTCUTS_VDF="$HOME/.local/share/Steam/userdata/<你的目录号>/config/shortcuts.vdf" \
HSJ_TOOL_MANIFEST="$PWD/docs/2026-12-23/backup-20261223-153226/manifest.json" \
python3 -B tools/hsj_tool.py status
```

> 关于 `mscms.dll` 自检提示：随仓归档的 `manifest.json` 记录的 `mscms.dll_sha256` 是 `20261014` 原版补丁哈希 `68c9e587…`。如果你本机 Proton 是 `20261221`，并用本仓 [scripts/patch_mscms_proton.py](../scripts/patch_mscms_proton.py) 重新生成了补丁，你的补丁哈希是 `9495968a…`（对应原版 `513d013b…`），此时套用作者旧清单 `status` 会提示「`mscms.dll=异常(哈希与部署时记录不符)`」。这只是清单期望值来自作者旧 Proton build，不代表新补丁无效；用 `patch_mscms_proton.py` 的已知哈希表确认即可。若你本机 `mscms.dll` 是 `20261014` 补丁（`68c9e587…`），它在 `20261221` 下照常工作（作者 prefix 里至今也是这个哈希）。

## 本机使用 `reapply` / `rollback` 前的本地清单准备

仓内 `docs/2026-12-23/backup-20261223-153226/manifest.json` 是作者 **15:32 部署时刻**的历史记录（仅 `manifest_dir` 字段改为 `<local-backup-dir>`，其余字段与哈希未动）。它的 `deployed_LaunchOptions` 仍是**当时未加双引号的旧 LO**（后来引发 20:12 启动失败的那条），保留它是为了审计可溯源，**不要照抄这条 LO**。

当前正确的带引号启动项写法为：

```text
WINEDLLOVERRIDES="mscms=n;wintab32=n,b" WINE_SIMULATE_WRITECOPY=1 mesa_glthread=false %command%
```

（也可以保持不带分号的 `WINEDLLOVERRIDES=mscms=n WINE_SIMULATE_WRITECOPY=1 mesa_glthread=false %command%`，同时在 `user.reg` 的 `[Software\\Wine\\AppDefaults\\hsjpro.exe\\DllOverrides]` 下配 `"wintab32"="native"` 和 `"mscms"="native"`。）

如果你要在自己机器上留一份本地回滚/重部署备份，建议在已被 `.gitignore` 忽略的 `local-state/` 下准备，不要直接改仓内归档清单：

```sh
mkdir -p local-state/my-backup/patched-binaries
cp docs/2026-12-23/backup-20261223-153226/manifest.json local-state/my-backup/manifest.json
cp dist/wintab32.dll dist/XWinTabHelper.dll.so local-state/my-backup/patched-binaries/

# reapply 需要上面的 patched-binaries/ 目录；例如（先完全退出画世界与 Steam）：
# python3 -B tools/hsj_tool.py reapply --manifest "$PWD/local-state/my-backup/manifest.json"
```

若要用 `rollback --only wintab` 恢复任务前的数位板二进制，manifest 同目录还需要 `backups.*.file` 指定的原始备份文件（`wintab32.dll.orig`、`XWinTabHelper.dll.so.orig`）。在本仓它们对应 XWinTab v0.5.0 官方原版（sha256 分别为 `80d415cb…` 与 `359a26ba…`，与 `manifest.json` 中 `backups.*.sha256` 完全一致），可以在本地目录中这样准备：

```sh
cp vendor/XWinTab/release/wintab32.dll local-state/my-backup/wintab32.dll.orig
cp vendor/XWinTab/release/XWinTabHelper.dll.so local-state/my-backup/XWinTabHelper.dll.so.orig
# 完全退出画世界与 Steam 后执行：
# python3 -B tools/hsj_tool.py rollback --manifest "$PWD/local-state/my-backup/manifest.json" --only wintab
```

注意：只有当你任务前装的就是这套 XWinTab v0.5.0 原版时才适用上述 `.orig`；如果你任务前装的是别的版本，请用自己实际的原文件，切勿盲目覆盖。

## 收集诊断包（`diag`）

```sh
bash tools/画世界-收集诊断信息.sh "$HOME"
```

默认输出到 `$HOME/huashijie-proton-diag-<时间戳>.tar.gz`。打包前会正则脱敏 `user=`、token/secret/password、`Authorization: Bearer`、JWT 和长十六进制串，**不读取 `drafts/` 画稿**。但任何外发前仍建议自己解开扫一眼（`diag` 会读最近 3 个应用日志各末尾 1.5 MB 与 Steam console 尾部关键字行，日志上下文里的个人路径不会被删）。
