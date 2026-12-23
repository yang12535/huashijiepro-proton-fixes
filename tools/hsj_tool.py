#!/usr/bin/env python3
# -*- coding: utf-8 -*-
"""画世界 Pro (Steam Proton) 安全维护与回滚核心工具。
所有修改均先备份、失败关闭、字段级原子写，不整份覆盖 INI / shortcuts.vdf。
环境变量（仅测试用）：HSJ_TOOL_PREFIX / HSJ_TOOL_COMPATDATA / HSJ_TOOL_SHORTCUTS_VDF /
HSJ_TOOL_STATE_DIR / HSJ_TOOL_BACKUP_ROOT / HSJ_TOOL_MANIFEST
"""
import copy
import gzip
import hashlib
import io
import json
import os
import re
import shutil
import stat
import struct
import subprocess
import sys
import tarfile
import tempfile
import time
from pathlib import Path

HOME = Path.home()
TARGET_APPID_SIGNED = -223545039
TARGET_APP_NAME = "HuashijiePro"

COMPATDATA = Path(os.environ.get("HSJ_TOOL_COMPATDATA", str(HOME / ".local/share/Steam/steamapps/compatdata/4071422257")))
PFX = Path(os.environ.get("HSJ_TOOL_PREFIX", str(COMPATDATA / "pfx")))
SHORTCUTS_VDF = Path(os.environ.get("HSJ_TOOL_SHORTCUTS_VDF", str(HOME / ".local/share/Steam/userdata/1020264375/config/shortcuts.vdf")))
STATE_DIR = Path(os.environ.get("HSJ_TOOL_STATE_DIR", str(HOME / ".local/share/huashijie-pro-tools")))
BACKUP_ROOT = Path(os.environ.get("HSJ_TOOL_BACKUP_ROOT", str(Path(__file__).resolve().parent)))

APP_LOCAL_DIR = PFX / "drive_c/users/steamuser/AppData/Local/HuashijiePro"
CONFIG_DIR = APP_LOCAL_DIR / "config"
HSJPRO_INI = CONFIG_DIR / "hsjpro.ini"
SETTINGS_INI = CONFIG_DIR / "settings.ini"
WT_DLL = PFX / "drive_c/windows/system32/wintab32.dll"
HELPER_SO = PFX / "drive_c/windows/system32/XWinTabHelper.dll.so"
LOG_DIR = APP_LOCAL_DIR / "log"
XWINTAB_LOG = PFX / "drive_c/users/steamuser/XWinTabLog.txt"
PROTON_DIR = HOME / ".local/share/Steam/steamapps/common/Proton - Experimental"
PROTON_ACF = HOME / ".local/share/Steam/steamapps/appmanifest_1493710.acf"
STEAM_CONSOLE_LOG = HOME / ".local/share/Steam/logs/console-linux.txt"

SENTINEL_NAMES = [
    "pc_draw_type_1", "pc_draw_type_1.txt",
    "pc_draw_type_2", "pc_draw_type_2.txt",
    "pc_draw_type_3", "pc_draw_type_3.txt",
]


def sha256_bytes(b: bytes) -> str:
    return hashlib.sha256(b).hexdigest()


def sha256_file(p: Path) -> str:
    h = hashlib.sha256()
    with open(p, "rb") as f:
        for chunk in iter(lambda: f.read(1024 * 1024), b""):
            h.update(chunk)
    return h.hexdigest()


def now_stamp() -> str:
    return time.strftime("%Y%m%d-%H%M%S")


def ensure_state_dir() -> Path:
    STATE_DIR.mkdir(parents=True, exist_ok=True, mode=0o700)
    try:
        STATE_DIR.chmod(0o700)
    except OSError:
        pass
    return STATE_DIR


# ---------------- 进程检查 ----------------

def _proc_comm(pid: int) -> str:
    try:
        return Path(f"/proc/{pid}/comm").read_text().strip()
    except Exception:
        return ""


def steam_running() -> list[int]:
    pids = []
    my_pid = os.getpid()
    for entry in Path("/proc").iterdir():
        if not entry.name.isdigit():
            continue
        pid = int(entry.name)
        if pid == my_pid:
            continue
        comm = _proc_comm(pid)
        if comm in ("steam", "steam.exe"):
            pids.append(pid)
            continue
        try:
            cmd = Path(f"/proc/{pid}/cmdline").read_bytes().replace(b"\x00", b" ").decode("utf-8", "replace")
            if "steam.sh" in cmd and "bash" in cmd and pid != my_pid:
                pids.append(pid)
        except Exception:
            pass
    return sorted(set(pids))


def app_running() -> list[int]:
    pids = []
    my_pid = os.getpid()
    for entry in Path("/proc").iterdir():
        if not entry.name.isdigit():
            continue
        pid = int(entry.name)
        if pid == my_pid:
            continue
        comm = _proc_comm(pid)
        if comm == "hsjpro.exe":
            pids.append(pid)
            continue
        try:
            cmd = (entry / "cmdline").read_bytes().lower()
        except Exception:
            cmd = b""
        if b"hsjpro" not in cmd and comm != "Mb108UiThread":
            continue
        mapped = False
        try:
            for ln in (entry / "maps").read_text(errors="replace").splitlines():
                if "hsjpro.exe" in ln.lower():
                    mapped = True
                    break
        except Exception:
            pass
        if not mapped:
            try:
                if os.readlink(entry / "exe").lower().endswith("hsjpro.exe"):
                    mapped = True
            except Exception:
                pass
        if mapped:
            pids.append(pid)
    return sorted(set(pids))


def prefix_wineservers() -> list[int]:
    pids = []
    pfx_s = str(PFX)
    cd_s = str(COMPATDATA)
    for entry in Path("/proc").iterdir():
        if not entry.name.isdigit():
            continue
        pid = int(entry.name)
        comm = _proc_comm(pid)
        if not comm.startswith("wineserver"):
            continue
        try:
            env = Path(f"/proc/{pid}/environ").read_bytes().decode("utf-8", "replace")
            if pfx_s in env or cd_s in env:
                pids.append(pid)
        except Exception:
            pass
    return sorted(pids)


def require_steam_closed():
    pids = steam_running()
    if pids:
        raise SystemExit(f"[拒绝执行] 检测到 Steam 正在运行 (PID: {pids})。请先在 Steam 托盘图标右键「退出」完全关闭 Steam，再重试（否则 Steam 退出时会把内存中的旧 shortcuts.vdf 写回覆盖本次修改）。")


def require_app_closed(check_wineserver=False):
    pids = app_running()
    if pids:
        raise SystemExit(f"[拒绝执行] 检测到画世界 hsjpro.exe 正在运行 (PID: {pids})。请先正常关闭画世界再重试。")
    if check_wineserver:
        ws = prefix_wineservers()
        if ws:
            raise SystemExit(f"[拒绝执行] 检测到目标 prefix 的 wineserver 仍在运行 (PID: {ws})，说明 prefix 内仍有 Wine 进程未退出。请稍等或确认关闭后重试。")


# ---------------- 二进制 VDF 读写（失败关闭） ----------------

def vdf_parse(data: bytes, pos: int = 0):
    out = {}
    while pos < len(data):
        t = data[pos]
        pos += 1
        if t == 8:
            return out, pos
        end = data.index(b"\x00", pos)
        key = data[pos:end].decode("utf-8")
        pos = end + 1
        if key in out:
            raise ValueError(f"duplicate key in VDF: {key!r}")
        if t == 0:
            val, pos = vdf_parse(data, pos)
        elif t == 1:
            end = data.index(b"\x00", pos)
            val = data[pos:end].decode("utf-8")
            pos = end + 1
        elif t == 2:
            val = struct.unpack_from("<i", data, pos)[0]
            pos += 4
        elif t == 7:
            val = struct.unpack_from("<Q", data, pos)[0]
            pos += 8
        else:
            raise ValueError(f"unsupported VDF field type {t} for key {key!r}")
        out[key] = (t, val)
    raise ValueError("truncated VDF (no closing 0x08)")


