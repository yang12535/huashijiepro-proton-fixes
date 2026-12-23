#!/usr/bin/env python3
"""Patch prefix-local mscms.dll (WcsCreateIccProfile NULL fallback) for known Proton builds.

Supports Proton Experimental 11.0-20261014 and 11.0-20261221 builtin mscms.dll.
Never writes to shared Proton runner files. Default --target mode is inspect-only.
Also offers offline --patch-in/--patch-out to generate a new regular file from a local copy.
"""
import argparse
import hashlib
import json
import os
from pathlib import Path
import re
import shutil
import struct
import tempfile

UPSTREAM = "https://github.com/wine-mirror/wine/commit/6bf850b5815f3339ee306e8550aa2427f80e5849"
KNOWN_BUILDS = {
    "3793ea7418e8cf26160a4c1d5e140fb4c94cd8de5e3567d22355f17ae31656c8": {
        "proton_version": "experimental-11.0-20261014-x86_64",
        "patched_sha256": "68c9e587468c3e82f072ece3869fe6a50f1f215a3c8c0be1c9181eb8c3c50083",
    },
    "513d013bc733f069b1a841352997726ceba882554c5403e0349584a5ba34ebbf": {
        "proton_version": "experimental-11.0-20261221-x86_64",
        "patched_sha256": "9495968abc33a864a86fce9538bf83cd657d9b1eaab7d6f8504063188a39648c",
    },
}
EXPECTED_RVA = 0x12E8
STUB_HEAD = bytes.fromhex("48 83 ec 28")
PATCH_BYTES = bytes.fromhex("31 c0 c3")
MARKER = b"Local repair DLL"
HEX64_RE = re.compile(r"^[0-9a-f]{64}$")


def sha256(data):
    return hashlib.sha256(data).hexdigest()


def patched_bytes(original):
    original_sha = sha256(original)
    info = KNOWN_BUILDS.get(original_sha)
    if info is None:
        raise ValueError("Unsupported mscms.dll SHA256; refusing to patch an unverified Proton build")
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
    if rva != EXPECTED_RVA or data[offset:offset + 4] != STUB_HEAD:
        raise ValueError("Unexpected WcsCreateIccProfile RVA or stub bytes")
    if data[64:80] != b"Wine builtin DLL":
        raise ValueError("Unexpected builtin marker")
    data[offset:offset + 3] = PATCH_BYTES
    data[64:80] = MARKER
    patched_sha = sha256(data)
    if patched_sha != info["patched_sha256"]:
        raise ValueError("Patched image hash mismatch")
    meta = {
        "rva": hex(rva),
        "offset": offset,
        "proton_version": info["proton_version"],
        "original_sha256": original_sha,
        "patched_sha256": patched_sha,
    }
    return bytes(data), meta


def apply(target, state_dir, write=False):
    target = Path(os.path.abspath(target))
    if not target.is_symlink():
        raise ValueError("Target must be an untouched prefix symlink; refusing a regular file")
    original_link = os.readlink(target)
    shared = target.resolve(strict=True)
    original = shared.read_bytes()
    data, meta = patched_bytes(original)
    manifest = {
        "target": str(target),
        "original_link": original_link,
        "shared_proton_file": str(shared),
        "required_override": "WINEDLLOVERRIDES=mscms=n (or registry AppDefaults DllOverrides mscms=native)",
        "upstream_fix": UPSTREAM,
        **meta,
    }
    if not write:
        return {"mode": "inspect", **manifest}
    state_dir = Path(os.path.abspath(state_dir))
    if state_dir.resolve() in (target.parent.resolve(), shared.parent.resolve()):
        raise ValueError("State directory must be separate from the prefix and runner DLL directories")
    state_dir.mkdir(parents=True, exist_ok=True)
    try:
        state_dir.chmod(0o700)
    except OSError:
        pass
    backup = state_dir / "original-mscms.dll"
    record = state_dir / "mscms-patch.json"
    if backup.exists() or record.exists() or backup.is_symlink() or record.is_symlink():
        raise ValueError("Backup or manifest already exists; refusing to overwrite recovery data")
    with backup.open("xb") as stream:
        stream.write(original)
    backup.chmod(0o600)
    manifest["backup"] = str(backup)
    with record.open("x", encoding="utf-8") as stream:
        json.dump(manifest, stream, indent=2, ensure_ascii=False)
        stream.write("\n")
    record.chmod(0o600)
    temporary = None
    try:
        with tempfile.NamedTemporaryFile(prefix=".mscms-repair-", dir=target.parent, delete=False) as stream:
            temporary = Path(stream.name)
            stream.write(data)
        shutil.copystat(shared, temporary)
        if not target.is_symlink() or os.readlink(target) != original_link or shared.read_bytes() != original:
            raise ValueError("Target or shared runner changed during preparation; refusing replacement")
        os.replace(temporary, target)
        temporary = None
    finally:
        if temporary is not None and (temporary.exists() or temporary.is_symlink()):
            temporary.unlink()
    if sha256(shared.read_bytes()) != meta["original_sha256"]:
        raise RuntimeError("Shared runner changed unexpectedly")
    return {"mode": "applied", "mode_note": "replaced prefix symlink with local patched file", **manifest}


