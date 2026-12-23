# SPDX-License-Identifier: GPL-3.0-only
"""Read-only pack input. Never unpack an archive verbatim or load a pack's code."""

import hashlib
import json
import math
import os
from pathlib import Path, PureWindowsPath
import re
import stat
import zipfile

MAX_FILES = 70_000
MAX_TOTAL = 4 * 1024**3
CHUNK = 512 * 1024
LIMITS = {".hkx": 16, ".json": 4, ".txt": 4, ".dds": 8, ".wav": 24}
BAD = re.compile(r'[\x00-\x1f<>:"|?*\\/]|[\u202a-\u202e\u2066-\u2069]')
HEX = re.compile(r"[0-9a-f]{64}")


class Problem(Exception):
    """An expected data or installation error that can be shown to a player."""


def require(condition, message):
    if not condition:
        raise Problem(message)


def clean_name(name):
    require(name and not BAD.search(name) and name not in (".", "..")
            and name[-1] not in ". " and not os.path.isreserved(name) and len(name) <= 235,
            "Unsupported or unsafe file name in this pack.")
    return name


def parts(name):
    require(isinstance(name, str) and 0 < len(name) < 1000, "Invalid path length.")
    name = name.replace("\\", "/")
    require(not PureWindowsPath(name).anchor and not name.startswith("/") and
            name.count("/") < 32, "Absolute paths and deeply nested files are unsupported.")
    return tuple(clean_name(p) for p in name.split("/"))


def regular(path, folder=False):
    st = path.lstat()
    require(not stat.S_ISLNK(st.st_mode) and not getattr(st, "st_file_attributes", 0) & 0x400,
            "Move the files to a local folder without links or junctions.")
    if folder:
        require(stat.S_ISDIR(st.st_mode), "Expected a local directory.")
    else:
        require(stat.S_ISREG(st.st_mode) and st.st_nlink == 1,
                "Only ordinary local files are supported. Hard links are blocked.")
    return st


def checked(path, kind=True):
    require(path.is_absolute() and path.drive and not path.drive.startswith("\\\\")
            and ".." not in path.parts, "Choose an absolute path on a local drive.")
    for parent in reversed(path.parents):
        regular(parent, True)
    return regular(path, kind)


def folder_files(directory):
    stack = [(directory, ())]
    count = 0
    while stack:
        path, prefix = stack.pop()
        regular(path, True)
        for entry in sorted(path.iterdir(), key=lambda x: x.name.casefold()):
            count += 1
            require(count <= MAX_FILES and len(prefix) < 32, "Too many files or nested folders.")
            key = prefix + (clean_name(entry.name),)
            if entry.is_dir():
                regular(entry, True)
                stack.append((entry, key))
            else:
                yield key, regular(entry).st_size, entry


def archive_files(archive):
    require(len(archive.filelist) <= MAX_FILES, "This archive has too many entries.")
    for item in archive.infolist():
        name = item.orig_filename
        require(item.filename.replace("\\", "/") == name.replace("\\", "/"),
                "Malformed archive file name.")
        key = parts(name[:-1] if name.endswith("/") else name)
        mode = stat.S_IFMT(item.external_attr >> 16)
        require(mode in (0, stat.S_IFREG, stat.S_IFDIR) and not item.external_attr & 0x400
                and not item.flag_bits & 1, "Links, special files and encrypted archives are unsupported.")
        if not item.is_dir():
            require(mode != stat.S_IFDIR, "Invalid directory entry.")
            yield key, item.file_size, item


def accepted(key, base):
    """Strip GitHub wrappers and Data. FOMOD choices are never evaluated."""
    lower = tuple(s.casefold() for s in key)
    suffix = Path(key[-1]).suffix.lower()
    if len(lower) <= 2 and lower[-1] in {
            "license", "licence", "license.txt", "license.md", "readme.md", "readme.txt",
            "credits.txt", "notice.txt", "copyright", "notice", "copyright.txt"}:
        return ("_notices", key[-1] + ".txt")
    if suffix not in LIMITS or any(s in {"fomod", "behaviors", "nemesis_engine",
            "__macosx", ".git", "scripts", "source", "sources"} for s in lower):
        return None
    for i, part in enumerate(lower[:-1]):
        tail = lower[i:]
        if part == "meshes":
            if suffix == ".hkx" or (suffix == ".txt" and
                    (lower[-1].endswith("_animlist.txt") or lower[-1].endswith("_list.txt"))):
                return key[i:]
        if tail[:3] == ("skse", "plugins", "ostim") and suffix == ".json":
            return key[i:]
        # Never load or convert add-on artwork or change scene icon choices.
        if base and (tail[:2] == ("interface", "ostim") and suffix == ".dds" or
                     tail[:2] == ("interface", "translations") and suffix == ".txt" or
                     tail[:3] == ("sound", "fx", "ostim") and suffix == ".wav"):
            return key[i:]
    return None