def vdf_serialize(d: dict) -> bytes:
    out = bytearray()
    for k, (t, v) in d.items():
        out.append(t)
        out += k.encode("utf-8") + b"\x00"
        if t == 0:
            out += vdf_serialize(v)
        elif t == 1:
            out += v.encode("utf-8") + b"\x00"
        elif t == 2:
            out += struct.pack("<i", v)
        elif t == 7:
            out += struct.pack("<Q", v)
        else:
            raise ValueError(f"cannot serialize type {t}")
    out.append(8)
    return bytes(out)


class ShortcutsDoc:
    def __init__(self, data: bytes):
        self.raw = data
        self.root, end = vdf_parse(data, 0)
        if end != len(data) or list(self.root.keys()) != ["shortcuts"]:
            raise ValueError("unexpected shortcuts.vdf structure")
        sc = self.root["shortcuts"][1]
        if not isinstance(sc, dict):
            raise ValueError("shortcuts field is not a dict")
        if vdf_serialize(self.root) != data:
            raise ValueError("shortcuts.vdf round-trip is not byte-identical; refusing to edit")
        matches = []
        for k, (_t, v) in sc.items():
            name = v.get("AppName", (1, ""))[1]
            appid = v.get("appid", (2, 0))[1]
            if name == TARGET_APP_NAME or appid == TARGET_APPID_SIGNED:
                matches.append(k)
        if len(matches) != 1:
            raise ValueError(f"expected exactly 1 HuashijiePro shortcut, found {matches}")
        self.target_key = matches[0]
        self.t = sc[self.target_key][1]

    def serialize(self) -> bytes:
        return vdf_serialize(self.root)


def load_shortcuts() -> ShortcutsDoc:
    if not SHORTCUTS_VDF.exists():
        raise SystemExit(f"[错误] 找不到 {SHORTCUTS_VDF}")
    try:
        return ShortcutsDoc(SHORTCUTS_VDF.read_bytes())
    except Exception as e:
        raise SystemExit(f"[拒绝执行] shortcuts.vdf 解析/字节回环校验失败，未做任何修改：{e}")


def atomic_write_bytes(path: Path, data: bytes, mode: int | None = None):
    path = Path(path)
    st = path.stat() if path.exists() else None
    if mode is None:
        mode = stat.S_IMODE(st.st_mode) if st else 0o664
    fd, tmpname = tempfile.mkstemp(dir=str(path.parent), prefix=f".{path.name}.tmp.")
    try:
        with os.fdopen(fd, "wb") as f:
            f.write(data)
            f.flush()
            os.fsync(f.fileno())
        os.chmod(tmpname, mode)
        os.replace(tmpname, path)
    finally:
        if os.path.exists(tmpname):
            os.unlink(tmpname)


def backup_shortcuts(reason: str) -> Path:
    ensure_state_dir()
    bdir = STATE_DIR / "backups"
    bdir.mkdir(parents=True, exist_ok=True)
    dst = bdir / f"shortcuts-{now_stamp()}-{reason}-{os.getpid()}.vdf"
    shutil.copy2(SHORTCUTS_VDF, dst)
    # Keep latest 30 backups in this dedicated directory only
    old = sorted(bdir.glob("shortcuts-*.vdf"), key=lambda p: p.stat().st_mtime, reverse=True)
    for p in old[30:]:
        try:
            p.unlink()
        except OSError:
            pass
    return dst


def diff_shortcuts_only(doc_before: ShortcutsDoc, doc_after: ShortcutsDoc, allowed_top_fields: set[str]):
    a_sc = doc_before.root["shortcuts"][1]
    b_sc = doc_after.root["shortcuts"][1]
    if list(a_sc.keys()) != list(b_sc.keys()):
        raise ValueError("shortcut keys changed unexpectedly")
    for k in a_sc:
        if k == doc_before.target_key:
            continue
        if vdf_serialize({k: a_sc[k]}) != vdf_serialize({k: b_sc[k]}):
            raise ValueError(f"non-target shortcut {k!r} would change; aborting")
    ta, tb = a_sc[doc_before.target_key][1], b_sc[doc_before.target_key][1]
    added = set(tb.keys()) - set(ta.keys())
    if not (set(ta.keys()) <= set(tb.keys()) and added <= allowed_top_fields and [k for k in tb if k in ta] == list(ta.keys())):
        raise ValueError("target shortcut field list changed unexpectedly; aborting")
    for fk in ta:
        if fk in allowed_top_fields:
            continue
        if ta[fk] != tb[fk]:
            raise ValueError(f"unexpected target field change {fk!r}; aborting")


_LAUNCH_TOKEN_RE = re.compile(r"""(?:[^\s"']+|"[^"]*"|'[^']*')+""")


def get_launch_tokens(launch_options: str) -> list[str]:
    return _LAUNCH_TOKEN_RE.findall(launch_options)


def _is_cmd_token(t: str) -> bool:
    return "%command%" in t and t.strip("\"'") == "%command%"


def set_env_token(tokens: list[str], name: str, value: str | None) -> list[str]:
    prefix = name + "="
    out = list(tokens)
    cmd_idx = next((i for i, t in enumerate(out) if _is_cmd_token(t)), len(out))
    matches = [i for i in range(cmd_idx) if out[i].lstrip("\"'").startswith(prefix)]
    if value is None:
        for i in reversed(matches):
            del out[i]
        return out
    item = f"{name}=" + ('"' + value.replace("\\", "\\\\").replace('"', '\\"').replace("$", "\\$").replace("`", "\\`") + '"' if re.search(r'[^A-Za-z0-9_.,:+=-]', value) else value)
    if matches:
        out[matches[0]] = item
        for i in reversed(matches[1:]):
            del out[i]
        return out
    insert_at = 0
    while insert_at < cmd_idx:
        s = out[insert_at].lstrip("\"'")
        if not re.match(r"^[A-Za-z_][A-Za-z0-9_]*=", s):
            break
        insert_at += 1
    out.insert(insert_at, item)
    return out


def parse_winedlloverrides(val: str) -> dict[str, str]:
    out = {}
    # Wine accepts ';' between dll specs; also tolerate whitespace between full dll=... specs.
    parts = []
    for chunk in val.split(";"):
        parts.extend(chunk.split())
    for p in parts:
        if "=" in p:
            dll = p.split("=", 1)[0].strip().lower()
            if dll:
                out[dll] = p
    return out


def format_winedlloverrides(dmap: dict[str, str]) -> str:
    vals = []
    for k, v in dmap.items():
        if not v.lower().startswith(k.lower() + "="):
            raise ValueError(f"invalid WINEDLLOVERRIDES entry for {k}: {v!r}")
        vals.append(v)
    return ";".join(vals)


def set_winedlloverride_spec(tokens: list[str], dll: str, spec: str | None) -> list[str]:
    cur_val = get_env_value(tokens, "WINEDLLOVERRIDES") or ""
    dmap = parse_winedlloverrides(cur_val)
    dll_l = dll.lower()
    if spec is None:
        dmap.pop(dll_l, None)
    else:
        norm = spec if "=" in spec else f"{dll_l}={spec}"
        if norm.split("=", 1)[0].strip().lower() != dll_l:
            raise SystemExit(f"spec dll mismatch: {dll} vs {spec}")
        dmap[dll_l] = norm
    if not dmap:
        return set_env_token(tokens, "WINEDLLOVERRIDES", None)
    return set_env_token(tokens, "WINEDLLOVERRIDES", format_winedlloverrides(dmap))


def get_env_value(tokens: list[str], name: str) -> str | None:
    prefix = name + "="
    val = None
    for t in tokens:
        if _is_cmd_token(t):
            break
        s = t.strip("\"'")
        if s.startswith(prefix):
            val = s[len(prefix):].strip("\"'")
    return val


