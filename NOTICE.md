# 来源与许可

- 本仓库原创脚本、ICU 转发定义/二进制及文档：MIT，见 `LICENSE`。
- `vendor/XWinTab/`：Graham--M/XWinTab，MIT，见该目录 `LICENSE`。源代码完整保留于 commit `ce23c85b14d1adece10880112ce91fbf46a10ae3`，tag `v0.5.0`；`release/` 的两文件来自同 tag 官方 ZIP，未改动。原始 `src/wintab.h` 自带 LCS/Telegraphics 许可说明，完整保留。
- `vendor/wine-headers/`：Wine 项目 `wintab.h`、`pktdef.h`，LGPL-2.1-or-later，保留版权头和 `LICENSE.LGPL-2.1`。内容与 Wine commit `840a939ee526137639665ff5f587224d6a36403f` 精确匹配，来源见该目录 `SOURCE.json`。
- `probes/` 两个诊断程序源码：LGPL-2.1-or-later，见 `vendor/wine-headers/LICENSE.LGPL-2.1`。
- mscms 补丁依据 Wine 上游提交的行为编写。仓库不再分发 Wine/Proton 原始或修改后 DLL；脚本读取用户本机安装的精确版本，校验后生成 prefix 私有副本。
- 画世界 Pro、Qt、Steam、Proton 的专有/原始程序文件没有收录。本仓库不代表这些项目的官方支持。
