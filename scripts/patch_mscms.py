#!/usr/bin/env python3
"""Apply the validated WcsCreateIccProfile fallback to ONE prefix-local symlink.

Default is inspection only. No shared Proton file is ever opened for writing.
Only the exact tested original SHA256 is supported. See docs/rollback.md.
"""
import argparse
import hashlib
import json
import os
from pathlib import Path
import shutil
import struct
import tempfile

ORIGINAL_SHA256 = "3793ea7418e8cf26160a4c1d5e140fb4c94cd8de5e3567d22355f17ae31656c8"
PATCHED_SHA256 = "68c9e587468c3e82f072ece3869fe6a50f1f215a3c8c0be1c9181eb8c3c50083"
UPSTREAM = "https://github.com/wine-mirror/wine/commit/6bf850b5815f3339ee306e8550aa2427f80e5849"


def sha256(data):
    return hashlib.sha256(data).hexdigest()


def patched_bytes(original):
    if sha256(original) != ORIGINAL_SHA256:
        raise ValueError("Unsupported mscms.dll SHA256; refusing to patch a different Proton build")
    data = bytearray(original)
    u16 = lambda offset: struct.unpack_from("<H", data, offset)[0]
    u32 = lambda offset: struct.unpack_from("<I", data, offset)[0]
    pe = u32(0x3C)
    if data[pe:pe + 4] != b"PE\0\0" or u16(pe + 4) != 0x8664:
        raise ValueError("Expected an x86-64 PE image")
    optional = pe + 24
    if u16(optional) != 0x20B:
        raise ValueError("Expected PE32+")
    sections = optional + u16(pe + 20)

    def raw(rva):
        for index in range(u16(pe + 6)):
            section = sections + 40 * index
            size, start, raw_size, file_start = struct.unpack_from("<IIII", data, section + 8)
            if start <= rva < start + max(size, raw_size):
                return file_start + rva - start
        raise ValueError("RVA outside PE sections")

    exports = raw(u32(optional + 112))
    functions = raw(u32(exports + 28))
    names = raw(u32(exports + 32))
    ordinals = raw(u32(exports + 36))
    matches = []
    for index in range(u32(exports + 24)):
        name_start = raw(u32(names + 4 * index))
        name = data[name_start:data.index(0, name_start)].decode("ascii")
        if name == "WcsCreateIccProfile":
            ordinal = u16(ordinals + 2 * index)
            rva = u32(functions + 4 * ordinal)
            matches.append((rva, raw(rva)))
    if len(matches) != 1:
        raise ValueError("Expected exactly one WcsCreateIccProfile export")
    rva, offset = matches[0]
    if data[offset:offset + 4] != bytes.fromhex("48 83 ec 28"):
        raise ValueError("Unexpected unimplemented stub")
    if data[64:80] != b"Wine builtin DLL":
        raise ValueError("Unexpected builtin marker")
    data[offset:offset + 3] = bytes.fromhex("31 c0 c3")
    data[64:80] = b"Local repair DLL"
    if sha256(data) != PATCHED_SHA256:
        raise ValueError("Patched image does not match the validated result")
    return bytes(data), {"rva": hex(rva), "offset": offset}


def apply(target, state_dir, write=False):
    target = Path(os.path.abspath(target))  # Preserve the final symlink.
    if not target.is_symlink():
        raise ValueError("Target must be an untouched prefix symlink; refusing a regular file")
    original_link = os.readlink(target)
    shared = target.resolve(strict=True)
    original = shared.read_bytes()
    data, location = patched_bytes(original)
    manifest = {
        "target": str(target), "original_link": original_link,
        "shared_proton_file": str(shared), "original_sha256": ORIGINAL_SHA256,
        "patched_sha256": PATCHED_SHA256, "upstream_fix": UPSTREAM,
        "required_override": "WINEDLLOVERRIDES=mscms=n", **location,
    }
    if not write:
        return {"mode": "inspect", **manifest}
    state_dir = Path(state_dir).absolute()
    if state_dir == target.parent or state_dir == shared.parent:
        raise ValueError("State directory must be separate from the prefix and runner DLL directories")
    state_dir.mkdir(parents=True, exist_ok=True)
    backup = state_dir / "original-mscms.dll"
    record = state_dir / "mscms-patch.json"
    if backup.exists() or record.exists():
        raise ValueError("Backup or manifest already exists; refusing to overwrite recovery data")
    with backup.open("xb") as stream:
        stream.write(original)
    manifest["backup"] = str(backup)
    with record.open("x", encoding="utf-8") as stream:
        json.dump(manifest, stream, indent=2)
        stream.write("\n")
    temporary = None
    try:
        with tempfile.NamedTemporaryFile(prefix=".mscms-repair-", dir=target.parent, delete=False) as stream:
            temporary = Path(stream.name)
            stream.write(data)
        shutil.copystat(shared, temporary)
        if not target.is_symlink() or os.readlink(target) != original_link or shared.read_bytes() != original:
            raise ValueError("Target or shared runner changed during preparation; refusing replacement")
        os.replace(temporary, target)  # Replace the symlink itself; never follow it for writes.
    finally:
        if temporary is not None and temporary.exists():
            temporary.unlink()
    if shared.read_bytes() != original:
        raise RuntimeError("Shared runner changed unexpectedly")
    return {"mode": "applied", **manifest}


def restore(record_path):
    record = json.loads(Path(record_path).read_text())
    target = Path(record["target"])
    if target.is_symlink() or sha256(target.read_bytes()) != PATCHED_SHA256:
        raise ValueError("Target no longer matches this repair; refusing restore")
    shared = Path(record["shared_proton_file"])
    if sha256(shared.read_bytes()) != ORIGINAL_SHA256:
        raise ValueError("Shared runner changed since repair; review the new Proton version first")
    descriptor, name = tempfile.mkstemp(prefix=".mscms-restore-", dir=target.parent)
    os.close(descriptor)
    temporary = Path(name)
    try:
        temporary.unlink()
        temporary.symlink_to(record["original_link"])
        os.replace(temporary, target)
    finally:
        if temporary.is_symlink() or temporary.exists():
            temporary.unlink()
    return {"mode": "restored", "target": str(target)}


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    operation = parser.add_mutually_exclusive_group(required=True)
    operation.add_argument("--target", type=Path, help="Prefix drive_c/windows/system32/mscms.dll symlink")
    operation.add_argument("--restore", type=Path, metavar="MANIFEST", help="Restore from a previous local-state manifest")
    parser.add_argument("--state-dir", type=Path, default=Path("local-state/mscms"))
    parser.add_argument("--apply", action="store_true", help="Write the patch; target mode otherwise only inspects")
    args = parser.parse_args()
    if args.restore and args.apply:
        parser.error("--restore already writes; do not combine with --apply")
    try:
        result = restore(args.restore) if args.restore else apply(args.target, args.state_dir, args.apply)
    except (OSError, ValueError, struct.error) as exc:
        parser.exit(1, f"Refused: {exc}\n")
    print(json.dumps(result, indent=2))


if __name__ == "__main__":
    main()