def update_shortcut(launch_options: str | None = None, allow_overlay: int | None = None,
                    reason: str = "update", check_steam: bool = True):
    if check_steam:
        require_steam_closed()
    before = load_shortcuts()
    after = copy.deepcopy(before)
    t = after.t
    changed_fields = set()
    if launch_options is not None:
        cur_lo = t.get("LaunchOptions", (1, ""))[1]
        if launch_options == cur_lo and "LaunchOptions" in t:
            print("[无需修改] LaunchOptions 已是目标值。")
        else:
            t["LaunchOptions"] = (1, launch_options)
            changed_fields.add("LaunchOptions")
    if allow_overlay is not None:
        if allow_overlay not in (0, 1):
            raise SystemExit("AllowOverlay must be 0 or 1")
        cur_ov = t.get("AllowOverlay", (2, 1))[1]
        if allow_overlay == cur_ov and "AllowOverlay" in t:
            print("[无需修改] AllowOverlay 已是目标值。")
        else:
            t["AllowOverlay"] = (2, allow_overlay)
            changed_fields.add("AllowOverlay")
    if not changed_fields:
        return False
    new_bytes = after.serialize()
    reparsed = ShortcutsDoc(new_bytes)
    try:
        diff_shortcuts_only(before, reparsed, changed_fields)
    except ValueError as e:
        raise SystemExit(f"[拒绝执行] 字段变更校验未通过，未写入文件：{e}")
    if reparsed.t.get("LaunchOptions", (1, ""))[1] != t.get("LaunchOptions", (1, ""))[1] or reparsed.t.get("AllowOverlay", (2, 1))[1] != t.get("AllowOverlay", (2, 1))[1]:
        raise SystemExit("[拒绝执行] 内存序列化结果与目标字段不一致，未写入文件。")
    bkp = backup_shortcuts(reason)
    atomic_write_bytes(SHORTCUTS_VDF, new_bytes)
    verify = load_shortcuts()
    if verify.t.get("LaunchOptions", (1, ""))[1] != t.get("LaunchOptions", (1, ""))[1] or verify.t.get("AllowOverlay", (2, 1))[1] != t.get("AllowOverlay", (2, 1))[1]:
        raise SystemExit("[错误] shortcuts.vdf 写入后回读校验失败，请检查改前备份。")
    shown_lo = redact_bytes(verify.t.get('LaunchOptions', (1, ''))[1].encode('utf-8')).decode('utf-8', 'replace')
    print(f"[完成] shortcuts.vdf 已原子更新（仅改 {sorted(changed_fields)}）。改前备份：{bkp}")
    print(f"  新 LaunchOptions = {shown_lo!r}")
    print(f"  新 AllowOverlay  = {verify.t.get('AllowOverlay', (2, None))[1]}")
    return True


# ---------------- pc_draw_type 空哨兵 ----------------

def get_current_draw_type() -> int:
    for n in (1, 2, 3):
        for ext in ("", ".txt"):
            p = APP_LOCAL_DIR / f"pc_draw_type_{n}{ext}"
            if p.exists() or p.is_symlink():
                return n
    return 0


def set_draw_type(n: int):
    if n not in (0, 1, 2, 3):
        raise SystemExit("draw_type 只能是 0/1/2/3（0=默认关闭额外同步，2=ByRegion+Flush，3=全局Barrier+Flush，1=glFinish）")
    require_steam_closed()
    require_app_closed(check_wineserver=True)
    APP_LOCAL_DIR.mkdir(parents=True, exist_ok=True)
    state = load_state()
    managed = set(state.get("managed_sentinels", []))
    # Check non-empty sentinels before removing anything
    to_remove = []
    for name in SENTINEL_NAMES:
        p = APP_LOCAL_DIR / name
        if not p.exists() and not p.is_symlink():
            continue
        if p.is_symlink() or not p.is_file():
            raise SystemExit(f"[拒绝删除] {p} 不是普通文件（或为符号链接），保留不动，请手动检查。")
        if p.stat().st_size != 0:
            if name in managed:
                raise SystemExit(f"[拒绝删除] 我们管理的哨兵 {p} 现在非空，保留不动，请手动检查。")
            raise SystemExit(f"[发现非空哨兵] {p} 不是本次工具创建的空文件，为防误删您的文件未做任何改动。请先手动检查/移走它。")
        target_n = int(name[len("pc_draw_type_"):].split(".")[0])
        if target_n != n:
            to_remove.append(p)
    removed = []
    for p in to_remove:
        p.unlink()
        removed.append(str(p))
    target_created = []
    if n in (1, 2, 3):
        target_name = f"pc_draw_type_{n}.txt"
        p = APP_LOCAL_DIR / target_name
        if not p.exists():
            atomic_write_bytes(p, b"", mode=0o664)
            target_created.append(str(p))
    managed.update(str(APP_LOCAL_DIR / name) for name in SENTINEL_NAMES)
    state["managed_sentinels"] = sorted(managed)
    save_state(state)
    print(f"[完成] pc_draw_type = {n}（当前日志验证关键字：opengl pc_draw_type={n}）。目录：{APP_LOCAL_DIR}")
    if removed:
        print(f"  移除空哨兵 {len(removed)} 个。")


# ---------------- 状态与 manifest 定位 ----------------

def state_file() -> Path:
    return ensure_state_dir() / "state.json"


def load_state() -> dict:
    p = state_file()
    if p.exists():
        try:
            return json.loads(p.read_text())
        except Exception:
            return {}
    return {}


def save_state(s: dict):
    atomic_write_bytes(state_file(), (json.dumps(s, ensure_ascii=False, indent=2) + "\n").encode("utf-8"))


def _read_manifest_file(p: Path) -> tuple[Path, dict]:
    try:
        data = json.loads(p.read_text(encoding="utf-8"))
    except Exception as e:
        raise SystemExit(f"[错误] 无法读取 manifest {p}: {e}")
    if not isinstance(data, dict):
        raise SystemExit(f"[错误] manifest 不是 JSON 对象: {p}")
    if "manifest_path" in data and "backups" not in data:
        rp = Path(data["manifest_path"]).expanduser()
        if not rp.is_absolute():
            rp = (p.parent / rp).resolve()
        if not rp.is_file():
            raise SystemExit(f"[错误] manifest 指针指向的文件不存在：{rp}（指针 {p}）")
        try:
            real = json.loads(rp.read_text(encoding="utf-8"))
        except Exception as e:
            raise SystemExit(f"[错误] 无法读取指针目标 manifest {rp}: {e}")
        return rp, real
    return p, data


def find_manifest(explicit: str | None = None) -> tuple[Path, dict]:
    if explicit:
        p = Path(explicit).expanduser()
        if not p.is_file():
            raise SystemExit(f"[错误] 显式指定的 manifest 不存在：{p}")
        return _read_manifest_file(p)
    env_m = os.environ.get("HSJ_TOOL_MANIFEST")
    if env_m:
        p = Path(env_m).expanduser()
        if not p.is_file():
            raise SystemExit(f"[错误] HSJ_TOOL_MANIFEST 指定的 manifest 不存在：{p}")
        return _read_manifest_file(p)
    candidates = [STATE_DIR / "latest-manifest.json"]
    for d in sorted(BACKUP_ROOT.glob("backup-*"), reverse=True):
        candidates.append(d / "manifest.json")
    for p in candidates:
        if p.is_file():
            return _read_manifest_file(p)
    raise SystemExit("[错误] 找不到部署 manifest（backup-*/manifest.json 或 state 目录 latest-manifest.json）。")


# ---------------- 字节安全 INI 行级修改 ----------------

def _iter_ini_lines(raw: bytes) -> list[tuple[bytes, bytes]]:
    out = []
    pos = 0
    for m in re.finditer(rb"\r\n|\r|\n", raw):
        out.append((raw[pos:m.start()], m.group(0)))
        pos = m.end()
    if pos < len(raw):
        out.append((raw[pos:], b""))
    return out


