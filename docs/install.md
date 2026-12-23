# 在同版本环境中恢复

> **2026-12-23 更新提示**：本篇为 2026-10-21 基线归档原文，哈希与命令对应 `experimental-11.0-20261014-x86_64` 与 XWinTab v0.5.0 原版方案。最新推荐配置（加固 PE v2 / helper v4、`user.reg` `mscms=native` 与 `wintab32=native` 兜底、启动项 `WINEDLLOVERRIDES` 含分号时必须写成 `WINEDLLOVERRIDES="mscms=n;wintab32=n,b"`、支持 `20261221` 的 `mscms` 本地补丁脚本）请以 [2026-12-23 优化报告](2026-12-23/画世界Pro-Proton问题优化报告.md)、[tools/README.md](../tools/README.md) 与 [scripts/README-mscms.md](../scripts/README-mscms.md) 为准。任何写入操作前先保存画稿、退出画世界；涉及 Steam 启动项/VDF 修改必须先完全退出 Steam。

这些步骤保留已经验证的配置。不要对运行中的画世界执行文件替换；先保存画稿并正常退出。无需安装或切换系统数位板驱动。

## 路径

以下按本次 AppID 和普通 Steam 安装布局填写；更换快捷方式或机器时先核实路径：

```sh
STEAM_ROOT="$HOME/.local/share/Steam"
STEAM_COMPAT_DATA_PATH="$STEAM_ROOT/steamapps/compatdata/4071422257"
PFX="$STEAM_COMPAT_DATA_PATH/pfx"
APP_DIR="$PFX/drive_c/Program Files/HuashijiePro"
SYSTEM32="$PFX/drive_c/windows/system32"
PROTON_DIR="$STEAM_ROOT/steamapps/common/Proton - Experimental"
RUNTIME_DIR="$STEAM_ROOT/steamapps/common/SteamLinuxRuntime_4"
export STEAM_COMPAT_DATA_PATH
export STEAM_COMPAT_CLIENT_INSTALL_PATH="$STEAM_ROOT"
```

以下路径必须是该应用的独立 prefix，不能是共享 Proton 的 `files/lib/wine/`。

## ICU 与 mscms

将 `artifacts/icuuc.dll` 放到应用安装目录。原文件应不存在；如已存在，先核实来源，避免覆盖应用更新自带的实现。

检查 mscms 补丁计划，不写入：

```sh
python3 scripts/patch_mscms.py --target "$SYSTEM32/mscms.dll"
```

仅对 SHA256 匹配的原始 prefix 符号链接应用：

```sh
python3 scripts/patch_mscms.py --target "$SYSTEM32/mscms.dll" \
  --state-dir local-state/mscms --apply
```

脚本将原 DLL 和符号链接信息记录到忽略的 `local-state/`，以原子替换方式把 prefix 符号链接换为本地副本。共享 runner 文件不写入。若 prefix 已打补丁或版本不同，脚本会拒绝操作。现场原备份仍在原诊断目录，新归档脚本不会伪造一份已经执行过的新备份。

## XWinTab

先运行 `sha256sum -c SHA256SUMS`。两个官方 release 文件必须一同放入该 prefix 的 `system32`；Qt 会从此处查找 WinTab DLL。

替换前，记录原 `system32/wintab32.dll` 的链接目标并保留备份。**不能直接用普通 `cp` 覆盖仍指向共享 runner 的符号链接**。可以复制到同目录的新临时文件，再用 `mv -T` 原子替换链接本身：

```sh
cp -- vendor/XWinTab/release/wintab32.dll "$SYSTEM32/.wintab32.dll.fix-new"
mv -Tf -- "$SYSTEM32/.wintab32.dll.fix-new" "$SYSTEM32/wintab32.dll"
cp -- vendor/XWinTab/release/XWinTabHelper.dll.so "$SYSTEM32/.XWinTabHelper.dll.so.fix-new"
mv -Tf -- "$SYSTEM32/.XWinTabHelper.dll.so.fix-new" "$SYSTEM32/XWinTabHelper.dll.so"
```

如果临时路径或已有 helper 出现未知文件，先核实，勿覆盖。系统需有 64 位 `libxcb.so.1` 与 `libxcb-xinput.so.0`；本次机器已经具备。

仅给目标程序设置 DLL override：

```sh
"$RUNTIME_DIR/_v2-entry-point" --verb=run -- "$PROTON_DIR/proton" runinprefix \
  reg.exe add 'HKCU\Software\Wine\AppDefaults\hsjpro.exe\DllOverrides' \
  /v wintab32 /t REG_SZ /d native /f
```

应用偏好文件为 `$PFX/drive_c/users/steamuser/AppData/Local/HuashijiePro/config/hsjpro.ini`。仅在 `[tabletInput]` 下设置 `api=1`（WinTab）；不要整份替换 INI，也不要误改同目录的引擎 `settings.ini`。也可通过应用设置选择 WinTab 后正常重启。

## Steam

目标改为安装后的 `hsjpro.exe`，起始位置是其安装目录；不再指向下载的安装器。保留 README 中的启动选项及原有强制 Proton 兼容性设置。

本机快捷方式 AppID 为 `4071422257`、Steam gameid 为 `17486625442055061504`。不要新建快捷方式后直接假定仍使用原 prefix。

最后用相同笔刷、尽量相同速度分别轻压和重压验证画布。API 初始化成功只能说明上下文已打开，不能代替这一步。
