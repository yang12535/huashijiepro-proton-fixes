# 画世界 Pro · Proton 修复归档（HuashijiePro Proton Fixes）

公开记录画世界 Pro `3.4.6`（Qt `6.12.0`，Windows x64）在 Steam Proton 下的启动失败、数位板压感/「启动看脸」异常与「用久了花屏」排查、修复源码、运维工具与完整审计证据。

本仓库创建于 **2026-10-21**（记录当晚验证通过的 ICU 转发、`mscms` 桩回退、`WINE_SIMULATE_WRITECOPY=1` 与 XWinTab 压感四项基础修复，用户已在真实画布确认压感恢复），**2026-12-23** 追加新一轮大规模审计、WinTab 加固补丁、安全运维工具和当晚 Steam 无法启动问题的根因修复。

> 非官方项目：与画世界 Pro、Steam、Valve、Wine 官方无关。所有补丁仅针对明确验证过 SHA256 的版本；动手前请阅读回滚与边界说明。

## 当前推荐配置与快速导航（2026-12-23）

### 问题结论速览（严格区分证据等级）

| 问题 | 根因结论 | 证据分级 | 当前方案状态 |
| --- | --- | --- | --- |
| **1. 启动时「看脸」数位板/触控异常、笔跳点或变鼠标** | 首版原生 helper v1 把 XI1 `ListInputDevices` 迭代器的 `rem`（剩余 class **记录条数**）误当**字节数**与 `sizeof` 比较，导致真机笔 `ValuatorInfo` 被拒、`GetSelectedDevice()=NULL`；叠加 PE `wintab32.dll` v1 的全局光标同步标志竞争、`pkTime` 未来漂移与 Peek/Get 截断不一致 | 【实锤】根因与修复机制；真实画布疗效【待验证】 | 已部署 **PE `wintab32.dll` v2**（`e9e10140…`）+ **helper v4**（`e8c5382b…`） |
| **2. 用久了「软件渲染会花屏？」** | **不是软件渲染**：71 个去重会话 103/103 次画布 OpenGL 初始化全是硬件 `AMD Radeon 780M (radeonsi)` OpenGL 4.6（非 `llvmpipe`）。更指向 Wine `winex11` 与 XWayland/Mutter 之间的窗口几何/呈现状态重入风暴（`y=40↔y=0` 乒乓）叠加 Mesa `glthread` 异步分发时序 | 非软件渲染【实锤】；几何/呈现风暴与 glthread 机制【机制推断，中-高】；花屏疗效【待验证】 | `AllowOverlay=0` + 小写 `mesa_glthread=false` + 保留 `WINE_SIMULATE_WRITECOPY=1` 基线；`pc_draw_type` 保持默认 `0` |
| **3. 2026-12-23 20:12 起 Steam 点启动无法进入（当晚新发）** | 20:11 Proton Experimental 自动更新 `20261209 → 20261221` 后，旧补丁文件其实**一个都没丢**；真正原因是部署的启动项 `WINEDLLOVERRIDES=mscms=n;wintab32=n,b` **分号未加双引号**，被 Steam `/bin/sh -c` 从分号劈成两段：`mscms=n` 变成不导出的局部变量，后半段 `wintab32=n,b` 变成无关环境变量，导致 Wine 加载未打补丁的 builtin `mscms.dll` 并在 `WcsCreateIccProfile` abort | 【实锤】shell 环境探针、Wine T1/T2 对照、真实 `hsjpro.exe` 57 秒端到端复现、生产活体 `/proc` 与真机日志互证 | 作者生产 `user.reg` 已为 `hsjpro.exe` 加 `"mscms"="native"`（与 `"wintab32"="native"` 并列）兜底，`hsj_tool.py` 已修好自动加引号逻辑；**已于 21:08 经真实 Steam UI 点击（原坏 LO 未改）实测启动成功、运行约 51 分钟并实笔绘画后正常退出（`exit code 0`），wineserver 回写后 `user.reg` 兜底仍保留**（见 [附录 G 第 9 节](docs/2026-12-23/审计附录/附录G-Steam启动分号截断与mscms兜底修复.md)） |

### 规范启动项与注册表兜底

如果你在**自己机器**上配置（不要照抄历史无引号分号版本）：

```text
WINEDLLOVERRIDES="mscms=n;wintab32=n,b" WINE_SIMULATE_WRITECOPY=1 mesa_glthread=false %command%
```

同时强烈推荐在 `user.reg` 的 `[Software\\Wine\\AppDefaults\\hsjpro.exe\\DllOverrides]` 下配置注册表 override（即使 Steam 启动项被 shell 截断也有兜底；工具的 `rollback`/`reapply` 不会改动它），在该小节内确保以下两个字符串值存在（可用 `regedit` 或 Wine `reg add` 添加，不要整份覆盖 `user.reg`）：

```text
"wintab32"="native"
"mscms"="native"
```

`wintab32` 补丁二进制放入 `<prefix>/drive_c/windows/system32/`（普通文件，替换 symlink 本身）；`mscms` 补丁用本仓脚本从本机 Proton 原版本地生成，见下表。应用内数位板 API 保持 WinTab（`hsjpro.ini` 的 `[tabletInput] api = 1`）。`icuuc.dll` 转发库构建方法见下方 10-21 归档部分。

### 仓库内容导航