def patch_file(source, destination):
    source = Path(os.path.abspath(source))
    destination = Path(os.path.abspath(destination))
    if not source.is_file() or source.is_symlink():
        raise ValueError("--patch-in must be a regular source file")
    if source.resolve() == destination.resolve():
        raise ValueError("Output path must differ from input path")
    data, meta = patched_bytes(source.read_bytes())
    destination.parent.mkdir(parents=True, exist_ok=True)
    created = False
    try:
        with destination.open("xb") as stream:
            created = True
            stream.write(data)
        destination.chmod(0o644)
        if sha256(destination.read_bytes()) != meta["patched_sha256"] or sha256(source.read_bytes()) != meta["original_sha256"]:
            raise RuntimeError("Post-write verification failed")
    except FileExistsError as exc:
        raise ValueError("Destination already exists; refusing to overwrite") from exc
    except Exception:
        if created and destination.is_file() and not destination.is_symlink():
            try:
                destination.unlink()
            except OSError:
                pass
        raise
    return {"mode": "file-written", "output": str(destination), **meta}


def restore(record_path):
    record = json.loads(Path(record_path).read_text(encoding="utf-8"))
    patched_sha = str(record.get("patched_sha256", ""))
    original_sha = str(record.get("original_sha256", ""))
    if not HEX64_RE.match(patched_sha) or original_sha not in KNOWN_BUILDS:
        raise ValueError("Manifest contains unrecognized hashes")
    if KNOWN_BUILDS[original_sha]["patched_sha256"] != patched_sha:
        raise ValueError("Manifest hash pair is not a known original/patched pair")
    target = Path(record["target"])
    if target.is_symlink() or not target.is_file() or sha256(target.read_bytes()) != patched_sha:
        raise ValueError("Target no longer matches this repair; refusing restore")
    shared = Path(record["shared_proton_file"])
    if not shared.is_file() or sha256(shared.read_bytes()) != original_sha:
        raise ValueError("Shared runner changed since repair; review the new Proton version first")
    original_link = record.get("original_link")
    if not isinstance(original_link, str) or not original_link or "\x00" in original_link:
        raise ValueError("Manifest original_link is invalid")
    if Path(os.path.realpath(os.path.join(target.parent, original_link))) != shared.resolve():
        raise ValueError("Manifest original_link does not resolve to recorded shared_proton_file")
    descriptor, name = tempfile.mkstemp(prefix=".mscms-restore-", dir=target.parent)
    os.close(descriptor)
    temporary = Path(name)
    try:
        temporary.unlink()
        temporary.symlink_to(original_link)
        os.replace(temporary, target)
        temporary = None
    finally:
        if temporary is not None and (temporary.is_symlink() or temporary.exists()):
            temporary.unlink()
    if target.resolve() != shared.resolve() or sha256(shared.read_bytes()) != original_sha:
        raise RuntimeError("Post-restore verification failed")
    return {"mode": "restored", "target": str(target)}


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    operation = parser.add_mutually_exclusive_group(required=True)
    operation.add_argument("--target", type=Path, help="Prefix drive_c/windows/system32/mscms.dll symlink (inspect-only without --apply)")
    operation.add_argument("--restore", type=Path, metavar="MANIFEST", help="Restore a symlink from a previous state manifest")
    operation.add_argument("--patch-in", type=Path, help="Offline source mscms.dll regular file copy (requires --patch-out)")
    parser.add_argument("--patch-out", type=Path, help="New output file path for --patch-in (must not already exist)")
    parser.add_argument("--state-dir", type=Path, default=Path("local-state/mscms"))
    parser.add_argument("--apply", action="store_true", help="Write the symlink replacement in --target mode")
    args = parser.parse_args()
    if args.restore and args.apply:
        parser.error("--restore already writes; do not combine with --apply")
    if args.patch_in and args.apply:
        parser.error("--patch-in writes a new --patch-out file; do not combine with --apply")
    if args.patch_in and not args.patch_out:
        parser.error("--patch-in requires --patch-out")
    if args.patch_out and not args.patch_in:
        parser.error("--patch-out is only valid with --patch-in")
    try:
        if args.restore:
            result = restore(args.restore)
        elif args.patch_in:
            result = patch_file(args.patch_in, args.patch_out)
        else:
            result = apply(args.target, args.state_dir, args.apply)
    except (OSError, ValueError, struct.error, RuntimeError) as exc:
        parser.exit(1, f"Refused: {exc}\n")
    print(json.dumps(result, indent=2, ensure_ascii=False))


if __name__ == "__main__":
    main()