def _ini_api_info(raw: bytes) -> tuple[list[tuple[int, str]], int | None]:
    entries = _iter_ini_lines(raw)
    in_sec = False
    header_idx = None
    matches = []
    for idx, (content, _ending) in enumerate(entries):
        s = content.strip()
        if idx == 0 and s.startswith(b"\xef\xbb\xbf"):
            s = s[3:].lstrip()
        if s.startswith(b"[") and s.endswith(b"]"):
            in_sec = (s.lower() == b"[tabletinput]")
            if in_sec:
                header_idx = idx
            continue
        if in_sec and b"=" in s and not s.startswith((b"#", b";")):
            k, v = s.split(b"=", 1)
            if k.strip().lower() == b"api":
                matches.append((idx, v.strip().decode("ascii", "replace")))
    return matches, header_idx


def read_ini_api() -> str | None:
    if not HSJPRO_INI.exists():
        return None
    matches, _ = _ini_api_info(HSJPRO_INI.read_bytes())
    return matches[-1][1] if matches else None


def set_ini_api(target_val: str, prechecked: bool = False):
    target_str = str(target_val).strip()
    if target_str == "0" or not re.fullmatch(r"[0-9]+", target_str):
        raise SystemExit("[拒绝执行] 本补丁要求 hsjpro.ini api 为正整数（必须保持 1），拒绝设为 0 或非法值。")
    if not prechecked:
        require_app_closed(check_wineserver=True)
    if not HSJPRO_INI.exists():
        raise SystemExit(f"[错误] 找不到 {HSJPRO_INI}")
    raw = HSJPRO_INI.read_bytes()
    entries = _iter_ini_lines(raw)
    matches, header_idx = _ini_api_info(raw)
    nl = b"\r\n" if b"\r\n" in raw else b"\n"
    target_line = f"api={target_str}".encode("ascii")
    if matches:
        out = []
        match_idx_map = dict(matches)
        first_idx = matches[0][0]
        for idx, (content, ending) in enumerate(entries):
            if idx in match_idx_map:
                if idx == first_idx:
                    out.append(target_line + ending)
            else:
                out.append(content + ending)
    elif header_idx is not None:
        out = []
        for idx, (content, ending) in enumerate(entries):
            out.append(content + ending)
            if idx == header_idx:
                out.append(target_line + nl)
    else:
        out = [content + ending for content, ending in entries]
        if raw and not raw.endswith((b"\n", b"\r")):
            out[-1] = entries[-1][0] + nl
        out.append(b"[tabletInput]" + nl)
        out.append(target_line + nl)
    new_raw = b"".join(out)
    old_user = [(c, e) for c, e in _iter_ini_lines(raw) if c.lstrip().startswith(b"user=")]
    new_user = [(c, e) for c, e in _iter_ini_lines(new_raw) if c.lstrip().startswith(b"user=")]
    if old_user != new_user:
        raise SystemExit("[拒绝执行] user= 行字节保护校验未通过，未写入文件。")
    new_matches, _ = _ini_api_info(new_raw)
    if not new_matches or new_matches[-1][1] != target_str:
        raise SystemExit("[拒绝执行] 预生成 INI 的 api 校验未通过，未写入文件。")
    if new_raw == raw:
        print(f"[无需修改] hsjpro.ini 的 [tabletInput] api 已是 {target_str}。")
        return
    bdir = ensure_state_dir() / "backups"
    bdir.mkdir(parents=True, exist_ok=True, mode=0o700)
    try:
        bdir.chmod(0o700)
    except OSError:
        pass
    bkp = bdir / f"hsjpro-{now_stamp()}-{os.getpid()}.ini"
    atomic_write_bytes(bkp, raw, mode=0o600)
    old_bkps = sorted(bdir.glob("hsjpro-*.ini"), key=lambda p: p.stat().st_mtime, reverse=True)
    for p in old_bkps[30:]:
        try:
            p.unlink()
        except OSError:
            pass
    atomic_write_bytes(HSJPRO_INI, new_raw)
    if read_ini_api() != target_str:
        raise SystemExit(f"[错误] 写入后回读 api 校验失败，可从备份恢复：{bkp}")
    print(f"[完成] 仅行级修改 [tabletInput] api={target_str}（user= 等其余行字节未动）。备份：{bkp}")


# ---------------- 状态打印与预设 ----------------

def cmd_status():
    doc = load_shortcuts()
    lo = doc.t.get("LaunchOptions", (1, ""))[1]; _badsemi = any(";" in t and '"' not in t and "'" not in t and re.match(r"^[A-Za-z_][A-Za-z0-9_]*=", t.lstrip("\"'")) for t in get_launch_tokens(lo) if not _is_cmd_token(t))
    ov = doc.t.get("AllowOverlay", (2, 1))[1]
    dt = get_current_draw_type()
    print("=== 画世界 Pro 当前配置状态（只读） ===")
    print(f"prefix: {PFX}")
    print(f"目标快捷方式: 键={doc.target_key!r} AppName={doc.t.get('AppName', (1, ''))[1]} appid={doc.t.get('appid', (2, 0))[1]} AllowOverlay={ov}")
    print(f"LaunchOptions: {redact_bytes(lo.encode('utf-8')).decode('utf-8', 'replace')!r}"); print("[警告] LaunchOptions 含未加双引号的分号(;)环境变量赋值，经 Steam /bin/sh -c 会被截断（如 WINEDLLOVERRIDES 丢失）；请改为 NAME=\"a;b\" 形式。") if _badsemi else None
    toks = get_launch_tokens(lo)
    print(f"mesa_glthread=false 生效项: {get_env_value(toks, 'mesa_glthread')!r}（小写才有效）")
    print(f"XWINTAB_LOG 自检日志开关: {get_env_value(toks, 'XWINTAB_LOG')!r}")
    print(f"QT_WINDOWS_GL_REFRESH_CLIENT_AREA: {get_env_value(toks, 'QT_WINDOWS_GL_REFRESH_CLIENT_AREA')!r}")
    print(f"pc_draw_type 哨兵: {dt}（目录 {APP_LOCAL_DIR}）")
    print(f"hsjpro.ini [tabletInput] api = {read_ini_api()!r}（应保持 '1'，不要切 0）")
    for label, p in [("wintab32.dll", WT_DLL), ("XWinTabHelper.dll.so", HELPER_SO)]:
        if p.exists() or p.is_symlink():
            kind = "符号链接(非普通文件!)" if p.is_symlink() else "普通文件"
            if p.exists():
                print(f"{label}: {kind} size={p.stat().st_size} sha256={sha256_file(p)}")
            else:
                print(f"{label}: {kind}（悬空链接，目标不存在！）")
        else:
            print(f"{label}: 不存在！")
    try:
        mp, mf = find_manifest(None)
        bks = mf.get("backups", {})
        states = []
        for key, live in [("wintab32", WT_DLL), ("helper", HELPER_SO)]:
            info = bks.get(key, {})
            cur = sha256_file(live) if live.exists() else None
            if cur and cur == info.get("deployed_sha256"):
                states.append(f"{key}=补丁版")
            elif cur and cur == info.get("sha256"):
                states.append(f"{key}=原版")
            else:
                states.append(f"{key}=未知/已被第三方修改")
        print(f"补丁识别（依据 {mp}）: {', '.join(states)}")

        pcp = mf.get("preserved_compat_patches") or {}
        if isinstance(pcp, dict) and pcp:
            compat_lines = []
            mscms_p = PFX / "drive_c/windows/system32/mscms.dll"
            exp_mscms = pcp.get("mscms.dll_sha256")
            if exp_mscms:
                if mscms_p.is_symlink() or not mscms_p.is_file():
                    compat_lines.append("mscms.dll=异常(非普通文件或缺失, Proton升级/重建可能已洗回原链接)")
                elif sha256_file(mscms_p) == exp_mscms:
                    compat_lines.append("mscms.dll=原兼容补丁完好")
                else:
                    compat_lines.append("mscms.dll=异常(哈希与部署时记录不符)")
            icu_p = PFX / "drive_c/Program Files/HuashijiePro/icuuc.dll"
            exp_icu = pcp.get("icuuc.dll_sha256")
            if exp_icu:
                if icu_p.is_symlink() or not icu_p.is_file():
                    compat_lines.append("icuuc.dll=异常(应用目录缺失或非普通文件)")
                elif sha256_file(icu_p) == exp_icu:
                    compat_lines.append("icuuc.dll=原兼容补丁完好")
                else:
                    compat_lines.append("icuuc.dll=异常(哈希与部署时记录不符)")
            exp_wswc = pcp.get("WINE_SIMULATE_WRITECOPY")
            if exp_wswc is not None:
                got_wswc = get_env_value(toks, "WINE_SIMULATE_WRITECOPY")
                compat_lines.append(f"WINE_SIMULATE_WRITECOPY={got_wswc!r}（期望 {str(exp_wswc)!r}）")
            print("既有兼容补丁自检（只读，rollback/reapply 不改动它们）: " + "; ".join(compat_lines))
    except SystemExit:
        print("补丁识别: 未找到 manifest（可能未通过本工具部署）。")

    try:
        ureg_p = PFX / "user.reg"
        if not ureg_p.is_file():
            ureg_p = PFX / "drive_c/users/steamuser/user.reg"
        if ureg_p.is_file():
            ureg_txt = ureg_p.read_bytes().decode("utf-8", "replace")
            secs = re.findall(r"\[Software\\\\Wine\\\\AppDefaults\\\\hsjpro\.exe\\\\DllOverrides\]\s*([^\[]*)", ureg_txt)
            wt_ov = mscms_ov = None
            for s in secs:
                m_wt, m_mc = re.search(r'"wintab32"\s*=\s*"([^"]*)"', s), re.search(r'"mscms"\s*=\s*"([^"]*)"', s)
                if m_wt: wt_ov = m_wt.group(1)
                if m_mc: mscms_ov = m_mc.group(1)
            print(f"user.reg 中 hsjpro.exe 的 wintab32 DLL override: {wt_ov!r}，mscms DLL override: {mscms_ov!r}（wintab/mscms 补丁模式均应为 'native'；user.reg 的 mscms=native 可在 LO 分号失效时兜底）")
        else:
            print("user.reg 中 hsjpro.exe 的 wintab32 DLL override: 未找到 user.reg（prefix 尚未生成？）")
    except OSError:
        print("user.reg DLL override 检查: 读取失败")
    pv = PROTON_DIR / "version"
    print(f"Proton runner version: {pv.read_text().strip() if pv.exists() else '未知'}")
    print(f"进程状态: steam_pids={steam_running()}, hsjpro_pids={app_running()}, prefix_wineservers={prefix_wineservers()}")


