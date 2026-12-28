# SPDX-License-Identifier: GPL-3.0-only
"""Windows file checks shared by CLI and UI. No DLL from a selected game is loaded."""
import contextlib
import ctypes as ct
from ctypes import wintypes as wt
import hashlib
import os
from pathlib import Path
import re
import struct

from packs import Problem, require, checked, regular, file_hash, loads, clean_name, folder_files

VERSION = "0.6.0"
AE = {
    "AdultEnterprise.asi": "02400fb9c596b712243a7b41773ed4e223e91d2a24ed094dc18f2d5ee715be5d",
    "AdultEnterprise.manifest.json": "4b4995732d04031a1be037d93533f4d8d5cd74cb482d6ec98e22c1a9db9fc92d",
}
HOST = {
    "ViceHook.dll": "20e3d4a7dec9e66d290cbb03af425465450254021fc3425b027c4b70fdf9aba2",
    "xinput1_4.dll": "1468947b34a42fd3cc6faffa6bb70bbd2c3ade378710e23cc8c4cfed31864873",
    "vise_core.dll": "f4a7cef12fe1a80e9cb891ea060601c2d2c4e4107c10557b3222b7dc42fcf3bc",
    "vise-bundle.json": "84fef195e22129f23a283ad576c0342585b5bdc65ff6a463dcf5c668d058ae69",
    "profiles/1.0.2.1.json": "4f13109f83f8010214a173d26952297ba84e72fde2ea01d2e1ecb859873f2be4",
}
RUNNER = re.compile(r"(?:cnf-)?larp[a-z0-9_.-]*\.exe", re.I | re.ASCII)
HELPER = re.compile("setup|launcher|install|crash|updat|helper|gpufixer", re.I)
PAIR = "AE-WorkIssues-0.5.0"
PAIR_ARCHIVE = "fe4bb6ae6f58c2814451e19af6586c1e43d63a8f3b0ebbdbfe68dfc12d34eefe"
PAIR_CLIENT = "6f0f7aabb7ac7f2c765104a281ffd4593f88e33584456950383ee2abf0382a8d"
RESERVED = {"mods", "profiles", "scripts", PAIR.lower(), "adultenterprise.library",
            "adultenterprise.backup", "workissues.backup", "tmht.backup"}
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


def stopped(*, extra=()):
    snapshot = win("CreateToolhelp32Snapshot", wt.HANDLE, wt.DWORD, wt.DWORD)(2, 0)
    require(snapshot and snapshot != wt.HANDLE(-1).value, "Can't check running apps.")
    try:
        info = Process()
        info.size = ct.sizeof(info)
        ok = win("Process32FirstW", wt.BOOL, wt.HANDLE, ct.POINTER(Process))(snapshot, ct.byref(info))
        require(ok, "Could not check if the game is closed.")
        advance = win("Process32NextW", wt.BOOL, wt.HANDLE, ct.POINTER(Process))
        while ok:
            require(info.name.casefold() not in extra and not RUNNER.fullmatch(info.name) and
                    info.name.casefold() not in {"vodka.exe", "game_scarlett_master.exe"},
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
            "Choose the LARP folder on a local disk, ideally with a short path.")
    for p in raw.parts[1:]:
        clean_name(p)
    checked(raw)
    root = raw.resolve(strict=True)
    checked(root)
    require(win("GetDriveTypeW", wt.UINT, wt.LPCWSTR)(root.anchor) == 3,
            "Choose a folder on a local fixed drive.")
    return root


def binaries(folder):
    if not exists(folder):
        return []
    checked(folder)
    return [p for p in folder.iterdir() if RUNNER.fullmatch(p.name) and not HELPER.search(p.name)]


def installation(root):
    return root.parent if root.name.casefold() == "bin" else root


def runtime(selected):
    outer = installation(selected)
    require(len(outer.parts) > 1, "Select a LARP installation on a local disk.")
    hits = [(folder, files) for folder in (outer, outer / "bin") if (files := binaries(folder))]
    require(len(hits) == 1 and selected in (outer, hits[0][0]),
            "Select one LARP installation with a runtime in its root or bin folder.")
    return hits[0]


