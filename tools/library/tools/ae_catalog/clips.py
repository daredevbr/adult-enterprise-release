"""Strict OANIM reader. No converter, renderer or game process is required."""
import json
import math
import os
from pathlib import Path
import stat
import struct


HEADER = struct.Struct("<4sIIffIHHf4I")
ANNOTATION = struct.Struct("<fH")


class Problem(ValueError):
    """Stable diagnostic code without a player's path."""


def check(condition, code):
    if not condition:
        raise Problem(code)


def plain(path):
    """Reject redirects, including Windows junctions on Python 3.8."""
    info = path.lstat()
    check(not stat.S_ISLNK(info.st_mode)
          and not getattr(info, "st_file_attributes", 0) & stat.FILE_ATTRIBUTE_REPARSE_POINT,
          "unsafe_path")
    return info


def identifier(value):
    check(isinstance(value, str) and value.strip() and value not in (".", "..")
          and not any(c in value for c in '/\\:\0') and value == value.strip()
          and not value.endswith("."), "unsafe_path")
    return value.lower()


def records(pairs):
    obj = {}
    for k, v in pairs:
        check(k not in obj, "ambiguous_id")
        obj[k] = v
    return obj


def read_bytes(path, limit):
    info = plain(path)
    check(stat.S_ISREG(info.st_mode) and info.st_size <= limit, "invalid_layout")
    with path.open("rb") as stream:
        data = stream.read(limit + 1)
    check(len(data) <= limit, "invalid_layout")
    return data


def parse_json(data):
    def invalid(_):
        raise Problem("invalid_number")
    return json.loads(data.decode("utf-8-sig"), object_pairs_hook=records, parse_constant=invalid)


def read_json(path, limit=8 << 20):
    return parse_json(read_bytes(path, limit))


def exact(stream, size):
    data = stream.read(size)
    check(len(data) == size, "truncated")
    return data


def read_clip(path):
    """Read an entire clip using bounded blocks. Only metadata survives the call."""
    path = Path(path)
    check(stat.S_ISREG(plain(path).st_mode), "unsafe_path")
    with path.open("rb") as f:
        size = os.fstat(f.fileno()).st_size
        magic, version, flags, duration, fps, frames, bones, n, pelvis, *_ = HEADER.unpack(
            exact(f, HEADER.size))
        check(magic == b"OANM", "invalid_header")
        check(version in (1, 2), "unsupported_version")
        check(1 <= frames <= 36000 and bones <= 56 and n <= 8192
              and math.isfinite(duration) and duration >= 0
              and math.isfinite(fps) and fps > 0 and math.isfinite(pelvis), "invalid_layout")
        row = struct.Struct(("<7f" if version == 1 else "<10f") + str(8 * bones) + "x")
        minimum = HEADER.size + 4 * bones + row.size * frames + n * ANNOTATION.size
        check(size >= minimum, "truncated")
        check(size <= minimum + 1024 * n, "invalid_layout")
        slots = struct.unpack(f"<{bones}I", exact(f, 4 * bones))
        check(len(set(slots)) == bones and all(s < 56 for s in slots), "invalid_layout")
        for start in range(0, frames, 256):
            block = exact(f, row.size * min(256, frames - start))
            for sample in row.iter_unpack(block):
                check(all(map(math.isfinite, sample)), "invalid_sample")
        annotations = []
        for _ in range(n):
            time, length = ANNOTATION.unpack(exact(f, ANNOTATION.size))
            check(0 <= time <= duration and length <= 1024, "invalid_annotation")
            try:
                label = exact(f, length).decode("utf8")
            except UnicodeError:
                raise Problem("invalid_annotation") from None
            annotations.append(dict(time=time, text=label))
        check(f.tell() == size, "invalid_layout")
        check(duration > 0, "zero_duration")
    return dict(version=version, duration=duration, fps=fps, numFrames=frames,
                numBones=bones, bytes=size, flags=flags, looping=bool(flags & 2),
                annotations=annotations)


def close(actual, declared, tolerance):
    return (type(declared) in (int, float) and abs(declared - actual)
            <= max(tolerance, 1e-7 * abs(actual)))


