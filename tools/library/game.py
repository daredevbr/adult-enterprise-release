# SPDX-License-Identifier: GPL-3.0-only
"""Windows file checks shared by CLI and UI. No DLL from a selected game is loaded."""
import contextlib
import ctypes as ct
from ctypes import wintypes as wt
import hashlib
import os
from pathlib import Path
import struct

from packs import Problem, require, checked, regular, file_hash, loads, clean_name, folder_files

AE = {
    "AdultEnterprise.asi": "46342cd93b0c6ae5d5d566314e64c3bd2bb0ef30604589b5f894a647245b4017",
    "AdultEnterprise.manifest.json": "dceeae5ac37cba520e627a09b532dbc4df7f5abb53489ac6dfc875fe6816b4b3",
}
HOST = {
    "xinput1_4.dll": "08359304fa3d924b9d0a73d32f9c16ebe27b3843f3f2a52a190901f6ac3a843e",
    "ViceHook.dll": "04768ef5b5bed125a4563e2d524cb4d3ae990cfa8bcb9552fb3d8cfa2518a68f",
    "vise_core.dll": "8e641290aebf516e4e10d52fa46ba48d5a5fdf8c528e8936376d9a52ed12a1e4",
    "vise-bundle.json": "e3cdf9c43cc3e041c176c94c3df8eff1ed917888427ce9ec2fb2a6254f7b8723",
}
GESTURES = {"ostim2pstandinghugmf": "hug", "ostim2pstandingkissmf": "kiss"}


def win(name, result, *args):
    fn = getattr(ct.WinDLL("kernel32", use_last_error=True), name)
    fn.argtypes, fn.restype = args, result
    return fn


class Process(ct.Structure):
    _fields_ = [("size", wt.DWORD), ("usage", wt.DWORD), ("pid", wt.DWORD),
                ("heap", ct.c_size_t), ("module", wt.DWORD), ("threads", wt.DWORD),
                ("parent", wt.DWORD), ("priority", wt.LONG), ("flags", wt.DWORD),
                ("name", wt.WCHAR * 260)]


def stopped():
    snapshot = win("CreateToolhelp32Snapshot", wt.HANDLE, wt.DWORD, wt.DWORD)(2, 0)
    require(snapshot and snapshot != wt.HANDLE(-1).value, "Can't check running apps.")
    try:
        info = Process()
        info.size = ct.sizeof(info)
        ok = win("Process32FirstW", wt.BOOL, wt.HANDLE, ct.POINTER(Process))(snapshot, ct.byref(info))
        require(ok, "Could not check if the game is closed.")
        advance = win("Process32NextW", wt.BOOL, wt.HANDLE, ct.POINTER(Process))
        while ok:
            require(info.name.casefold() not in {"vodka.exe", "game_scarlett_master.exe", "larp.exe"},
                    "Close the game and launcher before changing the animation library.")
            ok = advance(snapshot, ct.byref(info))
        require(ct.get_last_error() == 18, "Can't finish checking running apps.")
    finally:
        win("CloseHandle", wt.BOOL, wt.HANDLE)(snapshot)


@contextlib.contextmanager
def mutex(name):
    handle = win("CreateMutexW", wt.HANDLE, ct.c_void_p, wt.BOOL, wt.LPCWSTR)(None, False, name)
    require(handle, "Unable to open the setup lock.")
    try:
        code = win("WaitForSingleObject", wt.DWORD, wt.HANDLE, wt.DWORD)(handle, 0)
        require(code in (0, 128), "A setup tool is using this folder. Try again later.")
        try:
            yield
        finally:
            win("ReleaseMutex", wt.BOOL, wt.HANDLE)(handle)
    finally:
        win("CloseHandle", wt.BOOL, wt.HANDLE)(handle)


def canonical(folder):
    raw = Path(folder)
    require(raw.is_absolute() and len(raw.parts) > 1 and len(str(raw)) < 200,
            "Choose the VODKA folder on a local disk, ideally with a short path.")
    for p in raw.parts[1:]:
        clean_name(p)
    checked(raw)
    root = raw.resolve(strict=True)
    checked(root)
    require(win("GetDriveTypeW", wt.UINT, wt.LPCWSTR)(root.anchor) == 3,
            "Choose a folder on a local fixed drive.")
    return root


@contextlib.contextmanager
def locked(folder):
    root = canonical(folder)
    keys = list(dict.fromkeys(hashlib.sha256(str(p).upper().encode("utf-8")).hexdigest()
                              for p in (Path(folder), root)))
    with contextlib.ExitStack() as locks:
        for prefix in ("WorkIssues-", "TMHT-", "AdultEnterprise.Setup."):
            for key in keys:
                locks.enter_context(mutex("Local\\" + prefix + (key if prefix.endswith(".") else key.upper())))
        require(canonical(folder) == root, "The selected folder changed.")
        yield root


def exists(path):
    try:
        path.lstat()
        return True
    except FileNotFoundError:
        return False


def check_game(root):
    mods = root / "mods"
    regular(mods, True)
    require(regular(root / "vodka.exe").st_size, "Select the folder containing vodka.exe.")
    for path in (root / "vise.ini", root / "profiles/1.0.2.1.json"):
        require(exists(path), "Complete the VISE Runner Bundle installation first.")
        checked(path, False)
    for folder, hashes, message in (
        (root, HOST, "Install the official VISE 0.9.8 Runner Bundle with its included ViceHook."),
        (mods, AE, "Install the matching Adult Enterprise 0.5.0 release first.")):
        for name, value in hashes.items():
            file = folder / name
            require(exists(file) and file_hash(file) == value, message)
    require(not exists(mods / "OStimGTA.asi"), "Two scene providers found. Keep only Adult Enterprise.")
    base = mods / "AdultEnterprise"
    if exists(base):
        regular(base, True)
    return base


