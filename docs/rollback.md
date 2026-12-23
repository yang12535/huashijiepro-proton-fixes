# 回滚与保留

> **2026-12-23 更新提示**：本篇为 2026-10-21 基线归档原文，哈希与命令对应 `experimental-11.0-20261014-x86_64` 与 XWinTab v0.5.0 原版方案。最新推荐配置（加固 PE v2 / helper v4、`user.reg` `mscms=native` 与 `wintab32=native` 兜底、启动项 `WINEDLLOVERRIDES` 含分号时必须写成 `WINEDLLOVERRIDES="mscms=n;wintab32=n,b"`、支持 `20261221` 的 `mscms` 本地补丁脚本）请以 [2026-12-23 优化报告](2026-12-23/画世界Pro-Proton问题优化报告.md)、[tools/README.md](../tools/README.md) 与 [scripts/README-mscms.md](../scripts/README-mscms.md) 为准。任何写入操作前先保存画稿、退出画世界；涉及 Steam 启动项/VDF 修改必须先完全退出 Steam。

先保存画稿并正常退出应用。不要结束整个 wineserver；它可能同时服务同一 prefix 的其他进程。

## 仅回滚压感

1. 用同一 Proton/prefix 的 `reg.exe` 删除 `HKCU\Software\Wine\AppDefaults\hsjpro.exe\DllOverrides` 中本次新增的 `wintab32` 值。不要删除整个键或其他 override。
2. 将 prefix 的 `drive_c/windows/system32/wintab32.dll` 恢复为指向共享 Proton `files/lib/wine/x86_64-windows/wintab32.dll` 的原符号链接。恢复前核实当前文件仍是本次 XWinTab 哈希，勿覆盖后来更新的 DLL。
3. 删除本次新增的 `system32/XWinTabHelper.dll.so`；删除前同样核对哈希。
4. 如需完全恢复原 API 选择，仅移除/还原 `config/hsjpro.ini` 的 `[tabletInput] api`。该项之前不存在，本次设置为 1。不要整份恢复旧 INI。

保留启动需要的 ICU 转发库、mscms 修复和 `WINE_SIMULATE_WRITECOPY=1`。

## 回滚启动修复

- ICU：仅删除本次新增、且哈希匹配的应用目录 `icuuc.dll`。
- mscms：如果使用本仓库新脚本生成过 state，可运行 `python3 scripts/patch_mscms.py --restore local-state/mscms/mscms-patch.json`。它只在 prefix 文件和共享 runner 原哈希都匹配时恢复原链接；不会写共享 runner。
- 原现场补丁在归档前已执行，原 manifest 和备份在本机诊断工作目录。它不是此参数化脚本创建的 state；需按原 manifest 的 `original_link` 恢复 prefix 符号链接。若 Proton 已升级，先核实新 runner，不应把旧 DLL 强行写回。
- 移除启动选项中的 `mscms=n`/`WINE_SIMULATE_WRITECOPY=1` 时，仅修改这两项，保留后来添加的其他参数。回滚后原先的启动失败可能再次出现。

## 本地恢复数据

原机器 `work/hsjpro-diagnosis/` 保留：原 mscms/WinTab DLL 备份、原快捷方式/INI 备份、修复 manifest、原始诊断日志。本仓库不复制这些含本机信息的文件。不要整份覆盖旧 `shortcuts.vdf` 或 INI，以免损失之后的偏好设置。

`local-state/` 和 `build/` 已被 Git 忽略。应用升级、重装、重新添加 Steam 快捷方式或 Proton 更新后，应先核对 prefix、文件哈希和实际压感，再决定是否重做修复。
