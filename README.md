# 画世界 Pro · Proton 修复归档

保留 2026-10-20 至 2026-10-21 在 Ubuntu Wayland 上完成的画世界 Pro 启动和真实压感修复，包含源码、已验证兼容库、版本哈希、诊断程序和回滚说明。

**实际验收：用户已在画世界画布中确认真实压感恢复。** 这不是仅凭“WinTab 初始化成功”作出的结论。倾斜、橡皮擦、多设备和长时间稳定性未验收。

## 验证环境

| 项目 | 当时版本 |
| --- | --- |
| 应用 | 画世界 Pro 3.4.6，build 463，Windows x64，Qt 6.12.0 |
| 兼容层 | Proton Experimental `experimental-11.0-20261014-x86_64` |
| 桌面 | Ubuntu 24.04.5，GNOME Wayland；应用经 winex11.drv / XWayland |
| 数位板 | Wacom One by Wacom S CTL-472，USB `056a:037a`，系统原生驱动 |
| WinTab 替代库 | XWinTab v0.5.0，commit `ce23c85b14d1adece10880112ce91fbf46a10ae3` |

## 四项修复

1. **缺少 `icuuc.dll`**：应用目录增加只做导出转发的 DLL，调用 Proton 已有的 `icu.dll`。保留 20 项导出定义和现场二进制。
2. **Qt 调用 `WcsCreateIccProfile` 导致启动中止**：当前 prefix 的 `mscms.dll` 中，此未实现函数返回 NULL，让 Qt 使用原有 ICC 回退路径。行为参照 [Wine 上游修复](https://github.com/wine-mirror/wine/commit/6bf850b5815f3339ee306e8550aa2427f80e5849)。补丁只接受已验证的原 DLL 哈希，不改共享 Proton 文件。
3. **V8 `0x04 == old_protection` 断言**：启动设置 `WINE_SIMULATE_WRITECOPY=1`。
4. **只有速度模拟、没有真实压感**：Qt 的 WinTab 接收窗口是消息窗口；Wine 原 WinTab 在这种窗口里收不到笔事件。当前 prefix 中安装 XWinTab 两个文件，并为 `hsjpro.exe` 单独启用 `wintab32=native`，应用内选择 WinTab。

当前 Steam 启动选项：

```text
WINEDLLOVERRIDES=mscms=n WINE_SIMULATE_WRITECOPY=1 %command%
```

`wintab32` 使用应用专用注册表 override，已持久保存，不必再加压感启动参数。

## 内容

- [安装步骤](docs/install.md)：恢复相同环境时使用，所有写入都需先正常退出画世界。
- [诊断与验收](docs/diagnosis.md)：压力对照结果、尚未解决的异常及验证边界。
- [回滚](docs/rollback.md)：分别回滚启动与压感修复，保留画稿与后来修改的偏好。
- `validated-state.json`：移除用户目录、账号数据和 PID 的版本/哈希/验收记录。
- `src/`、`scripts/`：ICU 导出源码、构建命令、带哈希保护的 mscms 补丁。
- `probes/`：WinTab 信息和普通窗口/消息窗口对照程序源码。
- `artifacts/icuuc.dll`：现场已验证的 ICU 转发库。
- `vendor/XWinTab/`：固定版本原源码、MIT 许可、官方 release 两个二进制。
- `vendor/wine-headers/`：诊断用 Wine 头文件、来源和 LGPL 许可。

没有收录画世界安装包/专有程序 DLL、整个 Wine prefix、原始 INI/VDF、账号资料、画稿、截图和原始日志。原 Wine DLL 备份继续保留在原机器的诊断工作目录；仓库通过原哈希和重建方法保留修复。

## 构建与检查

需要 Python 3、Bash、MinGW x86-64 GCC；构建不会启动诊断程序或改动应用。

```sh
bash scripts/build.sh
sha256sum -c SHA256SUMS
python3 -m unittest discover -s tests -v
```

完整补丁作用域/恢复测试需显式提供只读参考 DLL：

```sh
MSCMS_REFERENCE='/path/to/the/tested/original/mscms.dll' python3 -m unittest discover -s tests -v
```

测试只在临时目录中操作原文件的副本。重建 ICU DLL 去除了 PE 时间戳，所以哈希可能与保留的现场构建不同；20 项转发导出一致。XWinTab 官方 release 未改动，SHA256 见 `SHA256SUMS`。

应用或 Proton 升级后应重新检查；不要将针对这一版本的二进制补丁直接套用到未知版本。
