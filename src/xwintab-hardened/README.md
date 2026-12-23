# 加固版 XWinTab 源码（PE v2 + 原生 Helper v4）

本目录的 11 个文件（`BUILDING.md` 中列出的全部源码、补丁、许可证与构建脚本）与作者交付目录 `outputs/审计附录/patched-source/` 及 `outputs/backup-20261223-153226/patched-source/` **逐字节一致**。因此下表 sha256 与 [BUILDING.md](BUILDING.md) 及主报告中的记录完全吻合：

| 文件 | SHA256 | 权限 |
| --- | --- | --- |
| `BUILDING.md` | `1a8f566c8da94cba63dba6e11dd4043010e651b6f5cd7e5995522b5477ba86b4` | `0644` |
| `LICENSE-XWinTab` | `c1b91abf430e15612956476c06111fda3dd82c32e397d0fc0aa4f428d4148df2` | `0644` |
| `WinTab.c` | `7da9ac87980e3c0376e732cc11dfe873a23b8af033b831121a1effabdb3bb041` | `0644` |
| `XWinTabHelper.c` | `c2f1e7cdacd9dfa547766732a8160babe7076cbdc0ed6a183f096cd678f2bb30` | `0644` |
| `XWinTabHelper.dll.spec` | `93c86246964677101d9b507036e446b304cd2ddf2345e73d9cb18be9cae8c623` | `0644` |
| `XWinTabTypes.h` | `2225f949cb07ae510eb92b58957cac501902756c1b9288b933c8951998f94753` | `0644` |
| `fix-v1-to-v2.patch` | `3b8b730b440e1a2e85e66c8fd59301ca091a9799498187d85c1613bffad7d1e5` | `0644` |
| `helper-v3-to-v4.patch` | `b920b5911a9c598fb8918c2a9e41b731b44c589ddd400b0bf32982eebe275591` | `0644` |
| `rebuild.sh` | `3b450f974e03ec16fddf0a46ba90b59d73c3ce30debc92c4ad3b05d53964e974` | `0755` |
| `wintab.h` | `f675d846155b7e4f7ead057e70cfcd64da46c2b25d2c0e235448be668ba1e0f9` | `0644` |
| `wintab32.def` | `c8e1545d235aebffa8066dc3a8e184eb68b87d88d96ff23c14bd82a45d6ca8a0` | `0644` |

## 公开仓路径对应说明

- `BUILDING.md` 正文行内代码提到的 `../history-v1-rem-bug/README.txt`，在作者目录布局里位于 `outputs/backup-20261223-153226/history-v1-rem-bug/README.txt`；在本公开仓中对应 [history-v1-rem-bug/README.txt](../../docs/2026-12-23/backup-20261223-153226/history-v1-rem-bug/README.txt)。历史 v1/v2/v3 中间二进制本身不随仓分发（避免误用有缺陷版本），其哈希与缺陷演进原因在该 README 与附录中有完整记录。
- `BUILDING.md` 提到的 `manifest.json` 在本仓位于 [manifest.json](../../docs/2026-12-23/backup-20261223-153226/manifest.json)。
- 对应的最终预编译二进制在 [dist/](../../dist/README.md)（`dist/wintab32.dll` = `e9e10140…`，`dist/XWinTabHelper.dll.so` = `e8c5382b…`）。
- `rebuild.sh` 中有两处作者本机的候选回退路径字符串（`LOCAL_WT`、`LOCAL_INC` 指向 `/home/yangtim/Documents/.../work/agent-xwintab/...`）。这是**死路径回退（inert fallback）**：在其他机器上 `[ -x ... ]` / `[ -f ... ]` 判断为假时会自动跳过，回退到 `PATH` 中的 `winegcc` 或 `HSJ_WINE_TOOLS` / `HSJ_XCB_INCLUDE` 环境变量，不会读写任何作者机器文件。为了让 `rebuild.sh` 的 sha256 保持 `3b450f97…` 与报告一致，11 个文件未做任何删改。

## 重编（只写你指定的本地输出目录，不触碰 Steam prefix）

需要 MinGW `x86_64-w64-mingw32-gcc`；重编 helper 还需要 Wine 工具链（`winegcc`、`winebuild`）和 `xcb/xinput.h` 头文件（`libxcb-xinput-dev`）。

```sh
cd src/xwintab-hardened

# 只重编 PE wintab32.dll（只需 MinGW）
bash rebuild.sh /tmp/hsj-rebuild-check --pe-only

# 同时重编 helper（把路径换成你机器上包含 usr/lib/wine/winegcc 的目录）
HSJ_WINE_TOOLS=/path/to/wine-tools bash rebuild.sh /tmp/hsj-rebuild-check
```

可复现性实测结论（详见 [BUILDING.md](BUILDING.md)）：

- Helper `XWinTabHelper.dll.so`（v4）：字节级 100% 可复现，重编产物 sha256 精确等于 `e8c5382b7bc2c966b6d073f8852d47b92518b20e93e843e71ada77c48e7ad313`。
- PE `wintab32.dll`（v2）：代码/数据/导入导出/重定位一致；因 COFF/导出目录 `TimeDateStamp` 与 `CheckSum` 时间戳差异，每次构建有 6 个字节不同（偏移 `0x88, 0x89, 0xd8, 0xd9, 0xc004, 0xc005`）。
