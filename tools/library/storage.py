# SPDX-License-Identifier: GPL-3.0-only
"""Move only the six managed folders and one receipt. Never replace the whole mod."""
from datetime import datetime, timezone
import hashlib
import json
import os
from pathlib import Path
import re
import shutil
import uuid

from game import exists, paired
from tools.ae_addons.controller import binding, check_game, check_history, stopped
from packs import HEX, clean_name, folder_files, regular, require, file_hash, tree_hash, loads

FOLDERS = ("animations", "data", "icons", "sounds", "translations", "pack-credits")
RECEIPT = "ae-library.json"
OWNED = (*FOLDERS, RECEIPT)
TX = re.compile(r"[0-9a-f]{32}")
LABEL = re.compile(r"(?:OStim|Pack_[0-9a-f]{12})")


def new_directory(path):
    if not exists(path):
        path.mkdir()
    regular(path, True)
    return path


def save_json(path, data):
    """Write next to its destination. A published journal is never overwritten."""
    raw = json.dumps(data, ensure_ascii=True, sort_keys=True, indent=2).encode() + b"\n"
    tmp = path.with_name("new-" + uuid.uuid4().hex)
    with tmp.open("xb") as f:
        f.write(raw)
        f.flush()
        os.fsync(f.fileno())
    tmp.rename(path)


def read_json(path):
    require(regular(path).st_size <= 256 * 1024, "Unexpected library record size.")
    obj = loads(path.read_bytes(), True)
    require(isinstance(obj, dict) and obj.get("schema") == 1,
            "Unknown library record. Keep your backups and check the version.")
    return obj


def stamp(path):
    if not exists(path):
        return None
    if path.name == RECEIPT:
        return file_hash(path)
    return tree_hash([("/".join(key), file_hash(f)) for key, _, f in folder_files(path)])


def stamps(directory, names=OWNED):
    if exists(directory):
        regular(directory, True)
    return {name: stamp(directory / name) for name in names}


def check_stamps(table, names=OWNED):
    require(isinstance(table, dict) and set(table) == set(names)
            and all(item is None or isinstance(item, str) and HEX.fullmatch(item)
                    for item in table.values()), "Malformed backup record.")


def valid_id(tx):
    require(isinstance(tx, str) and TX.fullmatch(tx), "Invalid operation ID.")
    return tx


def validate_packs(packs):
    require(isinstance(packs, list) and 1 <= len(packs) <= 32, "Choose one base and up to 31 packs.")
    ids = set()
    for i, item in enumerate(packs):
        uid = item["id"]
        require(HEX.fullmatch(uid) and uid not in ids and item["label"] ==
                ("OStim" if i == 0 else "Pack_" + uid[:12]), "Duplicate pack or invalid library record.")
        ids.add(uid)
        clean_name(item["name"])


def receipt(base):
    path = base / RECEIPT
    if not exists(path):
        return None
    obj = read_json(path)
    valid_id(obj["id"])
    check_stamps(obj["digests"], FOLDERS)
    validate_packs(obj["packs"])
    return obj


def verify_unchanged(state, base):
    if state:
        require(state["digests"] == stamps(base, FOLDERS),
                "Library files have changed since the last build. Check your backup before continuing.")


def clear_scratch(path):
    """Only for a work area created during this invocation, before any live moves."""
    if exists(path):
        regular(path, True)
        list(folder_files(path))  # reject links and special files before cleanup
        shutil.rmtree(path)