def check_runtime(root):
    current, files = runtime(root)
    require(current == root, "The selected runtime changed.")
    for exe in files:
        size = regular(exe).st_size
        message = "An invalid runtime was found. Install a 64-bit LARP build."
        with exe.open("rb") as stream:
            header = stream.read(64)
            offset = int.from_bytes(header[60:64], "little")
            require(header[:2] == b"MZ" and 64 <= offset <= size - 24, message)
            stream.seek(offset)
            require(stream.read(6) == b"PE\x00\x00\x64\x86", message)


@contextlib.contextmanager
def locked(folder):
    selected = canonical(folder)
    root, _ = runtime(selected)
    keys = list(dict.fromkeys(hashlib.sha256(str(p).upper().encode("utf-8")).hexdigest()
                              for p in (Path(folder), selected, root)))
    with contextlib.ExitStack() as locks:
        for prefix in ("WorkIssues-", "TMHT-", "AdultEnterprise.Setup."):
            for key in keys:
                locks.enter_context(mutex("Local\\" + prefix + (key if prefix.endswith(".") else key.upper())))
        require(canonical(folder) == selected and canonical(root) == root, "The selected folder changed.")
        yield root


def exists(path):
    try:
        path.lstat()
        return True
    except FileNotFoundError:
        return False


def config_text(path, limit):
    size = checked(path, False).st_size
    require(size <= limit, "Configuration file too large.")
    with path.open("rb") as stream:
        data = stream.read(size + 1)
    require(len(data) == size, "The configuration changed during the check.")
    try:
        text = data.decode("utf-8-sig")
    except UnicodeError:
        raise Problem("Expected a UTF-8 configuration file.") from None
    require("\0" not in text, "Invalid configuration file.")
    return text


def check_packages(root, scripts, *, exists, checked, config_text, loads, require):
    """VISE 1.1.0 resolves packages beside scripts_dir. Keep interrupted recovery reachable."""
    import re
    home = root / "AdultEnterprise.Library"
    if exists(home):
        checked(home)
        if exists(home / "pending.json"):
            checked(home / "pending.json", False)
            return
    parts = scripts.replace("\\", "/").rstrip("/").split("/")
    for part in parts:
        require(re.fullmatch(r"[a-zA-Z0-9_-][a-zA-Z0-9_. -]*", part)
                and not part.endswith((" ", "."))
                and not re.fullmatch(r"(?:con|nul|prn|aux|(?:com|lpt)[0-9])(?:\..*)?", part, re.I),
                "Set scripts_dir to a safe relative folder in vise.ini.")
    folder = root
    for part in (*parts[:-1], "packages"):
        folder /= part
        if not exists(folder):
            return
        checked(folder)
    message = "Check the plugins list in the VISE package manifest."
    for child in folder.iterdir():
        if child.name == ".disabled" or child.is_file():
            continue
        checked(child)
        manifest = child / "vise.mod.json"
        if not exists(manifest):
            continue
        text = config_text(manifest, 64 << 10)
        try:
            config = loads(text, True)
        except (ValueError, RecursionError):
            require(False, message)
            return
        require(isinstance(config, dict) and isinstance(config.get("plugins", []), list), message)
        for plugin in config.get("plugins", []):
            require(isinstance(plugin, str) and plugin.strip(), message)
            name = plugin.replace("\\", "/").rsplit("/", 1)[-1].casefold()
            require(name not in ("adultenterprise.asi", "workissues.asi"),
                    "A VISE package also declares Adult Enterprise or Work Issues. Resolve the conflict first.")


