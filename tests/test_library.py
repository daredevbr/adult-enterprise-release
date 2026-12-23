# SPDX-License-Identifier: GPL-3.0-only
"""Synthetic pack and crash tests. No game files or actual animation data."""
from pathlib import Path
import os
import stat
import sys
from tempfile import TemporaryDirectory
from unittest import TestCase, main, mock
import zipfile

sys.path.insert(0, str(Path(__file__).resolve().parents[1] / "tools/library"))

import game
import packs
import storage
from packs import Problem

MAGIC = bytes.fromhex("57e0e05710c0c010")
MOTION = "Data/meshes/actors/character/animations/OStim/OStim1PStandingM_0.hkx"
SCENE = "Data/SKSE/Plugins/OStim/scenes/Test.json"
EXAMPLE = {MOTION: MAGIC, SCENE: b'{"speeds":[{"animation":"Test"}]}', "LICENSE": b"test"}
TABLE = dict(id="1"*64, label="OStim", name="base.zip")


class Lab(TestCase):
    def setUp(self):
        temp = TemporaryDirectory()
        self.addCleanup(temp.cleanup)
        self.root = Path(temp.name).resolve()

    def archive(self, files, name="fixture.zip"):
        path = self.root / name
        with zipfile.ZipFile(path, "w") as z:
            for key, value in files.items():
                z.writestr(key, value)
        return path

    def install(self, files, dest="out", base=True):
        return packs.import_pack(self.archive(files), self.root / dest, base=base)


class Selection(Lab):
    def test_conversion_rejects_nonempty_destination(self):
        import convert_ostim
        keep = self.root / "keep.txt"
        keep.write_bytes(b"preserve")
        with self.assertRaisesRegex(ValueError, "empty staging directory"):
            convert_ostim.run_conversion(str(self.root), None, str(self.root))
        self.assertEqual(keep.read_bytes(), b"preserve")
        self.assertEqual(list(self.root.iterdir()), [keep])

    def test_denied_paths(self):
        for key in ("../file", "/root/a", r"\\bad\file", "nAmE:stream", "C:/outside",
                    "x//y", "AUX.txt", "lpt1.hkx", "a /f", "a./b", r"c\..\f", "a\0b", "a\u202eb"):
            with self.subTest(key=key), self.assertRaises(Problem):
                packs.parts(key)

    def test_archive_escape(self):
        with self.assertRaises(Problem):
            self.install({**EXAMPLE, "meshes/../outside.hkx": MAGIC})
        self.assertFalse((self.root / "outside.hkx").exists())

    def test_case_collision(self):
        with self.assertRaises(Problem):
            self.install({**EXAMPLE, SCENE.lower(): b"{}"})

    def test_mixed_folder_spelling(self):
        digest = self.install({**EXAMPLE, SCENE.lower().replace("test.json", "other.json"): b"{}"})
        self.assertEqual(digest, storage.stamp(self.root / "out"))

    def test_link(self):
        link = zipfile.ZipInfo("meshes/link.hkx")
        link.create_system = 3
        link.external_attr = (stat.S_IFLNK | 0o777) << 16
        with self.assertRaises(Problem):
            self.install({link: b"../file"})

    def test_ignore_code_and_addon_art(self):
        data = {**EXAMPLE, "scripts/input.py": b"never", "unwanted.dll": b"never",
                "Interface/OStim/icons/thing.dds": b"never", "run.exe": b"never"}
        digest = self.install(data, base=False)
        dest = self.root / "out"
        self.assertEqual(storage.stamp(dest), digest)
        self.assertTrue((dest / "_notices/LICENSE.txt").is_file())
        self.assertFalse(any(b"never" in p.read_bytes() for p in dest.rglob("*") if p.is_file()))
        self.assertEqual((dest / "SKSE/Plugins/OStim/scenes/Test.json").read_bytes(), data[SCENE])

    def test_folder_and_zip_same_files(self):
        from_zip = self.install(EXAMPLE)
        source = self.root / "source"
        for path, value in EXAMPLE.items():
            f = source / path
            f.parent.mkdir(exist_ok=True, parents=True)
            f.write_bytes(value)
        self.assertEqual(from_zip, packs.import_pack(source, self.root / "folder", base=True))
        self.assertEqual((source / MOTION).read_bytes(), MAGIC)

    def test_bad_scene_entries(self):
        for i, bad in enumerate([b'{"speeds":[{"animation":"../foreign"}]}',
                                 b'{"icon":"D:/foreign"}', b'{"id":Infinity}', b'{"speed":1e400}']):
            with self.subTest(i=i), self.assertRaises(Problem):
                self.install({**EXAMPLE, SCENE: bad}, "bad" + str(i))

    def test_missing_or_invalid_motion(self):
        for i, data in enumerate([{SCENE: b"{}"}, {MOTION: MAGIC}, {**EXAMPLE, MOTION: b"binary"}]):
            with self.subTest(i=i), self.assertRaises(Problem):
                self.install(data, str(i))

    def test_oversize(self):
        with mock.patch.object(packs, "MAX_TOTAL", 1), self.assertRaises(Problem):
            self.install(EXAMPLE)

    def test_no_xml_entities(self):
        import inspect_hkx
        with self.assertRaises(ValueError):
            inspect_hkx.parse_hkx_xml("fixture.hkx", b'<?xml version="1.0"?><!DOCTYPE x><x/>')

    def test_bad_receipt_values(self):
        for bad in [TABLE | {"id": "../outside"}, TABLE | {"name": "a:b"}, TABLE | {"label": "wrong"}]:
            with self.assertRaises(Problem):
                storage.validate_packs([bad])
        with self.assertRaises(Problem):
            packs.loads('{"id":1,"id":2}', True)

    def test_gesture_roles_and_clips(self):
        scene = dict(actors=[dict(intendedSex="male"), dict(intendedSex="female")],
                     speeds=[dict(animation="G")], actions=[dict(actor=0, target=1, type="kissing")])
        clips = {"g_0": 2, "g_1": 2}
        self.assertEqual(game.analyze(scene, clips), (True, {"kiss", "kissing"}))
        self.assertEqual(game.analyze(scene | dict(isTransition=True), clips), (False, set()))
        self.assertFalse(game.analyze(scene | dict(furniture="bed"), clips)[0])
        self.assertFalse(game.analyze(scene | dict(noRandomSelection=True), clips)[0])
        self.assertFalse(game.analyze(scene | dict(actors=list(reversed(scene["actors"]))), clips)[0])
        self.assertFalse(game.analyze(scene | dict(actions=[dict(actor=1, target=0, type="hug")]), clips)[1])
        self.assertFalse(game.analyze(scene, clips | {"g_1": 0})[0])
        with self.assertRaises(Problem):
            game.analyze(scene, {"g_0": 2})


