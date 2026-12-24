# SPDX-License-Identifier: GPL-3.0-only
"""Synthetic pack and crash tests. No game files or actual animation data."""
from pathlib import Path
import hashlib
import json
import os
import stat
import sys
from tempfile import TemporaryDirectory
from unittest import TestCase, main, mock
import zipfile

sys.path.insert(0, str(Path(__file__).resolve().parents[1] / "tools/library"))

import game
import library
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


class Larp(Lab):
    """Exercise the real selection and lock code with data-only runtime headers."""
    def setUp(self):
        super().setUp()
        self.runtime = self.root / "bin"
        self.plugins = self.runtime / "plugins"
        self.ini = self.runtime / "vise.ini"
        self.enterContext(mock.patch.dict(os.environ, {
            "LOCALAPPDATA": str(self.root / "local"), "LARP_MODS_DIR": str(self.root / "custom")
        }))
        for folder, table in ((self.runtime, game.HOST), (self.plugins, game.AE)):
            self.enterContext(mock.patch.dict(table))
            for name in table:
                p = folder / name
                p.parent.mkdir(parents=True, exist_ok=True)
                data = name.encode()
                p.write_bytes(data)
                table[name] = hashlib.sha256(data).hexdigest()
        self.ini.write_bytes(b"[vise]\r\n")
        self.header = b"MZ" + bytes(58) + (64).to_bytes(4, "little") + b"PE\0\0\x64\x86" + bytes(18)
        (self.runtime / "larp.exe").write_bytes(self.header)
        (self.root / "larp-launcher.exe").write_bytes(self.header)

    def test_root_bin_and_multiple_variants(self):
        (self.runtime / "larp-znver5.exe").write_bytes(self.header)
        (self.plugins / "WorkIssues.asi").write_bytes(b"client")
        for selected in (self.root, self.runtime):
            with game.locked(selected) as runner:
                store = storage.Store(runner)
                self.assertEqual(store.base, self.plugins / "AdultEnterprise")
                self.assertEqual(store.home, self.runtime / "AdultEnterprise.Library")
                self.assertEqual(store.status()["status"], "empty")
        self.assertFalse((self.root / "mods").exists())
        self.assertFalse((self.runtime / "mods").exists())

    def test_standalone_and_custom_plugins(self):
        direct = self.root / "standalone"
        self.runtime.rename(direct)
        (direct / "larp.exe").rename(direct / "cnf-larp-avx.exe")
        (direct / "vise.ini").write_bytes(
            b"\xef\xbb\xbf[VISE]\nPlugins_Dir = extra\\AE plugins#comment\n[luau]\nplugins_dir=other\n")
        folder = direct / "extra/AE plugins"
        folder.parent.mkdir()
        (direct / "plugins").rename(folder)
        (folder / "AdultEnterprise/data").mkdir(parents=True)
        with game.locked(direct) as runner:
            store = storage.Store(runner)
            self.assertEqual(store.base, folder / "AdultEnterprise")
            self.assertEqual(store.status()["status"], "unmanaged")

    def test_runner_ambiguity_and_invalid_header(self):
        other = self.root / "larp.exe"
        other.write_bytes(self.header)
        for selected in (self.root, self.runtime):
            with self.assertRaises(Problem):
                library.execute("inspect", selected)
        other.unlink()
        exe = self.runtime / "larp.exe"
        exe.rename(self.runtime / "larp-helper.exe")
        with self.assertRaises(Problem):
            library.execute("inspect", self.root)
        exe.write_bytes(b"MZ")
        with self.assertRaises(Problem):
            library.execute("inspect", self.root)

    def test_host_and_provider_pins(self):
        for folder, table in ((self.runtime, game.HOST), (self.plugins, game.AE)):
            for name in table:
                with self.subTest(name=name):
                    p = folder / name
                    p.write_bytes(b"different")
                    with self.assertRaises(Problem):
                        game.check_game(self.runtime)
                    p.write_bytes(name.encode())

    def test_configuration_boundaries(self):
        for value in ("../mods", "C:\\other", "AUX.txt", "mods", "scripts", "profiles", "AdultEnterprise.Library",
                      "AE-WorkIssues-0.5.0", "AdultEnterprise.backup", "plugins\nplugins_dir=plugins"):
            with self.subTest(value=value), self.assertRaises(Problem):
                self.ini.write_text("[vise]\nplugins_dir=" + value)
                game.plugin_folder(self.runtime)
        for option in ("game_tick=fixed", "profiles_dir=alternate", "game_ui_phone=false",
                       "game_ui_text=0", "enable_save_blob=0"):
            with self.subTest(option=option), self.assertRaises(Problem):
                self.ini.write_text("[vise]\n" + option)
                game.plugin_folder(self.runtime)

    def test_conflicting_copies_and_pending_pair(self):
        for name in ("mods/AdultEnterprise.asi", "bin/mods/AdultEnterprise.manifest.json",
                     "bin/plugins/OStimGTA.asi", "bin/compat/ViceHook.dll", "bin/xinput1_4_orig.dll",
                     "local/larp/mods/AdultEnterprise.asi", "custom/WorkIssues.asi",
                     "bin/AE-WorkIssues-0.5.0/pending.json"):
            p = self.root / name
            p.parent.mkdir(exist_ok=True, parents=True)
            p.write_bytes(b"keep")
            with self.subTest(name=name), self.assertRaises(Problem):
                game.check_game(self.runtime)
            self.assertEqual(p.read_bytes(), b"keep")
            p.unlink()

    def test_active_setup(self):
        journal = self.runtime / "AdultEnterprise.backup/active.json"
        journal.parent.mkdir()
        prior = dict.fromkeys((*game.AE, "AdultEnterprise", "AdultEnterprise.ini"))
        state = dict(schema=2, id="1"*32, version=game.VERSION, phase="active", plugins="plugins",
                     prior=prior, sha256=game.AE | {"OStimGTA.asi": None},
                     directories=game.directory_key(self.runtime, self.plugins))
        journal.write_text(json.dumps(state))
        self.assertEqual(library.execute("inspect", self.root)["status"], "empty")
        for edit in (dict(schema=1), dict(phase="staging"), dict(plugins="other"),
                     dict(sha256={}), dict(directories="0"*48)):
            journal.write_text(json.dumps(state | edit))
            with self.assertRaises(Problem):
                game.check_game(self.runtime)

    def test_paired_catalog_is_read_only(self):
        pair = self.runtime / game.PAIR
        parked = pair / "parked"
        parked.mkdir(parents=True)
        (self.plugins / "WorkIssues/locales").mkdir(parents=True)
        for name in ("WorkIssues.ini", "locales/en.ini", "locales/pt-BR.ini"):
            (self.plugins / "WorkIssues" / name).write_bytes(b"client-config")
        client = self.plugins / "WorkIssues.asi"
        client.write_bytes(b"client")
        self.enterContext(mock.patch.object(game, "PAIR_CLIENT", packs.file_hash(client)))
        proof = dict(schema=1, version="0.5.0",
                     result=dict(floor=2, scenes=2, clips=4, gestures=["hug", "kiss"]))
        for name, field in (("animations/manifest.json", "manifest"), ("data/contact_tracks.bin", "contact_map")):
            item = self.plugins / "AdultEnterprise" / name
            item.parent.mkdir(parents=True)
            item.write_bytes(b"catalog")
            proof[field] = packs.file_hash(item)
        gestures = self.plugins / "AdultEnterprise/data/scenes/OStim/OStim2P/MF/sensual"
        gestures.mkdir(parents=True)
        for name in ("OStim2PStandingHugMF.json", "OStim2PStandingKissMF.json"):
            (gestures / name).write_bytes(b"{}")
        entries = {k: game.identity(self.plugins / k, "." not in k)
                   for k in (*game.AE, "WorkIssues.asi", "AdultEnterprise", "WorkIssues")}
        record = dict(schema=1, archive=game.PAIR_ARCHIVE, runner=game.identity(self.runtime),
                      plugins=game.identity(self.plugins), parked=game.identity(parked), entries=entries,
                      catalog=proof)
        (pair / "pair.json").write_text(json.dumps(record))
        self.assertEqual(library.execute("inspect", self.root)["status"], "paired")
        with mock.patch.object(library, "verify_catalog", return_value={"clips": 1}):
            self.assertEqual(library.execute("verify", self.root)["status"], "verified")
        store = storage.Store(self.runtime)
        for action in (store.begin, store.restore, lambda: store.restore(recovery=True)):
            with self.assertRaisesRegex(Problem, "read-only"):
                action()
        self.assertFalse(store.home.exists())
        item.write_bytes(b"changed")
        with self.assertRaises(Problem):
            library.execute("inspect", self.root)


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