def check_contacts(path):
    from bake_contacts import fnv1a32
    require(32 <= regular(path).st_size <= 128 << 20, "Invalid contact map size.")
    raw = path.read_bytes()
    sig, ver, speeds, actors, contacts, chars, checksum, pad = struct.unpack_from("<4s7I", raw)
    require(sig == b"OCTK" and ver == 1 and pad == 0 and speeds > 0 and actors >= speeds
            and len(raw) == 32 + 16 * speeds + 12 * actors + 16 * contacts + chars
            and fnv1a32(raw[32:]) == checksum, "Invalid contact map. Rebuild the library.")
    return contacts


def check_clip(path):
    from convert_ostim import verify_oanim_file
    import numpy as np
    require(48 <= regular(path).st_size <= 32 << 20, "Unexpected clip size.")
    frames, bones, _, duration = verify_oanim_file(path)
    raw = path.read_bytes()
    slots = struct.unpack_from("<" + str(bones) + "I", raw, 48)
    require(len(set(slots)) == bones and max(slots) < 56, "Invalid skeleton slots.")
    xyz = np.ndarray((frames, 10), dtype="<f4", buffer=raw, offset=48 + bones * 4,
                     strides=(40 + bones * 8, 4))
    require(np.isfinite(xyz).all(), "Invalid motion coordinates.")
    return duration


def analyze(scene, durations):
    from convert_ostim import _resolve_actor_clip_stem
    actors = scene["actors"]
    speeds = scene["speeds"]
    require(1 <= len(actors) <= 8 and 1 <= len(speeds) <= 256,
            "Unsupported number of actors or speeds.")
    default = max(0, min(int(scene.get("defaultSpeed", 0)), len(speeds)-1))
    exact = True
    for i, speed in enumerate(speeds):
        require(isinstance(speed, dict) and float(speed.get("playbackSpeed", 1)) > 0,
                "Invalid playback speed.")
        clean_name(speed["animation"])
        for slot, actor in enumerate(actors):
            require(isinstance(actor, dict), "Invalid actor entry.")
            actual = _resolve_actor_clip_stem(scene, i, slot, durations.keys())
            require(actual in durations, "A scene references missing animation tracks.")
            if i == default:
                chosen = 0 if actor.get("singleSpeed") else default
                a = actor.get("animationIndex", -1)
                expected = speeds[chosen]["animation"].lower() + "_" + str(slot if a < 0 else a)
                exact &= actual == expected and durations[actual] > 0
    if (len(actors) != 2 or not exact or scene.get("destination") or scene.get("isTransition")
            or (scene.get("furniture") or "none").lower() != "none"):
        return False, set()
    if any((actor.get("intendedSex") or "").lower() not in ("", target)
           for actor, target in zip(actors, ("male", "female"))):
        return False, set()
    verbs = {action["type"].lower() for action in scene.get("actions", [])
             if action and action.get("performer", action.get("actor")) == 0 and action.get("target") == 1}
    if "kissing" in verbs:
        verbs.add("kiss")
    return not scene.get("noRandomSelection"), verbs


def verify_catalog(base, progress=lambda *a: None):
    regular(base, True)
    for d in ("animations", "data", "data/scenes"):
        regular(base / d, True)
    anim = base / "animations"
    path = anim / "manifest.json"
    require(regular(path).st_size <= 128 << 20, "Unexpected manifest size.")
    manifest = loads(path.read_bytes(), True)
    require(manifest.get("version") == 2, "Expected an OANM v2 library.")
    entries = manifest.get("animations", {})
    durations = {}
    for i, (key, _, path) in enumerate(folder_files(anim)):
        if path.suffix.lower() != ".oanim":
            continue
        name = path.stem.lower()
        require(len(key) == 1 and name not in durations and name in entries,
                "Duplicate clip name or a file missing from the index.")
        durations[name] = check_clip(path)
        if i % 50 == 0:
            progress("Checking clips", i, len(entries))
    require(len(durations) == len(entries) > 0, "Some clips are missing. Rebuild the library.")
    found, floor, ids, refs = set(), 0, set(), 0
    for key, size, path in folder_files(base / "data/scenes"):
        if path.suffix.lower() != ".json":
            continue
        name = path.stem.lower()
        require(name not in ids and size <= 4 << 20, "Duplicate or oversized scene definition.")
        ids.add(name)
        scene = loads(path.read_bytes(), True)
        eligible, verbs = analyze(scene, durations)
        refs += len(scene["actors"]) * len(scene["speeds"])
        floor += eligible
        if name in GESTURES and GESTURES[name] in verbs:
            found.add(GESTURES[name])
    require(found == {"hug", "kiss"}, "The base needs both directed gestures. Choose a complete OStim base.")
    require(floor, "No selectable, compatible floor scene was found.")
    contacts = check_contacts(base / "data/contact_tracks.bin")
    return dict(scenes=len(ids), clips=len(durations), tracks=refs, contacts=contacts,
                gestures=sorted(found), floor=floor)
