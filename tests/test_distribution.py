# SPDX-License-Identifier: GPL-3.0-only
"""Packaging regression. No host, DLL or game required."""
from pathlib import Path
import sys
from tempfile import TemporaryDirectory
from unittest import TestCase, main, mock
import zipfile

sys.path.insert(0, str(Path(__file__).resolve().parents[1]))
import build


class Manual(TestCase):
    def test_only_plugin_tree_in_player_archive(self):
        with TemporaryDirectory() as folder:
            base = Path(folder)
            release = base / "release"
            release.mkdir()
            for name in ("setup", "animation-manager"):
                (release / name).write_bytes(b"fixture")
            for name in build.BASE_FILES:
                (base / name).write_bytes(name.encode("ascii"))
            guides = {name: b"guide" for name in (
                "README.md", "ANIMATIONS.md", "CONTROLS.md", "NOTICE.md",
                "LICENSE", "third_party/vise/LICENSE")}
            with mock.patch.object(build, "check_module") as check:
                build.package(base, guides, release)
                check.assert_called_once_with(base)
            with zipfile.ZipFile(next(release.glob("*-Manual.zip"))) as archive:
                self.assertCountEqual(archive.namelist(), [
                    *guides, "plugins/AdultEnterprise.asi",
                    "plugins/AdultEnterprise.manifest.json"])
                for name in build.BASE_FILES:
                    self.assertEqual(archive.read("plugins/" + name), name.encode("ascii"))


if __name__ == "__main__":
    main()
