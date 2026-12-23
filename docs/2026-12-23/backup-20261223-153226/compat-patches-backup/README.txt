这里保存的是原兼容补丁 mscms.dll 的只读备份（非本次数位板补丁文件，rollback/reapply 不会动它）。
生产路径：<prefix>/drive_c/windows/system32/mscms.dll
sha256 = 68c9e587468c3e82f072ece3869fe6a50f1f215a3c8c0be1c9181eb8c3c50083
为什么需要它：Proton 脚本 upgrade_pfx 在同 prefix 降级（新 major.minor < 旧 11.0）时会调 remove_tracked_files 按
compatdata/4071422257/tracked_files 删文件，其中第 1873 行包含 system32/mscms.dll（第 941 行 syswow64 同理），
而 hsj_tool.py reapply 只恢复 wintab32.dll 与 XWinTabHelper.dll.so，不恢复 mscms.dll。
若 status 提示 mscms.dll 异常/缺失：先完全退出 Steam 与画世界，确认无 wineserver，再把本文件用 Python
shutil.copyfile 到临时文件后 os.replace 原子写回上述生产路径（普通文件 mode 0664，切勿写穿符号链接；若目标是
符号链接请先 unlink 链接本身再写新普通文件，切勿覆盖符号链接指向的共享目标），写后核对 sha256。