# ---------------- 回滚 ----------------

ALLOWED_ROLLBACK_ITEMS = {"wintab", "launchoptions", "overlay", "draw-type", "ini-api"}


def _plan_rollback_lo_ov(mf: dict, cur_doc: "ShortcutsDoc", force: bool, selected: set, skipped: list) -> tuple:
    cur_lo = cur_doc.t.get("LaunchOptions", (1, ""))[1]
    cur_ov = cur_doc.t.get("AllowOverlay", (2, 1))[1]
    new_lo, new_ov = cur_lo, cur_ov
    if "launchoptions" in selected:
        if "LaunchOptions" not in cur_doc.t:
            raise SystemExit("[中止] 目标快捷方式缺少 LaunchOptions 字段；未修改任何文件。")
        if "original_LaunchOptions" not in mf or mf.get("original_LaunchOptions") is None:
            raise SystemExit("[中止] manifest 缺少有效的 original_LaunchOptions（或缺键/为 null），回滚在修改任何文件前终止。")
        if True:
            orig_lo = str(mf["original_LaunchOptions"])
            orig_toks = get_launch_tokens(orig_lo)
            dep_lo = mf.get("deployed_LaunchOptions", orig_lo)
            dep_lo = orig_lo if dep_lo is None else str(dep_lo)
            dep_toks = get_launch_tokens(dep_lo)
            keys = mf.get("managed_env_keys", ["mesa_glthread"])
            cur_toks = get_launch_tokens(cur_lo)
            for k in keys:
                orig_v = get_env_value(orig_toks, k)
                dep_v = get_env_value(dep_toks, k)
                cur_v = get_env_value(cur_toks, k)
                if force or cur_v == dep_v:
                    cur_toks = set_env_token(cur_toks, k, orig_v)
                else:
                    print(f"[保留用户后续修改] 启动项变量 {k} 当前值 {cur_v!r} 与部署值 {dep_v!r} 不同，未覆盖（--force 可强制）。")
            dep_ovr_val = get_env_value(dep_toks, "WINEDLLOVERRIDES") or ""
            if "WINEDLLOVERRIDES" not in keys and "wintab32" in parse_winedlloverrides(dep_ovr_val):
                orig_map = parse_winedlloverrides(get_env_value(orig_toks, "WINEDLLOVERRIDES") or "")
                dep_map = parse_winedlloverrides(dep_ovr_val)
                cur_map = parse_winedlloverrides(get_env_value(cur_toks, "WINEDLLOVERRIDES") or "")
                dep_wt = dep_map.get("wintab32")
                cur_wt = cur_map.get("wintab32")
                if force or cur_wt == dep_wt:
                    if "wintab32" in orig_map:
                        cur_map["wintab32"] = orig_map["wintab32"]
                    else:
                        cur_map.pop("wintab32", None)
                    new_map = {}
                    if "mscms" in cur_map:
                        new_map["mscms"] = cur_map.pop("mscms")
                    new_map.update(cur_map)
                    cur_toks = set_env_token(cur_toks, "WINEDLLOVERRIDES", format_winedlloverrides(new_map) or None)
                else:
                    print(f"[保留用户后续修改] WINEDLLOVERRIDES 中 wintab32 当前为 {cur_wt!r}（部署时 {dep_wt!r}），未改动。")
            merged_lo = " ".join(cur_toks)
            new_lo = orig_lo if (not force and set(cur_lo.split()) == set(dep_lo.split())) else merged_lo
            orig_has_cmd = any(_is_cmd_token(t) for t in get_launch_tokens(orig_lo))
            new_has_cmd = any(_is_cmd_token(t) for t in get_launch_tokens(new_lo))
            if orig_has_cmd and not new_has_cmd:
                if not force:
                    raise SystemExit("[拒绝执行] 当前 LaunchOptions 缺少 %command%，合并结果将无法定位启动命令；未修改任何文件。请先恢复 %command%，或确认后用 --force 回滚到备份原值。")
                print("[警告] --force 检测到合并结果丢失 %command%，已采用 original_LaunchOptions 原值以保证可启动。")
                new_lo = orig_lo
    if "overlay" in selected:
        if "AllowOverlay" not in cur_doc.t:
            raise SystemExit("[中止] 目标快捷方式缺少 AllowOverlay 字段；未修改任何文件。")
        if "original_AllowOverlay" not in mf or mf.get("original_AllowOverlay") is None:
            raise SystemExit("[中止] manifest 缺少有效的 original_AllowOverlay（或缺键/为 null），回滚在修改任何文件前终止。")
        if True:
            orig_ov = mf["original_AllowOverlay"]
            dep_ov = mf.get("deployed_AllowOverlay", orig_ov)
            if orig_ov not in (0, 1) or dep_ov not in (0, 1):
                raise SystemExit(f"[中止] manifest AllowOverlay 记录值非法：{orig_ov!r}/{dep_ov!r}，未修改任何文件。")
            if force or cur_ov == dep_ov:
                new_ov = orig_ov
            else:
                print(f"[保留用户后续修改] AllowOverlay 当前为 {cur_ov}（部署时为 {dep_ov}），未覆盖。")
    return new_lo, new_ov


