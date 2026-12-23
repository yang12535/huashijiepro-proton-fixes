# 画世界 Pro WinTab / 原生 Helper 源码与重编说明（最终交付版）

本目录源码与当前生产 prefix 实际部署的两个二进制完全对应。

## 最终版本与哈希对照

| 组件 | 源码 sha256 | 生产部署二进制 sha256 | 大小 |
| --- | --- | --- | --- |
| PE `wintab32.dll`（v2） | `WinTab.c` = `7da9ac87980e3c0376e732cc11dfe873a23b8af033b831121a1effabdb3bb041` | `e9e101405e72974aeb9e63f268a480ba0fb80c7a9383d6b6f4987a852f2264b4` | 249,142 B |
| 原生 `XWinTabHelper.dll.so`（v4） | `XWinTabHelper.c` = `c2f1e7cdacd9dfa547766732a8160babe7076cbdc0ed6a183f096cd678f2bb30` | `e8c5382b7bc2c966b6d073f8852d47b92518b20e93e843e71ada77c48e7ad313` | 101,688 B |

- `rebuild.sh` sha256：`3b450f974e03ec16fddf0a46ba90b59d73c3ce30debc92c4ad3b05d53964e974`（mode `0755`）。
- `fix-v1-to-v2.patch`：PE 从首版补丁 v1（`b00ec1ce...`）到最终 v2（`e9e10140...`）的最小改动补丁。
- `helper-v3-to-v4.patch`：原生 Helper 从中间版 v3（`b8ccdda7...`）到最终 v4（`e8c5382b...`）的 4 行 `OpenDevice` 回复 `num_classes` 边界守卫补丁。`v3 → v4` 之间 QDS 与选设备代码完全未变（QDS 修复在 v2→v3 已完成，历史二进制演进链与原因见 `../history-v1-rem-bug/README.txt`（审计附录目录外的 `outputs/backup-20261223-153226/history-v1-rem-bug/`）或 `manifest.json` 的 `previous_deployed_sha256_history`）。

## 一键重编（只写本地输出目录，绝不触碰 Steam prefix）

```bash
bash rebuild.sh /tmp/hsj-rebuild-check
```

- 默认同时构建 `pe/wintab32.dll` 与 `helper/XWinTabHelper.dll.so`（并在输出目录顶层各放一份同名副本）；也可加 `--pe-only` 或 `--helper-only`。
- 脚本内不含 shell `rm`、不写 `compatdata`、不改 `manifest.json`。
- 环境变量：
  - `HSJ_WINE_TOOLS`：包含 `usr/lib/wine/winegcc` 的 wine-tools 根目录（本机已自动回退到工作区 `work/agent-xwintab/wine-tools`，系统有 `winegcc` 时也可直接用）。
  - `HSJ_XCB_INCLUDE`：包含 `xcb/xinput.h` 的 include 目录（默认 `/usr/include`，本机自动回退到工作区 `work/agent-xwintab/sysroot/usr/include`）。
- PE 构建使用 `x86_64-w64-mingw32-gcc`。`rebuild.sh` 在子 shell 中 `cd "$OUT_DIR/pe"` 后用相对路径 `-o wintab32.dll` 链接，避免 MinGW `ld` 按 `-o` 绝对路径字符串哈希改变默认 `ImageBase`。

## 字节级可复现性实测

- **Helper `XWinTabHelper.dll.so`（v4）：字节级 100% 可复现**。两次独立目录执行 `rebuild.sh --helper-only` 产物逐字节相同，sha256 精确等于 `e8c5382b7bc2c966b6d073f8852d47b92518b20e93e843e71ada77c48e7ad313`；从交付目录 `outputs/审计附录/patched-source/` 重编同样得到该哈希。
- **PE `wintab32.dll`（v2）：代码/数据/导入导出/重定位 100% 一致**，重编产物与部署产物大小同为 249,142 B，仅 6 个字节因编译时间戳不同而不同：
  偏移 `[136, 137, 216, 217, 49156, 49157]`（十六进制 `0x88, 0x89, 0xd8, 0xd9, 0xc004, 0xc005`），对应 COFF `TimeDateStamp`、`OptionalHeader.CheckSum` 与 `.edata` 导出目录 `TimeDateStamp`。

## 运行库与兼容边界

- Helper 依赖 `dladdr1@GLIBC_2.34`，因此需要 **glibc ≥ 2.34** 环境加载。
- 已实测可加载环境：当前 Proton 容器 `SteamLinuxRuntime_4`（glibc 2.41）、sniper/soldier 挂宿主 libc（2.39）、宿主机直接加载（2.39）。
- **不支持**用裸 sniper 原始 sysroot loader（libc 2.31）绕开容器直接加载 helper。
- 手工替换任何生产文件前必须完全退出 Steam 与画世界 Pro，并确认 prefix 的 `wineserver` 已全部退出；原子写入（临时文件 + `os.replace`），若目标是符号链接必须替换链接本身，切勿写穿共享 Proton 目录。
