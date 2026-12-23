"""Tests for scripts/patch_mscms_proton.py (all writes stay in temporary directories)."""
import importlib.util
import json
import os
from pathlib import Path
import subprocess
import sys
import tempfile
import unittest

ROOT = Path(__file__).resolve().parents[1]
spec = importlib.util.spec_from_file_location("patch_mscms_proton", ROOT / "scripts/patch_mscms_proton.py")
mod = importlib.util.module_from_spec(spec)
spec.loader.exec_module(mod)

SHA_20261221 = "513d013bc733f069b1a841352997726ceba882554c5403e0349584a5ba34ebbf"
PATCHED_20261221 = "9495968abc33a864a86fce9538bf83cd657d9b1eaab7d6f8504063188a39648c"


class Guards(unittest.TestCase):
    def test_unknown_binary_is_rejected(self):
        with self.assertRaisesRegex(ValueError, "Unsupported"):
            mod.patched_bytes(b"unknown build")

    def test_regular_file_is_never_overwritten_by_apply(self):
        with tempfile.TemporaryDirectory() as tmp:
            base = Path(tmp)
            target = base / "mscms.dll"
            target.write_bytes(b"do not overwrite")
            with self.assertRaisesRegex(ValueError, "symlink"):
                mod.apply(target, base / "state", True)
            self.assertEqual(target.read_bytes(), b"do not overwrite")
            self.assertFalse((base / "state").exists())

    def test_corrupted_stub_is_rejected_when_reference_given(self):
        ref = os.environ.get("MSCMS_20261221_REFERENCE")
        if not ref:
            self.skipTest("MSCMS_20261221_REFERENCE not provided")
        raw = bytearray(Path(ref).read_bytes())
        self.assertEqual(mod.sha256(raw), SHA_20261221)
        raw[4840] ^= 0xFF
        with self.assertRaises(ValueError):
            mod.patched_bytes(bytes(raw))

    def test_20261221_offline_copy_and_guards(self):
        ref = os.environ.get("MSCMS_20261221_REFERENCE")
        if not ref:
            self.skipTest("MSCMS_20261221_REFERENCE not provided")
        ref_path = Path(ref)
        self.assertEqual(mod.sha256(ref_path.read_bytes()), SHA_20261221)
        with tempfile.TemporaryDirectory() as tmp:
            base = Path(tmp)
            src_copy = base / "src-mscms.dll"
            src_copy.write_bytes(ref_path.read_bytes())
            out_file = base / "out" / "mscms.dll"
            res = mod.patch_file(src_copy, out_file)
            self.assertEqual(res["mode"], "file-written")
            self.assertEqual(res["patched_sha256"], PATCHED_20261221)
            self.assertEqual(mod.sha256(out_file.read_bytes()), PATCHED_20261221)
            self.assertEqual(mod.sha256(src_copy.read_bytes()), SHA_20261221)
            with self.assertRaisesRegex(ValueError, "overwrite"):
                mod.patch_file(src_copy, out_file)
            with self.assertRaisesRegex(ValueError, "differ"):
                mod.patch_file(src_copy, src_copy)
            with self.assertRaises(ValueError):
                mod.patch_file(base / "nonexistent.dll", base / "never.dll")
            self.assertFalse((base / "never.dll").exists())

    def test_20261221_symlink_apply_and_restore_roundtrip(self):
        ref = os.environ.get("MSCMS_20261221_REFERENCE")
        if not ref:
            self.skipTest("MSCMS_20261221_REFERENCE not provided")
        original = Path(ref).read_bytes()
        self.assertEqual(mod.sha256(original), SHA_20261221)
        with tempfile.TemporaryDirectory() as tmp:
            base = Path(tmp)
            shared = base / "shared-mscms.dll"
            shared.write_bytes(original)
            prefix = base / "prefix"
            prefix.mkdir()
            target = prefix / "mscms.dll"
            target.symlink_to(shared)
            state = base / "state"
            dry = mod.apply(target, state, False)
            self.assertEqual(dry["mode"], "inspect")
            self.assertTrue(target.is_symlink())
            self.assertFalse(state.exists())
            applied = mod.apply(target, state, True)
            self.assertEqual(applied["mode"], "applied")
            self.assertFalse(target.is_symlink())
            self.assertEqual(mod.sha256(target.read_bytes()), PATCHED_20261221)
            self.assertEqual(mod.sha256(shared.read_bytes()), SHA_20261221)
            with self.assertRaises(ValueError):
                mod.apply(target, state, True)
            rec_file = state / "mscms-patch.json"
            rec = json.loads(rec_file.read_text(encoding="utf-8"))
            rec["patched_sha256"] = "0" * 64
            bad_rec = state / "tampered.json"
            bad_rec.write_text(json.dumps(rec), encoding="utf-8")
            with self.assertRaises(ValueError):
                mod.restore(bad_rec)
            self.assertFalse(target.is_symlink())
            # Tampered original_link pointing elsewhere must be rejected BEFORE replacing target
            decoy = base / "decoy-mscms.dll"
            decoy.write_bytes(original)
            rec2 = json.loads(rec_file.read_text(encoding="utf-8"))
            rec2["original_link"] = str(decoy)
            bad_rec2 = state / "tampered-link.json"
            bad_rec2.write_text(json.dumps(rec2), encoding="utf-8")
            with self.assertRaises(ValueError):
                mod.restore(bad_rec2)
            self.assertFalse(target.is_symlink())
            self.assertEqual(mod.sha256(target.read_bytes()), PATCHED_20261221)
            # Symlinked --state-dir pointing into prefix DLL directory must be rejected
            state_link = base / "state-link"
            state_link.symlink_to(target.parent, target_is_directory=True)
            target.unlink()
            target.symlink_to(shared)
            with self.assertRaises(ValueError):
                mod.apply(target, state_link, True)
            self.assertTrue(target.is_symlink())
            target.unlink()
            target.write_bytes(mod.patched_bytes(original)[0])
            mod.restore(rec_file)
            self.assertTrue(target.is_symlink())
            self.assertEqual(target.resolve(), shared)
            self.assertEqual(mod.sha256(shared.read_bytes()), SHA_20261221)

    def test_cli_inspect_and_bad_args_fail_cleanly(self):
        script = ROOT / "scripts/patch_mscms_proton.py"
        with tempfile.TemporaryDirectory() as tmp:
            base = Path(tmp)
            fake = base / "mscms.dll"
            fake.write_bytes(b"bad")
            r = subprocess.run([sys.executable, "-B", str(script), "--patch-in", str(fake), "--patch-out", str(base / "o.dll")],
                               capture_output=True, text=True, timeout=15)
            self.assertEqual(r.returncode, 1)
            self.assertIn("Refused:", r.stderr)
            self.assertFalse((base / "o.dll").exists())
            r2 = subprocess.run([sys.executable, "-B", str(script), "--patch-in", str(fake)],
                                capture_output=True, text=True, timeout=15)
            self.assertNotEqual(r2.returncode, 0)


if __name__ == "__main__":
    unittest.main()