def rollback(manifest_path: str | None = None, only: str = "all", force: bool = False):
    mp, mf = find_manifest(manifest_path)
    bdir = mp.parent
    selected = {"wintab", "launchoptions", "overlay", "draw-type", "ini-api"} if only == "all" else set(only.split(","))
    unknown = selected - ALLOWED_ROLLBACK_ITEMS
    if unknown or not selected:
        raise SystemExit(f"[拒绝执行] --only 含未知回滚项目：{sorted(unknown)}（可选：{sorted(ALLOWED_ROLLBACK_ITEMS)}）")
    print(f"使用备份清单：{mp}")
    print(f"本次回滚项目：{sorted(selected)}（force={force}）")

    if selected & {"wintab", "ini-api"}:
        require_app_closed(check_wineserver=True)
    if "draw-type" in selected:
        require_app_closed(check_wineserver=False)
    if selected & {"launchoptions", "overlay"}:
        require_steam_closed()

    skipped = []
    dll_plan = []
    if "wintab" in selected:
        backups = mf.get("backups", {})
        for key, live_path in [("wintab32", WT_DLL), ("helper", HELPER_SO)]:
            info = backups.get(key)
            if not info or "file" not in info or "sha256" not in info:
                raise SystemExit(f"[中止] manifest 缺少 {key} 完整备份记录，未修改任何文件。")
            fname = Path(str(info["file"])).name
            if fname != info["file"] or fname in ("", ".", ".."):
                raise SystemExit(f"[中止] manifest 备份文件名不安全：{info['file']!r}，未修改任何文件。")
            src = bdir / fname
            if not src.is_file():
                raise SystemExit(f"[中止] 备份文件缺失或不是普通文件：{src}（未修改任何文件）。")
            src_bytes = src.read_bytes()
            bsha = sha256_bytes(src_bytes)
            if bsha != info["sha256"]:
                raise SystemExit(f"[中止] 备份文件哈希与清单不符：{src}，未修改任何文件。")
            cur_sha = sha256_file(live_path) if live_path.exists() else None
            if cur_sha == bsha:
                print(f"[已是原状] {live_path} 哈希已是部署前原值，无需恢复。")
                continue
            deployed_sha = info.get("deployed_sha256")
            if not force and (not deployed_sha or cur_sha != deployed_sha):
                cur_desc = (cur_sha[:16] + "...") if cur_sha else "不存在"
                dep_desc = (deployed_sha[:16] + "...") if deployed_sha else "未记录"
                msg = f"{live_path} 当前哈希 ({cur_desc}) 不是部署版 ({dep_desc})（第三方修改或缺失），未覆盖；确认强制恢复请加 --force 或 --only wintab --force"
                print(f"[保护跳过] {msg}")
                skipped.append(msg)
                continue
            dll_plan.append((live_path, src_bytes, bsha))

    vdf_needed = None
    new_lo = new_ov = None
    cur_lo = cur_ov = None
    if selected & {"launchoptions", "overlay"}:
        cur_doc = load_shortcuts()
        new_lo, new_ov = _plan_rollback_lo_ov(mf, cur_doc, force, selected, skipped)
        cur_lo = cur_doc.t.get("LaunchOptions", (1, ""))[1]
        cur_ov = cur_doc.t.get("AllowOverlay", (2, 1))[1]
        if new_lo != cur_lo or new_ov != cur_ov:
            vdf_needed = True

    ini_target_api = None
    if "ini-api" in selected:
        if not HSJPRO_INI.exists():
            raise SystemExit(f"[错误] 找不到 {HSJPRO_INI}，回滚在修改任何文件前终止。")
        orig_api_raw = mf.get("original_hsjpro_api", "1")
        if orig_api_raw is not None:
            orig_api = str(orig_api_raw).strip()
            if orig_api == "0":
                print("[保护] manifest 的 original_hsjpro_api=0 对应未实现桩，忽略并确保 api=1。")
                orig_api = "1"
            if not re.fullmatch(r"[0-9]+", orig_api):
                raise SystemExit(f"[中止] manifest original_hsjpro_api 值非法：{orig_api!r}，未修改任何文件。")
            if read_ini_api() != orig_api:
                ini_target_api = orig_api

    sentinel_unlink_plan = []
    if "draw-type" in selected:
        orig_existing = set(mf.get("preexisting_sentinels", []))
        created = mf.get("created_sentinels", [])
        if not created:
            created = [str(APP_LOCAL_DIR / n) for n in SENTINEL_NAMES if n.endswith(".txt")]
        candidates = []
        for s in created:
            p = Path(s)
            if p.parent != APP_LOCAL_DIR or p.name not in SENTINEL_NAMES:
                raise SystemExit(f"[安全中止] manifest 中的哨兵路径越界：{p}（未修改任何文件）")
            candidates.append(p)
        for n in SENTINEL_NAMES:
            p = APP_LOCAL_DIR / n
            if p not in candidates:
                candidates.append(p)
        for p in candidates:
            if str(p) in orig_existing:
                continue
            if p.exists() or p.is_symlink():
                if p.is_symlink() or not p.is_file() or p.stat().st_size != 0:
                    print(f"[保留非空文件] {p} 非空或不是普通文件，未删除。")
                else:
                    sentinel_unlink_plan.append(p)

    for live_path, src_bytes, bsha in dll_plan:
        atomic_write_bytes(live_path, src_bytes, mode=0o664)
        if sha256_file(live_path) != bsha:
            raise SystemExit(f"[错误] DLL 写入后哈希校验失败：{live_path}")
        print(f"[已恢复] {live_path} -> 原始版本 ({bsha[:16]}...)")

    if vdf_needed:
        update_shortcut(launch_options=new_lo if new_lo != cur_lo else None,
                        allow_overlay=new_ov if new_ov != cur_ov else None,
                        reason="rollback", check_steam=True)
    elif selected & {"launchoptions", "overlay"}:
        print("[无需修改] shortcuts.vdf 相关字段已是原状。")

    for p in sentinel_unlink_plan:
        if p.exists() and not p.is_symlink() and p.is_file() and p.stat().st_size == 0:
            p.unlink()
            print(f"[已删除空哨兵] {p}")

    if ini_target_api is not None:
        set_ini_api(ini_target_api, prechecked=True)
    elif "ini-api" in selected:
        print(f"[无需修改] hsjpro.ini api 已是 {read_ini_api()!r}。")

    if skipped:
        raise SystemExit(f"[部分回滚] {len(skipped)} 个项目因第三方修改/外部改动未自动恢复，返回码非 0；详见上方原因。")
    print("[回滚流程结束] 本次选定回滚项目已全部处理完成；可用 status 子命令或「画世界-状态与切换.sh」复查。")


# ---------------- 诊断信息收集（脱敏、不碰画稿） ----------------

REDACT_PATTERNS = [
    (re.compile(rb"\buser\s*=\s*(?:\"[^\"\r\n]*\"|'[^'\r\n]*'|[^\s\"'<>]*)", re.I), b"user=<REDACTED>"),
    (re.compile(rb"(token|secret|password|passwd|dictEncryptedSecret)([\"']?\s*[:=]\s*[\"']?)[^\s,\"'<>]{1,}", re.I), rb"\1\2<REDACTED>"),
    (re.compile(rb"\b(eyJ[A-Za-z0-9_-]{5,}\.[A-Za-z0-9_-]{5,}(?:\.[A-Za-z0-9_-]*)?)\b"), b"<JWT_REDACTED>"),
    (re.compile(rb"(authorization\s*[:=]\s*[\"']?(?:bearer\s+|basic\s+)?|bearer\s+)[^\s,\"'<>]{3,}", re.I), rb"\1<REDACTED>"),
    (re.compile(rb"\b[0-9a-fA-F]{64,}\b"), b"<LONG_HEX_REDACTED>"),
]


