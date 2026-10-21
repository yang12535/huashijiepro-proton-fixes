"""Recovery/scope checks against a caller-provided, read-only original DLL.

Run with MSCMS_REFERENCE=/path/to/shared/original/mscms.dll python3 -m unittest discover -s tests
No real prefix or runner file is modified by these tests.
"""
import importlib.util
import os
from pathlib import Path
import tempfile
import unittest

spec = importlib.util.spec_from_file_location("patch", Path(__file__).parents[1] / "scripts/patch_mscms.py")
patch = importlib.util.module_from_spec(spec)
spec.loader.exec_module(patch)


class Guards(unittest.TestCase):
    def test_unknown_binary_is_rejected(self):
        with self.assertRaisesRegex(ValueError, "Unsupported"):
            patch.patched_bytes(b"unknown build")

    def test_regular_file_is_never_overwritten(self):
        with tempfile.TemporaryDirectory() as tmp:
            target = Path(tmp) / "mscms.dll"
            target.write_bytes(b"do not overwrite")
            with self.assertRaisesRegex(ValueError, "symlink"):
                patch.apply(target, Path(tmp) / "state", True)
            self.assertEqual(target.read_bytes(), b"do not overwrite")

    @unittest.skipUnless(os.environ.get("MSCMS_REFERENCE"), "MSCMS_REFERENCE not provided")
    def test_prefix_only_patch_dry_run_and_restore(self):
        original = Path(os.environ["MSCMS_REFERENCE"]).read_bytes()
        self.assertEqual(patch.sha256(original), patch.ORIGINAL_SHA256)
        with tempfile.TemporaryDirectory() as tmp:
            base = Path(tmp)
            shared = base / "shared-mscms.dll"
            shared.write_bytes(original)
            prefix = base / "prefix"
            prefix.mkdir()
            target = prefix / "mscms.dll"
            target.symlink_to(shared)
            state = base / "state"
            self.assertEqual(patch.apply(target, state)["mode"], "inspect")
            self.assertTrue(target.is_symlink())
            self.assertFalse(state.exists())
            patch.apply(target, state, True)
            self.assertFalse(target.is_symlink())
            self.assertEqual(patch.sha256(target.read_bytes()), patch.PATCHED_SHA256)
            self.assertEqual(shared.read_bytes(), original)
            self.assertEqual((state / "original-mscms.dll").read_bytes(), original)
            with self.assertRaisesRegex(ValueError, "symlink"):
                patch.apply(target, state, True)
            patch.restore(state / "mscms-patch.json")
            self.assertTrue(target.is_symlink())
            self.assertEqual(target.resolve(), shared)
            self.assertEqual(shared.read_bytes(), original)


if __name__ == "__main__":
    unittest.main()