class Store:
    def __init__(self, root):
        self.root = root
        self.base = check_game(root)
        self.location = str(self.base.relative_to(root))
        self.read_only = paired(root)
        self.home = root / "AdultEnterprise.Library"
        self.pending = self.home / "pending.json"
        self.sources = self.home / "sources"
        self.history = self.home / "history"
        for p in (self.home, self.history, self.sources):
            if exists(p):
                regular(p, True)

    def status(self):
        if self.read_only:
            require(not exists(self.pending), "Resolve the interrupted library before using the paired installation.")
            return dict(status="paired", packs=[], restore=False)
        if exists(self.pending):
            return dict(status="interrupted", packs=[], restore=True)
        state = receipt(self.base)
        if state:
            return dict(status="installed", packs=state["packs"], restore=True,
                        id=state["id"], summary=state["summary"])
        if any(exists(self.base / name) for name in FOLDERS):
            return dict(status="unmanaged", packs=[], restore=False)
        return dict(status="empty", packs=[], restore=False)

    def writable(self):
        require(not self.read_only and not paired(self.root),
                "This pair is read-only. Restore it with its own manager before switching to AE 0.6.0.")

    def begin(self, replace=False):
        self.writable()
        stopped()
        require(not exists(self.pending), "Finish recovery first.")
        state = receipt(self.base)
        old = stamps(self.base)
        if state:
            require(all(old[k] == state["digests"][k] for k in FOLDERS),
                    "Local edits detected. Existing library untouched.")
        elif any(old.values()):
            require(replace, "Existing library found. Explicitly allow backup and replacement first.")
        for p in (self.home, self.history, self.sources):
            new_directory(p)
        tx = self.history / uuid.uuid4().hex
        tx.mkdir()
        (tx / "old").mkdir()
        (tx / "new").mkdir()
        return tx, state, old

    def archive_source(self, incoming, uid):
        require(HEX.fullmatch(uid), "Invalid source key.")
        dest = self.sources / uid
        if exists(dest):
            require(stamp(dest) == uid, "The local pack cache changed. Keep the original ZIP.")
            clear_scratch(incoming)
        else:
            incoming.rename(dest)
        return dest

    def cache(self, item):
        uid = item["id"]
        require(HEX.fullmatch(uid), "Invalid pack ID.")
        path = self.sources / uid
        require(stamp(path) == uid, "A cached source is missing or altered. Select the original pack again.")
        return path

    def commit(self, tx, old, packs, summary, interrupt=None):
        stage = tx / "new"
        validate_packs(packs)
        staged = stamps(stage, FOLDERS)
        save_json(stage / RECEIPT, dict(schema=1, id=tx.name, packs=packs,
                  created=datetime.now(timezone.utc).isoformat(), summary=summary, digests=staged))
        new = {**staged, RECEIPT: stamp(stage / RECEIPT)}
        data = dict(schema=1, id=tx.name, old=old, new=new, location=self.location, binding=binding())
        save_json(tx / "operation.json", data)
        require(stamps(self.base) == old, "The library changed during conversion. Nothing was replaced.")
        self.check_before_move(tx)
        save_json(self.pending, data)
        # A failure from here on leaves both sets and an explicit recovery path.
        try:
            for name in OWNED:
                if old[name]:
                    (self.base / name).rename(tx / "old" / name)
                    if interrupt:
                        interrupt()
                if new[name]:
                    (stage / name).rename(self.base / name)
                    if interrupt:
                        interrupt()
            require(stamps(self.base) == new and stamps(tx / "old") == old,
                    "The new library or backup failed verification.")
            self.pending.rename(tx / "installed.json")
        except Exception:
            self.restore(recovery=True)
            raise

    def check_before_move(self, tx):
        stopped()
        require(check_game(self.root) == self.base, "The deployment path changed.")
        self.writable()
        for p in (self.home, self.history, tx, tx / "old", tx / "new"):
            regular(p, True)
        new_directory(self.base)

    def restore(self, recovery=False, interrupt=None):
        self.writable()
        stopped()
        require(bool(exists(self.pending)) == recovery, "The pending operation changed. Refresh the folder.")
        tx_id = valid_id(read_json(self.pending)["id"] if recovery else
                         (receipt(self.base) or {}).get("id"))
        tx = self.history / tx_id
        for p in (self.home, self.history, tx, tx / "old", tx / "new"):
            regular(p, True)
        data = read_json(tx / "operation.json")
        require(data["id"] == tx_id and not exists(tx / "restored.json"), "Incorrect backup identity.")
        check_history(data, self.location)
        require(data.get("location", self.location) == self.location,
                "The VISE plugins folder changed. Restore the original plugins_dir before recovery.")
        if recovery:
            require(data == read_json(self.pending), "Inconsistent recovery record.")
        else:
            require(data == read_json(tx / "installed.json"), "No matching installed backup.")
        old, new = data["old"], data["new"]
        check_stamps(old)
        check_stamps(new)
        live, saved, saved_new = stamps(self.base), stamps(tx / "old"), stamps(tx / "new")
        if not recovery:
            require(live == new and saved == old and not any(saved_new.values()),
                    "The library or a backup was edited after installation. Restore stopped before writing.")
        # Locate by both position and digest. Identical before/after files are common.
        actions = []
        for name in reversed(OWNED):
            a, b, c = live[name], saved[name], saved_new[name]
            require(b is None or b == old[name], "Previous files have changed.")
            require(c is None or c == new[name], "Staged files have changed.")
            if c is None and new[name]:
                require(a == new[name], "Cannot identify the replacement files.")
                actions.append((self.base / name, tx / "new" / name))
                a = None
            if b:
                require(a is None, "Cannot restore over unrelated files.")
                actions.append((tx / "old" / name, self.base / name))
            else:
                require(a == old[name], "A previous file is missing or changed.")
        self.check_before_move(tx)
        if not recovery:
            save_json(self.pending, data)
        for source, dest in actions:
            source.rename(dest)
            if interrupt:
                interrupt()
        require(stamps(self.base) == old, "Restoration incomplete. Keep the history folder and retry recovery.")
        self.pending.rename(tx / "restored.json")
        return self.status()
