# 预编译加固数位板二进制（`dist/`）

本目录两个文件来自作者 2026-12-23 交付目录 `outputs/backup-20261223-153226/patched-binaries/`，逐字节一致，也是作者当前生产 prefix `system32/` 内实际部署并验证加载的文件。

| 文件 | 版本 | 大小 | SHA256 |
| --- | --- | --- | --- |
| `wintab32.dll` | PE v2 | 249,142 B | `e9e101405e72974aeb9e63f268a480ba0fb80c7a9383d6b6f4987a852f2264b4` |
| `XWinTabHelper.dll.so` | 原生 helper v4 | 101,688 B | `e8c5382b7bc2c966b6d073f8852d47b92518b20e93e843e71ada77c48e7ad313` |

## 来源与许可

- **不是 Proton / Wine 自带 DLL**：`wintab32.dll` 是由 [WinTab.c](../src/xwintab-hardened/WinTab.c) 用 MinGW `x86_64-w64-mingw32-gcc -shared` 构建的纯 Win32 PE DLL，导入表只含 `KERNEL32.dll`、`msvcrt.dll`、`SHELL32.dll`、`USER32.dll`。Proton 自带 builtin `wintab32.dll` 是另一个文件（本仓不分发它）。
- **许可**：两者均派生自 MIT 许可的 [Graham--M/XWinTab](https://github.com/Graham--M/XWinTab) v0.5.0（`ce23c85b…`），MIT 许可全文见 [../src/xwintab-hardened/LICENSE-XWinTab](../src/xwintab-hardened/LICENSE-XWinTab)。完整对应源码见 [../src/xwintab-hardened/README.md](../src/xwintab-hardened/README.md)。
- **glibc 要求**：`XWinTabHelper.dll.so` 使用 `dladdr1@GLIBC_2.34`，要求加载它的 Unix 侧环境 **glibc ≥ 2.34**。已实测可在 Proton `SteamLinuxRuntime_4` 容器（glibc 2.41）、sniper/soldier 挂宿主 libc（2.39）及宿主 glibc 2.39 下加载；不支持裸 sniper 原始 sysroot loader（libc 2.31）绕开容器直接加载。

## 哈希核对

在本目录核对（`dist/SHA256SUMS` 内是相对 `dist/` 的文件名），或在仓库根目录一次核对全部 5 个发布二进制：

```sh
(cd dist && sha256sum -c SHA256SUMS)
sha256sum -c SHA256SUMS
```

## 部署要点（先保存画稿并完全退出画世界、Steam 与 wineserver）

1. 确认目标是普通文件还是指向共享 Proton 的 symlink：写入时**必须替换链接本身**，绝不能以写模式打开跟随 symlink 去改共享 Proton 目录里的文件。推荐使用本仓 [tools/README.md](../tools/README.md) 说明的原子替换工具，或先 `unlink` 链接本身再写新普通文件。
2. 将 `wintab32.dll` 与 `XWinTabHelper.dll.so` 放入 `<prefix>/drive_c/windows/system32/`（普通文件，权限建议 `0664`）。`XWinTabHelper.dll.so` 与 `wintab32.dll` 放在同一 `system32/` 目录。
3. 让 `hsjpro.exe` 使用这两个 native 文件，二选一或同时配置（双保险）：
   - `user.reg` 的 `[Software\\Wine\\AppDefaults\\hsjpro.exe\\DllOverrides]` 下设 `"wintab32"="native"`（本机实测长期生效、不受 Steam LO 影响）；
   - 或启动选项含 `wintab32=n,b`（`n,b` = `native,builtin`），多条 DLL 用分号连接时**整个 `WINEDLLOVERRIDES` 值必须加双引号**：

     ```text
     WINEDLLOVERRIDES="mscms=n;wintab32=n,b" WINE_SIMULATE_WRITECOPY=1 mesa_glthread=false %command%
     ```

4. 应用内数位板 API 保持 WinTab（`hsjpro.ini` 的 `[tabletInput] api = 1`；不要切 `0`，`0` 是未实现的桩）。
5. 启动后可用 `python3 tools/hsj_tool.py status` 和 Wine `loaddll` 日志确认 `wintab32.dll ... native`、`XWinTabHelper.dll.so` 已映射，并以应用自报 `activeApi= 1 ... success= true` 与真实画布落笔压感为准。

> 回滚基线：XWinTab v0.5.0 **官方原版**两个文件保留在 `vendor/XWinTab/release/`（sha256 `80d415cb…` 和 `359a26ba…`），也是 `manifest.json` 里记录的 `backups.*.sha256`。回滚数位板补丁是恢复这套 XWinTab 原版（或恢复 Proton symlink，视你任务前状态而定），不是卸载 `mscms`/`icuuc` 兼容补丁。