def plugin_folder(root):
    settings = {}
    section = None
    seen = False
    message = "Check the [vise] section of vise.ini for invalid or duplicate settings."
    for raw in config_text(root / "vise.ini", 256 << 10).split("\n"):
        line = re.split(r"[;#]", raw, maxsplit=1)[0].strip(" \r\t")
        if not line:
            continue
        if line.startswith("["):
            require(line.endswith("]"), message)
            section = line[1:-1].strip(" \r\t").lower()
            require(section in ("vise", "luau", "dev_bridge") or line == "[tracer]", message)
            if section == "vise":
                require(not seen, message)
                seen = True
        elif section == "vise":
            name, sep, value = line.partition("=")
            name = name.strip(" \r\t").lower()
            require(sep and name and name not in settings, message)
            settings[name] = value.strip(" \r\t")
        else:
            require(section is not None, message)
    require(seen, message)
    check_packages(root, settings.get("scripts_dir", "scripts"), exists=exists,
                   checked=checked, config_text=config_text, loads=loads, require=require)
    for name in ("enable_save_blob", "game_ui_phone", "game_ui_text"):
        require(settings.get(name, "true").lower() in ("1", "true"), "Enable " + name + " in vise.ini.")
    require(settings.get("game_tick", "frame").lower() == "frame", "Set game_tick to frame in vise.ini.")
    require(settings.get("profiles_dir", "profiles").lower() == "profiles", "Use the default VISE profiles folder.")
    parts = settings.get("plugins_dir", "plugins").replace("\\", "/").split("/")
    for part in parts:
        require(re.fullmatch(r"[a-zA-Z0-9_-][a-zA-Z0-9_. -]*", part)
                and not part.endswith((" ", ".")) and not os.path.isreserved(part)
                and not re.fullmatch(r"(?:com|lpt)0(?:\..*)?", part, re.I),
                "Set plugins_dir to a safe relative folder in vise.ini.")
    require(parts[0].lower() not in RESERVED, "Use a separate VISE plugins folder.")
    plugins = root.joinpath(*parts)
    require(len(str(plugins)) < 150 and str(plugins).encode("mbcs").decode("mbcs") == str(plugins),
            "Use a shorter LARP path supported by the Windows system code page.")
    require(exists(plugins), "Install Adult Enterprise 0.6.0 into the VISE plugins folder first.")
    checked(plugins)
    require(plugins.resolve(strict=True) == plugins, "Use the full VISE plugins folder name.")
    return plugins


def check_locations(root, plugins, *, separate_vodka=False, vodka=False):
    outer = installation(root)
    if exists(outer / "lmb.toml"):
        text = config_text(outer / "lmb.toml", 256 << 10)
        require(not re.search(r"^\s*clean_launch\s*=\s*true\b", text, re.I | re.M),
                "Turn off clean launch to enable mods.")
    require(not exists(root / "xinput1_4_orig.dll"), "Review the extra XInput proxy before continuing.")
    if separate_vodka:
        outer = root
    locations = {root, plugins, root / "compat", root / "plugins", outer / "mods", root / "mods"}
    if not vodka and plugins != root / "mods" and os.environ.get("LOCALAPPDATA"):
        locations.add(Path(os.environ["LOCALAPPDATA"]) / "larp/mods")
    if not vodka and plugins != root / "mods" and os.environ.get("LARP_MODS_DIR"):
        locations.add(Path(os.environ["LARP_MODS_DIR"]))
    for directory in locations:
        require(directory.is_absolute() and len(directory.parts) > 1
                and not directory.drive.startswith("\\\\") and ".." not in directory.parts,
                "Use local LARP mod folders.")
        if not exists(directory):
            continue
        checked(directory)
        blocked = {"OStimGTA.asi", "OStimGTA.dll", "TMHT.asi"}
        if directory != root:
            blocked.add("ViceHook.dll")
        if directory != plugins:
            blocked.update((*AE, "AdultEnterprise", "AdultEnterprise.ini", "WorkIssues.asi"))
        require(not any(exists(directory / name) for name in blocked),
                "Conflicting modules found. Use one AE installation in the VISE plugins folder.")


def identity(path, folder=True):
    info = checked(path, folder)
    require(info.st_ino, "Could not identify the installation.")
    return [info.st_dev & 0xffffffff, info.st_ino]


def directory_key(root, plugins):
    return "".join(f"{serial:08x}{index & 0xffffffffffffffff:016x}"
                   for serial, index in (identity(root), identity(plugins)))


def paired(root):
    found = False
    for folder in {root, installation(root)}:
        pair = folder / PAIR
        if exists(pair):
            regular(pair, True)
            require(not exists(pair / "pending.json"), "Recover the pending pair with its original manager.")
            if exists(pair / "pair.json"):
                require(folder == root, "Check the location of the paired installation.")
                found = True
    return found


