# 2026-12-23 完整优化与审计归档导航

本目录收录 2026-12-23 对画世界 Pro（Steam Proton，非 Steam 快捷方式 `HuashijiePro`）的完整问题优化报告、7 篇审计/验证附录（A–G）以及可复核证据。

## 核心文档入口

| 内容 | 一句话导读 |
| --- | --- |
| [**主报告（先看这个）**](画世界Pro-Proton问题优化报告.md) | 一页速览、问题1/问题2根因与验收边界、误降级恢复 SOP（5.4）、当晚 Steam 启动失败紧急修复（8.4） |
| [**审计附录索引与全量哈希总表**](审计附录/README.md) | 各组件与工具的完整 64 位 SHA256 总表、A–G 索引与阅读口径 |
| [附录 A：原生 Helper 测试与内存安全](审计附录/附录A-原生Helper测试与内存安全验证.md) | v4 helper 的 ASan/UBSan/LSan、fuzz、协议与设备选择验证 |
| [附录 B：历史日志与触控异常时间线](审计附录/附录B-历史日志与触控异常时间线审计.md) | 历史日志时间线、压感/鼠标模式/启动异常证据梳理 |
| [附录 C：Proton/Wine/WinTab 兼容审计](审计附录/附录C-Proton-Wine-WinTab与兼容补丁审计.md) | Proton 更新/prefix 升级降级、wintab32/mscms/icuuc 兼容机制 |
| [附录 D：WinTab 与 Qt 状态机场景矩阵](审计附录/附录D-WinTab与Qt状态机场景验证报告.md) | Qt QWindowsTabletSupport harness 场景矩阵与 PE v1/v2 对照 |
| [附录 E：qwindows 渲染几何与 pc_draw_type](审计附录/附录E-qwindows渲染几何风暴与pc_draw_type审计.md) | 窗口几何乒乓、客户区刷新与 pc_draw_type 哨兵审计 |
| [附录 F：工具安全审计报告](审计附录/附录F-工具安全审计报告.md) | hsj_tool.py 安全性、回滚/重部署边界与回归验证 |
| [**附录 G：Steam 启动分号截断与 mscms 兜底修复**](审计附录/附录G-Steam启动分号截断与mscms兜底修复.md) | 20:12 启动失败根因、三组实验、user.reg 兜底与工具修复记录 |

## 配套资产（在本仓其他目录）

| 资产 | 位置 | 与报告的关系 |
| --- | --- | --- |
| 运维工具 4 件套 | [tools/README.md](../../tools/README.md) | `tools/hsj_tool.py` 与 3 个 `.sh` 与 `outputs/` 交付版逐字节一致（sha256 与报告完全一致） |
| 加固版预编译二进制 | [dist/README.md](../../dist/README.md) | `wintab32.dll`（PE v2）与 `XWinTabHelper.dll.so`（helper v4）与 `outputs/backup-20261223-153226/patched-binaries/` 逐字节一致 |
| 加固源码与重编脚本 | [src/xwintab-hardened/README.md](../../src/xwintab-hardened/README.md) | 原两处 `patched-source/` 内容相同，合并收录 11 个原始文件 + 本说明页，字节未改 |
| `mscms` 本地补丁脚本 | [scripts/README-mscms.md](../../scripts/README-mscms.md) | 新增 `patch_mscms_proton.py`（支持 `20261014` 与 `20261221`）与隔离 A/B 验证脚本 |
| 15:32 部署备份清单 | [manifest.json](backup-20261223-153226/manifest.json) | 仅 `manifest_dir` 改为 `<local-backup-dir>`，其余字节/哈希记录未动（注意其 `deployed_LaunchOptions` 为历史未加引号版本，见下文提醒） |
| 历史版本演进说明 | [history-v1-rem-bug/README.txt](backup-20261223-153226/history-v1-rem-bug/README.txt) | 原文件逐字节复制（仅说明文本，历史中间二进制未收录） |
| 兼容补丁备份目录说明 | [compat-patches-backup/README.txt](backup-20261223-153226/compat-patches-backup/README.txt) | 原文件逐字节复制；同目录 `mscms.dll` 未收录二进制，见 [未收录说明](backup-20261223-153226/compat-patches-backup/mscms.dll-未收录说明.md) |
| 关键证据 JSON 与日志摘录 | [evidence/README.md](evidence/README.md) | 从 `work/` 精选的机器可读结果与原始日志行（路径用户名脱敏） |

## 公开版与作者本地 `outputs/` 的差异说明

1. **链接**：原文中指向作者本机 `/home/<user>/.../outputs/...` 的绝对 Markdown 链接已全部改写为 GitHub 可用的仓内相对链接（保留 `#` 锚点）；`mscms.dll` 链接指向上面的「未收录说明」页。
2. **用户名脱敏**：正文中的 `yangtim`（含 `/home/...`、`Z:\home\...` 与日志转义双反斜杠形式）统一替换为 `<user>`。
3. **`work/...` 行内代码路径**：报告保留原写作口径，其中 `` `work/...` `` 行内代码是作者本机中间测试/审计目录路径，**未随仓上传**；关键结果已精选到 [evidence/](evidence/README.md)，大量测试日志原文已经直接内嵌在对应附录正文的代码块里。
4. **历史快照语境**：报告与附录保留 2026-12-23 当晚写给作者本人的口语和即时状态（例如「你正在玩 AppID `2289650`」「`/home` 只剩 2.7 GB 可用」「20:11:46 你两次点启动」）。这些是当时真实现场记录，不是所有读者机器的通用状态——例如你自己的磁盘空间请用 `df -h` 判断。
5. **不要照抄历史 `deployed_LaunchOptions`**：归档 `manifest.json` 记录的是 15:32 部署时刻写入的未加引号 `WINEDLLOVERRIDES=mscms=n;wintab32=n,b ...`，它正是 20:12 启动失败的诱因。作者机器现在靠 `user.reg` 的 `"mscms"="native"` 兜底可以直接启动；其他读者自行配置时请用带双引号的规范 LO，见 [tools/README.md](../../tools/README.md)。
6. **未收录内容**：不含任何 `hsjpro.ini` / `settings.ini`（含登录 `user=` token）、`user.reg`、`shortcuts.vdf`、画稿 `drafts/`、画世界专有程序/DLL（`hsjpro.exe`、`hsjpro_engine.dll`、`qwindows.dll` 等）、Wine/Proton 原始或修改后的 `mscms.dll` 与 `wintab32.dll`、以及有已知缺陷的历史中间版本二进制。
