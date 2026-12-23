# 为什么没有附带 `mscms.dll` 二进制（含本机生成与恢复方法）

作者本地 `outputs/backup-20261223-153226/compat-patches-backup/` 里保存着一份只读备份 `mscms.dll`，SHA256 为 `68c9e587468c3e82f072ece3869fe6a50f1f215a3c8c0be1c9181eb8c3c50083`（649,121 B）。

**这个 `mscms.dll` 不是画世界的专有文件，也不是微软原版 DLL**，而是 **Proton 的 Wine builtin `mscms.dll`**（PE 偏移 64–80 处带有 `Wine builtin DLL` 标记）经过 3 字节 `WcsCreateIccProfile` 桩修改后的副本。

本仓自 2026-10-21 起就坚持一条既定策略（见根目录 `NOTICE.md`）：**不分发 Wine/Proton 原始或修改后的 DLL 二进制**，而是提供哈希锁定的脚本，让用户从**自己机器上已安装的 Proton 原版**在本地生成完全一致的 prefix 私有副本。这样做可以避免再分发 LGPL 组件二进制时的源码随附义务与构建环境差异，也能杜绝把来路不明的 DLL 放进系统目录。

同目录的 [README.txt](README.txt) 是作者本地备份目录里的原始说明逐字节存档，里面说的「本文件」「把本文件 copyfile 写回」指的是作者本地那份备份；在公开仓里请按下面方法生成，生成后哈希若等于下表对应值，就是同一个文件。

## 已知精确版本哈希对照

| Proton build | 原版 `mscms.dll` SHA256（共享 runner） | 本地补丁后 SHA256 | 状态 |
| --- | --- | --- | --- |
| `experimental-11.0-20261014-x86_64` | `3793ea7418e8cf26160a4c1d5e140fb4c94cd8de5e3567d22355f17ae31656c8` | `68c9e587468c3e82f072ece3869fe6a50f1f215a3c8c0be1c9181eb8c3c50083` | 即作者 prefix 当前仍在用的补丁 |
| `experimental-11.0-20261221-x86_64` | `513d013bc733f069b1a841352997726ceba882554c5403e0349584a5ba34ebbf` | `9495968abc33a864a86fce9538bf83cd657d9b1eaab7d6f8504063188a39648c` | 2026-12-23 新增支持，已通过隔离 A/B 探针 |

两份原版的 `WcsCreateIccProfile` 导出 RVA 都是 `0x12e8`（文件偏移 `4840`），桩起始字节都是 `48 83 ec 28`；补丁把前 3 字节改为 `31 c0 c3`（`xor eax,eax; ret`，返回 NULL/0），让 Qt 6.12 走自己的 ICC 回退路径（对应 [Wine 上游提交 6bf850b](https://github.com/wine-mirror/wine/commit/6bf850b5815f3339ee306e8550aa2427f80e5849)）。修改前后文件总大小不变，均为 649,121 B。

> 注意：作者生产 prefix 的 `mscms.dll` 至今仍是 `68c9e587…`（10 月生成），在 Proton `20261221` 下实测加载与启动均正常（Proton 同 `11.0` 更新不会把它洗回 symlink）。你换机器或 prefix 被重建后，需要按你**本机 Proton 的实际 sha256**生成；脚本只认上表两个精确原版 sha，其他版本会直接拒绝（失败关闭）。

## 方法 A（推荐）：原地修补 prefix 里的 `mscms.dll` symlink

在仓库根目录执行。脚本只会把 `<prefix>/drive_c/windows/system32/mscms.dll` **这个 symlink 本身**替换为本地普通文件，绝不打开共享 Proton runner 文件写入。

```sh
MSCM="$HOME/.local/share/Steam/steamapps/compatdata/<AppID>/pfx/drive_c/windows/system32/mscms.dll"

# 1. 默认只读 inspect：不写任何文件，输出 JSON 确认原版 sha 与目标路径
python3 -B scripts/patch_mscms_proton.py --target "$MSCM"

# 2. 确认已保存画稿并完全退出画世界、Steam（无 wineserver）后，加 --apply 写入
#    原版备份与恢复清单写到 local-state/mscms/（0700/0600，绝不覆盖已有备份）
python3 -B scripts/patch_mscms_proton.py --target "$MSCM" --state-dir "$PWD/local-state/mscms" --apply

# 3. 需要恢复原 symlink 时（会核对当前文件与共享 runner 哈希匹配才回滚）
python3 -B scripts/patch_mscms_proton.py --restore "$PWD/local-state/mscms/mscms-patch.json"
```

注意：`--state-dir` 必须与 `mscms.dll` 所在目录和共享 runner DLL 目录都不同（脚本强制检查）。

## 方法 B：从本机 Proton 原版的普通文件副本离线生成（不直接动 prefix）

先把共享 runner 里的 `mscms.dll` **复制**（不是移动或 symlink）到一个普通文件 `local-state/src-mscms.dll`，再执行：

```sh
mkdir -p local-state
cp "$HOME/.local/share/Steam/steamapps/common/Proton - Experimental/files/lib/wine/x86_64-windows/mscms.dll" local-state/src-mscms.dll
python3 -B scripts/patch_mscms_proton.py --patch-in local-state/src-mscms.dll --patch-out local-state/mscms-patched.dll
sha256sum local-state/src-mscms.dll local-state/mscms-patched.dll
```

`--patch-out` 使用独占创建（`xb`），已存在同名文件会直接拒绝覆盖；输出是普通文件（`0644`）。核对 sha256 与上表一致后，再在退出 Steam/wineserver 的前提下把这份文件放进你 prefix 的 `drive_c/windows/system32/mscms.dll`（若目标是 symlink 先 `unlink` 链接本身）。

## 别忘了让 Wine 真正加载它（override）与启动项引号

仅放入文件不够，Wine 默认仍可能按 builtin 处理，必须给 `mscms` 设 `native`：

- 推荐 `user.reg` 兜底：`[Software\\Wine\\AppDefaults\\hsjpro.exe\\DllOverrides]` 下 `"mscms"="native"`（以及数位板的 `"wintab32"="native"`）。这种方式不受 Steam 启动选项 shell 解析影响。
- 若写启动项 `WINEDLLOVERRIDES`，多条 DLL 的分号**必须加双引号**：`WINEDLLOVERRIDES="mscms=n;wintab32=n,b" WINE_SIMULATE_WRITECOPY=1 mesa_glthread=false %command%`。不加引号会被 Steam 的 `/bin/sh -c` 从分号劈开，导致 `mscms=n` 根本传不进游戏（完整复盘见 [附录 G](../../审计附录/附录G-Steam启动分号截断与mscms兜底修复.md)）。

更完整的说明见 [scripts/README-mscms.md](../../../../scripts/README-mscms.md)。