| 类别 | 入口 |
| --- | --- |
| **2026-12-23 总导航页** | [docs/2026-12-23/README.md](docs/2026-12-23/README.md) |
| **主报告（长文，含一页速览与恢复 SOP）** | [画世界Pro-Proton问题优化报告.md](docs/2026-12-23/画世界Pro-Proton问题优化报告.md) |
| 审计附录索引与全量 SHA256 总表 | [审计附录/README.md](docs/2026-12-23/审计附录/README.md)（附录 A–G 全部在同目录） |
| **当晚 Steam 启动失败复盘（附录 G）** | [附录G-Steam启动分号截断与mscms兜底修复.md](docs/2026-12-23/审计附录/附录G-Steam启动分号截断与mscms兜底修复.md) |
| **运维工具 4 件套（含使用边界与换机注意事项）** | [tools/README.md](tools/README.md) |
| **加固版预编译二进制（MIT XWinTab 派生）** | [dist/README.md](dist/README.md) |
| **加固版源码与重编脚本（PE v2 / helper v4）** | [src/xwintab-hardened/README.md](src/xwintab-hardened/README.md) |
| **`mscms` 本地补丁脚本（支持 Proton `20261014` 与 `20261221`）** | [scripts/README-mscms.md](scripts/README-mscms.md) |
| **隔离 A/B 复现脚本（tmpfs prefix + 私有 Xvfb）** | [scripts/verify_mscms_ab_probe.py](scripts/verify_mscms_ab_probe.py) |
| **关键证据 JSON 与原始日志摘录** | [docs/2026-12-23/evidence/README.md](docs/2026-12-23/evidence/README.md) |
| 来源与许可声明 | [NOTICE.md](NOTICE.md) |

## 快速检查与测试

```sh
# 1. 核对 5 个随仓二进制 sha256（含 10-21 ICU/XWinTab 官方版与 12-23 加固版）
sha256sum -c SHA256SUMS

# 2. 单独核对 dist/ 两个加固二进制（也可 cd dist && sha256sum -c SHA256SUMS）
(cd dist && sha256sum -c SHA256SUMS)

# 3. 运行单元测试（默认只跑不依赖外部原版 DLL 的用例）
python3 -B -m unittest discover -s tests -v

# 4. 提供本机 Proton 20261221 原版共享 mscms.dll（只读）以启用完整新版回归（8 ok, 1 skip）
MSCMS_20261221_REFERENCE="$HOME/.local/share/Steam/steamapps/common/Proton - Experimental/files/lib/wine/x86_64-windows/mscms.dll" \
python3 -B -m unittest discover -s tests -v
```

在本仓源码目录直接构建加固版二进制（只写你指定的本地输出目录）见 [src/xwintab-hardened/BUILDING.md](src/xwintab-hardened/BUILDING.md)；重建 10-21 ICU 转发库与诊断探针用 `bash scripts/build.sh`（输出到已忽略的 `build/`）。

## 脱敏、隐私与再分发边界

- **不含账号与登录凭据**：不收录任何 `hsjpro.ini`（`user=` 行是画世界登录 token）、`settings.ini`、`shortcuts.vdf`、`user.reg`、画稿 `drafts/` 或未脱敏整份大日志。所有文本与 JSON 均做过真实 token 值、JWT、`Bearer`、SteamID 与个人目录名扫描。
- **用户名与路径脱敏**：报告正文中原作者用户名已替换为 `<user>`。保留真实未脱敏个人路径字面值的只有 [src/xwintab-hardened/rebuild.sh](src/xwintab-hardened/rebuild.sh) 中两处作者本机工具链死路径回退字符串（`/home/yangtim/...`），为保持与报告一致的 `sha256` 未改动，其他机器上会自动跳过，详见 [src/xwintab-hardened/README.md](src/xwintab-hardened/README.md)；其余文本里出现该用户名的位置均只是说明脱敏规则本身的说明文字。
- **不分发 Wine/Proton 自带 DLL**：本仓不分发 Proton/Wine 的 `mscms.dll`（原始或修改后）或 builtin `wintab32.dll`；`mscms` 补丁由脚本读取你本机 Proton 精确 SHA256 的原版在本地生成。`dist/` 里的 `wintab32.dll` 是由 MIT XWinTab 源码经 MinGW 编译的独立 Win32 DLL（不是 Wine builtin），与 `XWinTabHelper.dll.so` 一起遵循 MIT 许可发布（见 `NOTICE.md` 与 `src/xwintab-hardened/LICENSE-XWinTab`）。
- **不含画世界专有程序**：不含 `hsjpro.exe`、`hsjpro_engine.dll`、`qwindows.dll` 等画世界 Pro 专有文件。`artifacts/icuuc.dll` 是原创的 ICU 导出转发定义编译产物（仅转发到系统/Proton 已有 `icu.dll` 的导出），不含微软或画世界代码。

---

## 2026-10-21 基线归档（历史快照）

> 以下为 2026-10-21 提交的原始 `README.md` 原文快照（未删改命令与当时结论），对应的当时环境为 Proton `experimental-11.0-20261014-x86_64` 与 XWinTab v0.5.0 原版方案。
> **阅读时注意三点时效差异**：① 当前推荐数位板二进制为顶部 `dist/` 的加固 v2/v4；② 当时写的 `WINEDLLOVERRIDES=mscms=n WINE_SIMULATE_WRITECOPY=1 %command%`（无分号）本身在 shell 里有效，但若你往 `WINEDLLOVERRIDES` 里用分号加第二项，务必给整个值加双引号；③ `scripts/patch_mscms.py` 只认 `20261014` 的原版 sha，若你的 Proton 是 `20261221` 请改用 `scripts/patch_mscms_proton.py`（见 [scripts/README-mscms.md](scripts/README-mscms.md)）。
> 原文中提到的「保留在原机器的诊断工作目录」与旧路径同样属于当时快照语境。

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