def redact_bytes(b: bytes) -> bytes:
    for pat, rep in REDACT_PATTERNS:
        b = pat.sub(rep, b)
    return b


def tail_bytes(path: Path, max_bytes: int) -> bytes:
    size = path.stat().st_size
    with open(path, "rb") as f:
        if size > max_bytes:
            f.seek(size - max_bytes)
        data = f.read(max_bytes)
    if size > max_bytes:
        nl = data.find(b"\n")
        if nl != -1:
            data = data[nl + 1:]
    return data


def run_capture(argv: list[str], timeout: float = 4.0, env: dict | None = None) -> str:
    try:
        r = subprocess.run(argv, capture_output=True, timeout=timeout, env=env)
        out = (r.stdout or b"") + (b"\n[stderr]\n" + r.stderr if r.stderr else b"")
        return out.decode("utf-8", "replace")[:200000]
    except Exception as e:
        return f"[运行失败: {e}]"


def cmd_diag(out_dir: str | None = None):
    ts = now_stamp()
    dest_dir = Path(out_dir).expanduser() if out_dir else HOME
    dest_dir.mkdir(parents=True, exist_ok=True)
    out_path = dest_dir / f"huashijie-proton-diag-{ts}.tar.gz"
    seq = 1
    while out_path.exists():
        out_path = dest_dir / f"huashijie-proton-diag-{ts}-{seq}.tar.gz"
        seq += 1
    entries: dict[str, bytes] = {}

    lines = []
    lines.append(f"采集时间: {time.strftime('%F %T %Z')} (UTC {time.strftime('%F %T', time.gmtime())})")
    lines.append(f"uname: {run_capture(['uname', '-a']).strip()}")
    lines.append(f"进程: steam={steam_running()} hsjpro={app_running()} wineserver={prefix_wineservers()}")
    lines.append("--- lsusb（Wacom 056a 是否在线） ---")
    lsusb = run_capture(["lsusb"])
    lines.append(lsusb)
    lines.append("--- xinput list (DISPLAY=:0, 只读) ---")
    env = dict(os.environ, DISPLAY=":0")
    lines.append(run_capture(["xinput", "list"], timeout=4, env=env))
    # Sysfs usb devices for 056a
    for d in Path("/sys/bus/usb/devices").glob("*"):
        try:
            if (d / "idVendor").read_text().strip().lower() == "056a":
                prod = (d / "product").read_text().strip() if (d / "product").exists() else ""
                lines.append(f"sysfs {d.name}: 056a/{(d/'idProduct').read_text().strip()} {prod} driver={os.listdir(d/'driver') if (d/'driver').exists() else 'none'}")
        except Exception:
            pass
    pv = PROTON_DIR / "version"
    lines.append(f"Proton version: {pv.read_text().strip() if pv.exists() else 'N/A'}")
    if PROTON_ACF.exists():
        for l in PROTON_ACF.read_text(errors="replace").splitlines():
            if any(k in l for k in ("StateFlags", "buildid", "TargetBuildID", "ScheduledAutoUpdate", "LastUpdated")):
                lines.append("acf: " + l.strip())
    entries["01-system-and-tablet.txt"] = redact_bytes("\n".join(lines).encode("utf-8"))

    try:
        doc = load_shortcuts()
        sc_txt = (
            f"LaunchOptions = {doc.t['LaunchOptions'][1]!r}\n"
            f"AllowOverlay = {doc.t['AllowOverlay'][1]}\n"
            f"pc_draw_type = {get_current_draw_type()}\n"
            f"hsjpro.ini [tabletInput] api = {read_ini_api()!r}\n"
        )
        entries["02-launch-options.txt"] = redact_bytes(sc_txt.encode("utf-8"))
    except Exception as e:
        entries["02-launch-options.txt"] = f"error: {e}\n".encode()

    hashes = []
    for label, p in [
        ("wintab32.dll", WT_DLL), ("XWinTabHelper.dll.so", HELPER_SO),
        ("mscms.dll", PFX / "drive_c/windows/system32/mscms.dll"),
        ("icuuc.dll", PFX / "drive_c/Program Files/HuashijiePro/icuuc.dll"),
        ("qwindows.dll", PFX / "drive_c/Program Files/HuashijiePro/plugins/platforms/qwindows.dll"),
    ]:
        hashes.append(f"{label}: exists={p.exists()} sha256={sha256_file(p) if p.exists() else 'N/A'}")
    user_reg = PFX / "user.reg"
    if user_reg.exists():
        ur = user_reg.read_text(errors="replace").splitlines()
        in_target = False
        sec_lines = []
        for l in ur:
            if l.startswith("["):
                in_target = ("hsjpro.exe" in l and ("DllOverrides" in l or "XWinTab" in l))
            if in_target:
                sec_lines.append(l)
        ur_redacted = redact_bytes("\n".join(sec_lines[:80]).encode("utf-8")).decode("utf-8", "replace")
        hashes.append("\n--- user.reg hsjpro.exe overrides (节选) ---\n" + ur_redacted)
    entries["03-dll-and-registry-hashes.txt"] = "\n".join(hashes).encode("utf-8")

    if LOG_DIR.exists():
        logs = sorted((p for p in LOG_DIR.glob("hsjpro_*.log") if p.is_file() and not p.is_symlink()), key=lambda p: p.stat().st_mtime, reverse=True)[:3]
        for i, lp in enumerate(logs):
            entries[f"04-app-log-{i}-{lp.name}.tail.txt"] = redact_bytes(tail_bytes(lp, 1500 * 1024))
        # Also extract targeted keyword summary across the newest 2 logs
        kw = []
        keys = (b"pc_draw_type", b"TabletInputManager", b"StylusPressure", b"no pressure data",
                b"swap-failed", b"GL error", b"HANG DETECTED", b"Main thread frozen",
                b"HSJ_WGL_CLIENT_REFRESH", b"pickcolor-begin", b"stylus press")
        for lp in logs[:2]:
            kw.append(f"=== 关键字命中汇总 {lp.name} ===")
            raw = tail_bytes(lp, 8 * 1024 * 1024)
            counts = {k.decode(): raw.count(k) for k in keys}
            kw.append("计数: " + json.dumps(counts, ensure_ascii=False))
            # Last 30 matching lines for pressure/swap/HANG
            mlines = [l for l in raw.splitlines() if any(k in l for k in (b"no pressure data", b"swap-failed", b"GL error", b"HANG DETECTED", b"HSJ_WGL_CLIENT_REFRESH"))]
            kw.append("最近异常/刷新相关行(最多60条):\n" + b"\n".join(mlines[-60:]).decode("utf-8", "replace"))
        entries["05-keyword-summary.txt"] = redact_bytes("\n".join(kw).encode("utf-8"))

    if XWINTAB_LOG.is_file() and not XWINTAB_LOG.is_symlink():
        entries["06-XWinTabLog.tail.txt"] = redact_bytes(tail_bytes(XWINTAB_LOG, 600 * 1024))

    if STEAM_CONSOLE_LOG.is_file() and not STEAM_CONSOLE_LOG.is_symlink():
        raw = tail_bytes(STEAM_CONSOLE_LOG, 4 * 1024 * 1024)
        clines = [l for l in raw.splitlines() if any(k in l.lower() for k in (b"tcache", b"assert", b"fatal", b"crash", b"game stopped", b"4071422257"))]
        entries["07-steam-console-crash-lines.txt"] = redact_bytes(b"\n".join(clines[-300:]))

    readme = """画世界 Pro Proton 诊断包说明
1. 01-system-and-tablet.txt：USB/XI1 设备列表里 Wacom (056a:037a / CTL-472) 是否被系统识别。若不在，说明是 USB/驱动层，不是软件配置问题。
2. 02-launch-options.txt：确认 LaunchOptions 是否带小写 mesa_glthread=false（大写 MESA_GLTHREAD=0 无效）、AllowOverlay 状态、api 是否为 1。
3. 05-keyword-summary.txt：
   - 出现 `no pressure data` → Stylus 事件在但压力贴 0/1（查 Wintab 包流或画笔状态）。
   - 出现 `鼠标按下 LeftButton/RightButton` 与 `pickcolor-begin right=true` 而无 `stylus press` → 笔路由退化成鼠标（PenMode/MouseMode 或侧键映射）。
   - `pc_draw_type=` → 哨兵是否生效（默认保持 0 不建哨兵；A/B 切到 N 后日志应出现 `opengl pc_draw_type=N`）。
   - `HSJ_WGL_CLIENT_REFRESH` / `swap-failed` → 客户区刷新与 WGL 交换状态。
4. 07-steam-console-crash-lines.txt：是否再出现 `tcache_thread_shutdown`（Linux 堆元数据损坏 SIGABRT）。
"""
    entries["00-README.txt"] = readme.encode("utf-8")

    with tarfile.open(out_path, "w:gz") as tf:
        for name, data in sorted(entries.items()):
            ti = tarfile.TarInfo(name)
            ti.size = len(data)
            ti.mtime = int(time.time())
            tf.addfile(ti, io.BytesIO(data))
    print(f"[完成] 诊断压缩包已生成（不含画稿/账号 token）：\n{out_path}")
    return out_path


