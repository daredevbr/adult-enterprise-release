# SPDX-License-Identifier: GPL-3.0-only
"""Packaging regression tests. No game or VISE installation required."""
from contextlib import redirect_stdout
from io import StringIO
from pathlib import Path
from tempfile import TemporaryDirectory
import sys
import unittest
from unittest import mock
import zipfile

sys.path.insert(0, str(Path(__file__).resolve().parents[1]))
import build


class Manual(unittest.TestCase):
    def test_exact_plugin_tree_and_portable_names(self):
        with TemporaryDirectory() as folder:
            base = Path(folder)
            release = base / "release"
            release.mkdir()
            for name in (build.STEM + "-Setup.exe", build.APP + ".exe"):
                (release / name).write_bytes(b"test")
            for name in build.BASE_FILES:
                (base / name).write_bytes(name.encode("ascii"))
            guides = {k: b"document" for k in ("README.md", "LEIA-ME.md", "ANIMATIONS.md",
                      "CONTROLS.md", "NOTICE.md", "LICENSE", "third_party/vise/LICENSE")}
            with mock.patch.object(build, "check_module") as check, redirect_stdout(StringIO()):
                build.package(base, guides, release)
                check.assert_called_once_with(base)
            with zipfile.ZipFile(release / (build.STEM + "-Manual.zip")) as archive:
                self.assertCountEqual(archive.namelist(), [*guides, *("plugins/" + n for n in build.BASE_FILES)])
                for name in build.BASE_FILES:
                    self.assertEqual(archive.read("plugins/" + name), name.encode("ascii"))
            self.assertEqual(len((release / "SHA256SUMS.txt").read_text("ascii").splitlines()), 4)
            with self.assertRaises(RuntimeError):
                build.check_module(base)

    def test_listed_sources(self):
        sources = build.sources()
        self.assertIn("source-list.txt", sources)
        self.assertEqual(len(sources), len(set(k.casefold() for k in sources)))
        for name in ("build.py", "build_library.py", "tools/library/main.py",
                     "tools/manager/FirstLibrary.cs", "tools/manager/LibraryImporter.cs",
                     "include/ae/runtime.h", "include/ae/onlygram.h", "include/ae/pair_dance.h",
                     "NOTICE.md", "LICENSE", "THIRD_PARTY.txt", "third_party/vise/LICENSE"):
            self.assertIn(name, sources)
        for name in sources:
            self.assertNotIn("..", name.split("/"))
            self.assertNotIn(Path(name).suffix.lower(),
                             {".zip", ".exe", ".asi", ".dll", ".hkx", ".oanim", ".wav", ".ini", ".pyc"})

    def test_reject_unknown_source_paths(self):
        with TemporaryDirectory() as folder, mock.patch.object(build, "ROOT", Path(folder)):
            for record in ("source-list.txt\nsource-list.txt\n", "../outside.txt\n"):
                (Path(folder) / "source-list.txt").write_text(record, encoding="ascii")
                with self.assertRaises(RuntimeError):
                    build.sources()


if __name__ == "__main__":
    unittest.main(verbosity=2)