def matches(meta, entry):
    for field in ("numFrames", "frames", "numBones", "bytes", "flags", "looping"):
        expected = meta["numFrames" if field == "frames" else field]
        if field in entry and (type(entry[field]) is not type(expected) or entry[field] != expected):
            return False
    for field in ("duration", "fps"):
        if field in entry and not close(meta[field], entry[field], 1e-6):
            return False
    if "annotations" in entry:
        notes = entry["annotations"]
        if not isinstance(notes, list) or len(notes) != len(meta["annotations"]):
            return False
        for a, b in zip(meta["annotations"], notes):
            if (not isinstance(b, dict) or a["text"] != b.get("text")
                    or not close(a["time"], b.get("time"), 5e-5)):
                return False
    return True


class Library:
    """One converted root, isolated from homonymous clips in other packs."""
    def __init__(self, root):
        self.root = Path(root)
        folder = self.root / "animations"
        plain(self.root)
        plain(folder)
        self.files = {}
        self.cache = {}
        self.stamps = {}
        self.entries = {}
        self.manifest_error = None
        for path in folder.iterdir():
            if path.suffix.lower() == ".oanim":
                self.files.setdefault(path.stem.lower(), []).append(path)
        try:
            manifest = read_json(folder / "manifest.json", 128 << 20)
            check(isinstance(manifest, dict), "manifest_invalid")
            items = manifest.get("animations")
            if not isinstance(items, dict):
                items = manifest.get("clips")
            check(isinstance(items, dict), "manifest_invalid")
            for name, entry in items.items():
                self.entries.setdefault(name.lower(), []).append(entry)
        except FileNotFoundError:
            self.manifest_error = "manifest_missing"
        except (ValueError, OSError, RecursionError):
            self.manifest_error = "manifest_invalid"

    def inspect(self, name):
        key = identifier(name)
        files = self.files.get(key, [])
        entries = self.entries.get(key, [])
        check(len(files) <= 1 and len(entries) <= 1, "ambiguous_id")
        check(files, "clip_missing")
        if key not in self.cache:
            try:
                meta = read_clip(files[0])
            except FileNotFoundError:
                raise Problem("clip_missing") from None
            except OSError:
                raise Problem("read_error") from None
            warning = self.manifest_error
            if not warning:
                if not entries:
                    warning = "manifest_missing"
                elif not isinstance(entries[0], dict):
                    warning = "manifest_invalid"
                else:
                    try:
                        if not matches(meta, entries[0]):
                            warning = "manifest_mismatch"
                    except OverflowError:
                        warning = "manifest_invalid"
            self.cache[key] = meta, warning
        return self.cache[key]

    def resolve(self, scene, slot, speed):
        actor = scene["actors"][slot]
        j = actor.get("animationIndex", slot)
        check(type(j) is int and type(actor.get("singleSpeed", False)) is bool, "invalid_layout")
        if j < 0:
            j = slot
        speeds = scene["speeds"]
        first = speeds[0]["animation"]
        base = first if actor.get("singleSpeed") else speeds[speed]["animation"]
        result = dict(primary=None, resolved=None, fallback=None, error=None, warnings=[])
        try:
            base, first = identifier(base), identifier(first)
        except Problem as error:
            result["error"] = str(error)
            return result
        result["primary"] = f"{base}_{j}"
        options = [(result["primary"], "none"), (f"{first}_{j}", "first_speed")]
        if j != slot:
            options.append((f"{base}_{slot}", "actor_slot"))
        seen = set()
        for name, reason in options:
            if name in seen:
                continue
            seen.add(name)
            try:
                _, warning = self.inspect(name)
            except Problem as error:
                if str(error) in ("unsafe_path", "ambiguous_id"):
                    result["error"] = str(error)
                    break
                result["error"] = result["error"] or str(error)
                continue
            result.update(resolved=name, fallback=reason, error=None)
            if warning:
                result["warnings"].append(warning)
            break
        return result

    def tracks(self, scene):
        return [[self.resolve(scene, slot, speed) for slot in range(len(scene["actors"]))]
                for speed in range(len(scene["speeds"]))]