def reapply(manifest_path: str | None = None):
    mp, mf = find_manifest(manifest_path)
    bdir = mp.parent
    pbdir = bdir / "patched-binaries"
    require_steam_closed()
    require_app_closed(check_wineserver=True)
    items = [
        ("wintab32", WT_DLL, "wintab32.dll"),
        ("helper", HELPER_SO, "XWinTabHelper.dll.so"),
    ]
    staged = []
    for key, live, fname in items:
        info = mf.get("backups", {}).get(key, {})
        src = pbdir / fname
        dep_sha = info.get("deployed_sha256")
        if not src.is_file() or src.is_symlink():
            raise SystemExit(f"[中止] 补丁备份二进制缺失或为符号链接：{src}")
        if not dep_sha or not re.fullmatch(r"[0-9a-fA-F]{64}", str(dep_sha)):
            raise SystemExit(f"[中止] manifest 缺少 {key} 有效的 deployed_sha256，未修改任何文件。")
        data = src.read_bytes()
        ssha = sha256_bytes(data)
        if ssha.lower() != str(dep_sha).lower():
            raise SystemExit(f"[中止] 补丁备份文件哈希与 manifest 不符：{src} ({ssha} != {dep_sha})")
        staged.append((live, data, str(dep_sha).lower()))
    for live, data, dep_sha in staged:
        atomic_write_bytes(live, data, mode=0o664)
        if sha256_file(live).lower() != dep_sha:
            raise SystemExit(f"[错误] 补丁写入后校验失败：{live}")
        print(f"[已恢复补丁] {live} sha256={dep_sha}")
    print("[完成] 补丁 DLL 已从本地备份原子恢复。若 LaunchOptions 曾被手动降级改动，请再核对 WINEDLLOVERRIDES 是否包含 wintab32=n,b（或 user.reg 已有 wintab32=native）。")


# ---------------- CLI 入口 ----------------

def usage():
    print("""用法：
  hsj_tool.py status
  hsj_tool.py set-draw-type {0|1|2|3}
  hsj_tool.py set-glthread {on|off}          # off=关闭 Mesa glthread（加小写 mesa_glthread=false）；on=恢复开启（需 Steam 已退出）
  hsj_tool.py set-overlay {on|off}           # on=AllowOverlay=1；off=AllowOverlay=0（需 Steam 已退出）
  hsj_tool.py set-tablet-log {on|off}        # 临时开 XWINTAB_LOG=1 自检日志（平时建议 off，需 Steam 已退出）
  hsj_tool.py set-refresh-client-area {0|1|default}  # 厂商客户区刷新 A/B：0=关（封 +0x125 卡死隐患） 1=开 default=默认（需 Steam 已退出）
  hsj_tool.py rollback [--manifest PATH] [--only wintab,launchoptions,overlay,draw-type,ini-api] [--force]
  hsj_tool.py reapply                           # 若手动降级 Proton 洗掉补丁，从备份 patched-binaries 重新恢复补丁 DLL（需关闭画世界）
  hsj_tool.py diag [输出目录]
""")


def main(argv):
    if not argv or argv[0] in ("-h", "--help", "help"):
        usage()
        return 0
    cmd = argv[0]
    args = argv[1:]
    if cmd == "status":
        cmd_status()
    elif cmd == "set-draw-type":
        if len(args) != 1 or args[0] not in ("0", "1", "2", "3"):
            raise SystemExit("set-draw-type 参数必须为 0/1/2/3")
        set_draw_type(int(args[0]))
    elif cmd == "set-glthread":
        if args not in (["on"], ["off"]):
            raise SystemExit("set-glthread 参数为 on 或 off")
        require_app_closed(check_wineserver=True)
        doc = load_shortcuts()
        toks = get_launch_tokens(doc.t.get("LaunchOptions", (1, ""))[1])
        toks = set_env_token(toks, "mesa_glthread", None if args[0] == "on" else "false")
        update_shortcut(launch_options=" ".join(toks), reason="set-glthread")
    elif cmd == "set-overlay":
        if args not in (["on"], ["off"]):
            raise SystemExit("set-overlay 参数为 on 或 off")
        require_app_closed(check_wineserver=True)
        update_shortcut(allow_overlay=(1 if args[0] == "on" else 0), reason="set-overlay")
    elif cmd == "set-tablet-log":
        if args not in (["on"], ["off"]):
            raise SystemExit("set-tablet-log 参数为 on 或 off")
        require_app_closed(check_wineserver=True)
        doc = load_shortcuts()
        toks = set_env_token(get_launch_tokens(doc.t.get("LaunchOptions", (1, ""))[1]), "XWINTAB_LOG", "1" if args[0] == "on" else None)
        update_shortcut(launch_options=" ".join(toks), reason="set-tablet-log")
    elif cmd == "set-refresh-client-area":
        if args not in (["0"], ["1"], ["default"]):
            raise SystemExit("参数为 0 / 1 / default")
        require_app_closed(check_wineserver=True)
        doc = load_shortcuts()
        val = None if args[0] == "default" else args[0]
        toks = set_env_token(get_launch_tokens(doc.t.get("LaunchOptions", (1, ""))[1]), "QT_WINDOWS_GL_REFRESH_CLIENT_AREA", val)
        update_shortcut(launch_options=" ".join(toks), reason="set-refresh")
    elif cmd == "rollback":
        mp, only, force = None, "all", False
        i = 0
        while i < len(args):
            if args[i] == "--manifest":
                if i + 1 >= len(args):
                    raise SystemExit("rollback --manifest 缺少路径参数")
                mp = args[i + 1]; i += 2
            elif args[i] == "--only":
                if i + 1 >= len(args):
                    raise SystemExit("rollback --only 缺少项目列表参数")
                only = args[i + 1]; i += 2
            elif args[i] == "--force":
                force = True; i += 1
            else:
                raise SystemExit(f"未知参数 {args[i]}")
        rollback(mp, only, force)
    elif cmd == "diag":
        cmd_diag(args[0] if args else None)
    elif cmd == "reapply":
        if not args:
            mp = None
        elif len(args) == 2 and args[0] == "--manifest":
            mp = args[1]
        else:
            raise SystemExit("reapply 用法：reapply [--manifest PATH]")
        reapply(mp)
    else:
        usage()
        return 2
    return 0


if __name__ == "__main__":
    sys.exit(main(sys.argv[1:]))