class CutPower(BaseException):
    pass


class Recovery(Lab):
    def setUp(self):
        super().setUp()
        for key, override in (("check_game", lambda root: root / "game"), ("stopped", lambda: None)):
            p = mock.patch.object(storage, key, override)
            p.start()
            self.addCleanup(p.stop)

    def prepare(self, name, existing=True):
        root = self.root / name
        root.mkdir()
        store = storage.Store(root)
        store.base.mkdir()
        (store.base / "alignment.json").write_bytes(b"original")
        if existing:
            for i, key in enumerate(storage.FOLDERS):
                d = store.base / key
                d.mkdir()
                (d / "test").write_bytes(b"before" if i % 2 == 0 else b"same")
        tx, state, old = store.begin(replace=True)
        for i, key in enumerate(storage.FOLDERS):
            d = tx / "new" / key
            d.mkdir()
            (d / "test").write_bytes(b"after" if i % 2 == 0 else b"same")
        return store, tx, old

    @staticmethod
    def cut(step):
        calls = iter(range(1, 100))
        def callback():
            if next(calls) == step:
                raise CutPower
        return callback

    def test_recovery_at_every_move(self):
        for mode in ("commit", "restore"):
            for exists in (True, False):
                count = len(storage.FOLDERS) * (1 + int(exists)) + 1
                for i in range(1, count + 1):
                    key = mode + str(exists) + str(i)
                    with self.subTest(key=key):
                        store, tx, old = self.prepare(key, exists)
                        if mode == "restore":
                            store.commit(tx, old, [TABLE], {})
                        with self.assertRaises(CutPower):
                            if mode == "commit":
                                store.commit(tx, old, [TABLE], {}, self.cut(i))
                            else:
                                store.restore(interrupt=self.cut(i))
                        self.assertEqual(store.status()["status"], "interrupted")
                        with self.assertRaises(Problem):
                            store.begin()
                        store.restore(recovery=True)
                        self.assertEqual(storage.stamps(store.base), old)
                        self.assertEqual((store.base / "alignment.json").read_bytes(), b"original")

    def test_chain(self):
        store, tx, old = self.prepare("chain")
        store.commit(tx, old, [TABLE], {})
        one = storage.stamps(store.base)
        second, _, current = store.begin()
        d = second / "new" / "data"
        d.mkdir()
        (d / "other").write_bytes(b"another version")
        store.commit(second, current, [TABLE], {})
        store.restore()
        self.assertEqual(storage.stamps(store.base), one)
        store.restore()
        self.assertEqual(storage.stamps(store.base), old)

    def test_refuse_external_change(self):
        store, tx, old = self.prepare("edit")
        store.commit(tx, old, [TABLE], {})
        (store.base / "animations/test").write_bytes(b"user")
        edited = storage.stamps(store.base)
        with self.assertRaises(Problem):
            store.restore()
        self.assertEqual(storage.stamps(store.base), edited)
        self.assertFalse(store.pending.exists())

    def test_ordinary_failure_rolls_back(self):
        store, tx, old = self.prepare("failure")
        def fail():
            raise OSError("fixture")
        with self.assertRaises(OSError):
            store.commit(tx, old, [TABLE], {}, fail)
        self.assertEqual(storage.stamps(store.base), old)
        self.assertFalse(store.pending.exists())

    def test_cache_mismatch(self):
        store, tx, old = self.prepare("cache")
        with self.assertRaises(Problem):
            store.cache(TABLE)
        self.assertEqual(storage.stamps(store.base), old)


if __name__ == "__main__":
    main()