def file_hash(path):
    regular(path)
    with path.open("rb") as stream:
        return hashlib.file_digest(stream, "sha256").hexdigest()


def tree_hash(rows):
    digest = hashlib.sha256()
    # Windows keeps the first spelling of a directory, e.g. OStim vs Ostim.
    # Reject case collisions at import and compare logical paths the same way here.
    for name, checksum in sorted((k.casefold(), h) for k, h in rows):
        digest.update(name.encode("utf-8") + b"\0" + bytes.fromhex(checksum))
    return digest.hexdigest()


def json_unique(pairs):
    value = {}
    for key, item in pairs:
        require(key not in value, "Duplicate key in library state.")
        value[key] = item
    return value


def loads(raw, unique=False):
    def reject(token):
        raise Problem("Non-finite number in JSON.")
    def number(token):
        v = float(token)
        return v if math.isfinite(v) else reject(token)
    return json.loads(raw, parse_constant=reject, parse_float=number,
                      object_pairs_hook=json_unique if unique else None)


def check_data(path, rel):
    if path.suffix.lower() == ".json":
        obj = loads(path.read_bytes())
        # The runtime uses these fields as file names, sometimes after removing a suffix.
        if "scenes" in (s.casefold() for s in rel):
            require(isinstance(obj, dict), "Expected an OStim scene object.")
            for speed in obj.get("speeds", []) or []:
                if isinstance(speed, dict) and speed.get("animation"):
                    clean_name(speed["animation"])
            require(len(obj.get("speeds", []) or []) <= 128 and
                    len(obj.get("actors", []) or []) <= 32, "Unsupported scene size.")
        todo = [obj]
        while todo:
            node = todo.pop()
            if isinstance(node, list):
                todo.extend(node)
            elif isinstance(node, dict):
                for k, val in node.items():
                    if k.lower() in {"icon", "file", "filename", "sound", "path", "texture"} and isinstance(val, str) and val:
                        parts(val)
                    todo.append(val)
    elif path.suffix.lower() == ".hkx":
        with path.open("rb") as stream:
            magic = stream.read(8)
        require(magic.startswith(b"<?xml") or magic == b"\x57\xe0\xe0\x57\x10\xc0\xc0\x10",
                "Expected Skyrim SE HKX motion. Remove unrelated animation formats.")


def import_pack(source, dest, *, base, progress=lambda *a: None):
    """Copy a filtered, validated source into an empty, private working directory."""
    directory = source.is_dir()
    original = checked(source, directory)
    require(directory or (source.suffix.lower() == ".zip" and original.st_size <= MAX_TOTAL),
            "Choose a ZIP or a folder. Extract other formats to a separate folder first.")
    dest.mkdir()
    archive = None
    rows, names, total, hkx, scenes = [], set(), 0, 0, 0
    try:
        if directory:
            entries = folder_files(source)
        else:
            archive = zipfile.ZipFile(source)
            entries = archive_files(archive)
        for key, size, item in entries:
            rel = accepted(key, base)
            if not rel:
                continue
            full = "/".join(rel)
            suffix = Path(rel[-1]).suffix.lower()
            total += size
            require(size <= LIMITS[suffix] * 1024**2 and total <= MAX_TOTAL,
                    "The selected pack exceeds the size limit.")
            require(full.casefold() not in names, "Multiple versions of the same asset. Pick one pack variant.")
            names.add(full.casefold())
            if archive:
                require(size < 65536 or size <= item.compress_size * 250,
                        "Abnormally compressed entry. Check the source ZIP.")
            path = dest.joinpath(*rel)
            path.parent.mkdir(exist_ok=True, parents=True)
            digest, read = hashlib.sha256(), 0
            with (archive.open(item) if archive else item.open("rb")) as inp, path.open("xb") as out:
                while buf := inp.read(CHUNK):
                    read += len(buf)
                    require(read <= size, "File changed while importing.")
                    out.write(buf)
                    digest.update(buf)
            require(read == size, "Truncated archive or changed file.")
            check_data(path, rel)
            rows.append((full, digest.hexdigest()))
            hkx += suffix == ".hkx"
            scenes += suffix == ".json" and "scenes" in [s.casefold() for s in rel]
            if len(rows) % 50 == 0:
                progress("Reading pack", len(rows), 0)
        require(hkx and scenes, "Pack needs both HKX files and OStim scene JSON. Check the Data folder.")
        if base:
            root = dest / "meshes/actors/character/animations/OStim"
            require(root.is_dir() and any(root.rglob("OStim1PStandingM_0.hkx")),
                    "Select the full OStim Standalone base as the first pack.")
        return tree_hash(rows)
    finally:
        if archive:
            archive.close()
