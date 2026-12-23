# 来源与许可

- 本仓库原创脚本、ICU 转发定义/二进制及文档：MIT，见 `LICENSE`。
- `vendor/XWinTab/`：Graham--M/XWinTab，MIT，见该目录 `LICENSE`。源代码完整保留于 commit `ce23c85b14d1adece10880112ce91fbf46a10ae3`，tag `v0.5.0`；`release/` 的两文件来自同 tag 官方 ZIP，未改动。原始 `src/wintab.h` 自带 LCS/Telegraphics 许可说明，完整保留。
- `vendor/wine-headers/`：Wine 项目 `wintab.h`、`pktdef.h`，LGPL-2.1-or-later，保留版权头和 `LICENSE.LGPL-2.1`。内容与 Wine commit `840a939ee526137639665ff5f587224d6a36403f` 精确匹配，来源见该目录 `SOURCE.json`。
- `probes/` 两个诊断程序源码：LGPL-2.1-or-later，见 `vendor/wine-headers/LICENSE.LGPL-2.1`。
- mscms 补丁依据 Wine 上游提交的行为编写。仓库不再分发 Wine/Proton 原始或修改后 DLL；脚本读取用户本机安装的精确版本，校验后生成 prefix 私有副本。
- 画世界 Pro、Qt、Steam、Proton 的专有/原始程序文件没有收录。本仓库不代表这些项目的官方支持。
- `src/xwintab-hardened/` 与 `dist/wintab32.dll`、`dist/XWinTabHelper.dll.so`：派生自 Graham--M/XWinTab v0.5.0（MIT），许可全文见 `src/xwintab-hardened/LICENSE-XWinTab`；`wintab.h` 保留原 LCS/Telegraphics 许可说明。其中 `dist/wintab32.dll` 是由 `WinTab.c` 用 MinGW 构建的纯 Win32 PE DLL（仅依赖 `KERNEL32.dll`/`msvcrt.dll`/`SHELL32.dll`/`USER32.dll`），**不是 Wine/Proton builtin `wintab32.dll`**；`dist/XWinTabHelper.dll.so` 为 Linux ELF helper。`src/xwintab-hardened/rebuild.sh` 保留作者本机 `LOCAL_WT` 与 `LOCAL_INC` 两处 inert fallback 路径文本（`/home/yangtim/...`），其他机器自动跳过，不属于凭据信息。
- `tools/`（`hsj_tool.py` 与三个 `.sh`）、`scripts/patch_mscms_proton.py`、`scripts/verify_mscms_ab_probe.py`、`tests/test_mscms_proton.py`、`docs/2026-12-23/`：遵循本仓根目录 MIT `LICENSE`。`tools/` 内脚本与报告中所列 sha256 逐字节对应。
- 合规边界：本仓仍**不分发任何 Wine/Proton 原始或修改后的 DLL 二进制**（包括 `mscms.dll` 与 Proton builtin `wintab32.dll`），也不分发画世界 Pro 专有文件（`hsjpro.exe`、`hsjpro_engine.dll`、`qwindows.dll` 等）、任何 `.ini`（含 `user=` 登录 token）、`shortcuts.vdf`、`user.reg` 或画稿。`mscms` 补丁由脚本从用户本机 Proton 原版生成。
