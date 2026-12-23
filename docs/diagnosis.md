# 诊断与验收记录

> **2026-12-23 更新提示**：本篇为 2026-10-21 基线归档原文，哈希与命令对应 `experimental-11.0-20261014-x86_64` 与 XWinTab v0.5.0 原版方案。最新推荐配置（加固 PE v2 / helper v4、`user.reg` `mscms=native` 与 `wintab32=native` 兜底、启动项 `WINEDLLOVERRIDES` 含分号时必须写成 `WINEDLLOVERRIDES="mscms=n;wintab32=n,b"`、支持 `20261221` 的 `mscms` 本地补丁脚本）请以 [2026-12-23 优化报告](2026-12-23/画世界Pro-Proton问题优化报告.md)、[tools/README.md](../tools/README.md) 与 [scripts/README-mscms.md](../scripts/README-mscms.md) 为准。任何写入操作前先保存画稿、退出画世界；涉及 Steam 启动项/VDF 修改必须先完全退出 Steam。

2026-10-20 至 2026-10-21，先修复启动，再定位真实压感。没有通过替换系统 Wacom 驱动解决这个应用问题。

## 启动

- Qt 平台插件报无法初始化，实际依赖链中缺少 `icuuc.dll` 的 20 项导出。程序目录增加 ICU 转发 DLL 后继续启动。
- 随后触发 Wine 未实现的 `mscms.WcsCreateIccProfile`。仅当前 prefix 中让函数返回 NULL，对应 Wine 上游为 Qt 6.12 添加的回退行为。
- 再触发 V8 `Check failed: 0x04 == old_protection`。`WINE_SIMULATE_WRITECOPY=1` 后进入应用首页/画布。
- 当时通过 Steam 打开的画世界可以使用；之后继续诊断无真实压感。

## 压感

| 层次/模式 | 结果 |
| --- | --- |
| Wacom → Wayland → XWayland | 1320 个压力样本，506 个不同数值，范围 0 至 65502 |
| 原 Wine WinTab，普通窗口 | 有变化压力 |
| 原 Wine WinTab，消息窗口（Qt 模式） | 上下文返回成功，但零压力包 |
| XWinTab，普通窗口和消息窗口 | 两种模式都收到变化压力，用户分别确认 |
| 画世界画布，WinTab + XWinTab | 用户以相近速度轻压/重压，明确确认真实压感正常；进程映射也确认载入兼容库与 helper |

Qt 使用 `HWND_MESSAGE` 隐藏窗口接收 WinTab 消息。当前 Wine 的窗口路径不给这类窗口建立普通 X11 window；WinTab 绑定 X11 窗口时失败，但 `WTOpen` 仍返回上下文。应用日志因此会显示 `activeApi=1 success=true`，实际却收不到笔事件。

XWinTab 建立独立 XCB/XInput 连接，并把事件送到目标 HWND。无需 Qt 接收窗口有普通 X11 window，实际对照测试验证了这条路径。

## 未解决或未验证的边界

- 切换期间一次 Steam 启动发生 `tcache_thread_shutdown(): unaligned tcache chunk detected`，原因尚未定位，不能宣称这一异常已经修复。
- 随后 detached Proton 启动保持运行并完成画布压感验收。为保留当前画布，没有再重启验证后续 Steam 启动。
- 用户后续截图中出现压感对照窗口无响应；归档时现场进程和 X11 窗口检查已经没有该诊断窗口。画世界画布进程仍在运行。这不构成长时间稳定性验收。
- 倾斜、橡皮擦、多板卡及长时间稳定性没有验证。XWinTab 上游将项目标为实验性。

诊断程序仅保留源码，不自动启动。需要手动测试时使用同一 prefix 的 Proton `runinprefix`；用完正常关闭窗口并确认进程退出，避免遗留窗口或诊断日志。

## 上游来源

- [Wine 对 Qt 6.12 的颜色 API 修复](https://github.com/wine-mirror/wine/commit/6bf850b5815f3339ee306e8550aa2427f80e5849)
- [Qt 6.12.0 WinTab 代码](https://github.com/qt/qtbase/blob/6.12.0/src/plugins/platforms/windows/qwindowstabletsupport.cpp)
- [Qt 6.12.0 DummyWindow 创建](https://github.com/qt/qtbase/blob/6.12.0/src/plugins/platforms/windows/qwindowscontext.cpp)
- [Wine X11 WinTab 实现](https://github.com/ValveSoftware/wine/blob/bleeding-edge/dlls/winex11.drv/wintab.c)（分支链接会变化）
- [XWinTab v0.5.0 release](https://github.com/Graham--M/XWinTab/releases/tag/v0.5.0)