def check_pair(root, plugins):
    # Paired previews own both the catalog and the provider. Only permit reads,
    # even if all files also match the standalone release.
    pair = root / PAIR
    parked = pair / "parked"
    record = loads(config_text(pair / "pair.json", 1 << 20), True)
    message = "Verify the paired installation with its original manager."
    require(isinstance(record, dict) and record.get("schema") == 1 and record.get("archive") == PAIR_ARCHIVE
            and record.get("runner") == identity(root) and record.get("plugins") == identity(plugins)
            and record.get("parked") == identity(parked) and isinstance(record.get("entries"), dict), message)
    for name in (*AE, "WorkIssues.asi", "AdultEnterprise", "WorkIssues"):
        path = plugins / name
        require(not exists(parked / name) and record["entries"].get(name) == identity(path, "." not in name),
                message)
    client = plugins / "WorkIssues.asi"
    require(regular(client).st_size <= 16 << 20 and file_hash(client) == PAIR_CLIENT, message)
    for name in ("WorkIssues.ini", "locales/en.ini", "locales/pt-BR.ini"):
        checked(plugins / "WorkIssues" / name, False)
    proof = record.get("catalog")
    require(isinstance(proof, dict) and proof.get("schema") == 1 and proof.get("version") == "0.5.0", message)
    result = proof.get("result")
    require(isinstance(result, dict) and all(result.get(k, 0) > 0 for k in ("floor", "scenes", "clips"))
            and result.get("gestures") == ["hug", "kiss"], message)
    for file, key in (("animations/manifest.json", "manifest"), ("data/contact_tracks.bin", "contact_map")):
        path = plugins / "AdultEnterprise" / file
        require(checked(path, False).st_size <= 128 << 20 and file_hash(path) == proof.get(key), message)
    for name in ("OStim2PStandingHugMF.json", "OStim2PStandingKissMF.json"):
        path = plugins / "AdultEnterprise/data/scenes/OStim/OStim2P/MF/sensual" / name
        require(checked(path, False).st_size > 0, message)


def check_setup(root, plugins, *, version=VERSION, modules=AE, separate=False):
    outer = installation(root)
    for place in {root, outer}:
        for name in ("WorkIssues.backup", "TMHT.backup"):
            if exists(place / name):
                regular(place / name, True)
                require(not exists(place / name / "pending.json"), "Finish the pending mod update first.")
    if outer != root and not separate:
        for name, marker in (("AdultEnterprise.backup", "active.json"), ("AdultEnterprise.Library", "pending.json")):
            if exists(outer / name):
                regular(outer / name, True)
                require(not exists(outer / name / marker), "Resolve the other installation in the LARP folder.")
    preview = paired(root)
    require(not preview, "Restore the 0.5.0 pair with its own manager before using AE 0.6.0.")
    history = root / "AdultEnterprise.backup"
    if exists(history):
        regular(history, True)
        journal = history / "active.json"
        if exists(journal):
            state = loads(config_text(journal, 65536), True)
            message = "Finish or restore the AE setup before changing the library."
            require(not preview and isinstance(state, dict) and len(state) == 8 and state.get("schema") == 2
                    and isinstance(state.get("id"), str) and re.fullmatch(r"[0-9a-f]{32}", state["id"])
                    and state.get("version") == version and state.get("directories") == directory_key(root, plugins)
                    and state.get("phase") == "active" and isinstance(state.get("plugins"), str)
                    and state["plugins"].casefold() == str(plugins.relative_to(root)).casefold()
                    and isinstance(state.get("sha256"), dict)
                    and all(state["sha256"].get(name) == digest for name, digest in modules.items()), message)
            prior = state.get("prior")
            require(isinstance(prior, dict) and set(prior) == {*AE, "AdultEnterprise", "AdultEnterprise.ini"}
                    and all(v is None or isinstance(v, str) and re.fullmatch(r"[pmo][0-9a-f]{48}", v)
                            for v in prior.values()), message)


def check_game(root):
    check_runtime(root)
    plugins = plugin_folder(root)
    check_setup(root, plugins)
    for folder, hashes, message in (
        (root, HOST, "Install the official VISE 1.1.0 Runner Bundle with its included ViceHook."),
        (plugins, AE, "Install the matching Adult Enterprise 0.6.0 module and manifest first.")):
        for name, value in hashes.items():
            file = folder / name
            require(exists(file) and checked(file, False).st_size <= 16 << 20 and file_hash(file) == value, message)
    check_locations(root, plugins)
    base = plugins / "AdultEnterprise"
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
