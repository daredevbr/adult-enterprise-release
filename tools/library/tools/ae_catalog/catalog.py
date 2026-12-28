"""Build an immutable catalog from independently converted packs."""
import hashlib
import json
import math
import os
from pathlib import Path
import stat
import uuid
from collections import Counter, defaultdict

from .clips import Library, Problem, check, identifier, plain, read_json


def encoded(value):
    return json.dumps(value, ensure_ascii=False, sort_keys=True, separators=(",", ":"),
                      allow_nan=False).encode("utf8")


def scene_files(root):
    data = root / "data"
    plain(data)
    pending = [data / "scenes"]
    while pending:
        folder = pending.pop()
        plain(folder)
        for path in sorted(folder.iterdir()):
            mode = plain(path).st_mode
            if stat.S_ISDIR(mode):
                pending.append(path)
            elif path.suffix.lower() == ".json" and stat.S_ISREG(mode):
                yield path


def labels(values):
    check(isinstance(values, list), "invalid_tags")
    result = set()
    for value in values:
        check(isinstance(value, str) and value.strip() and "\0" not in value, "invalid_tags")
        # Labels are never interpolated into a path. Do not relax identifier() for clips or routes.
        result.add(value.strip().lower())
    return sorted(result)


def actions(values, count):
    check(isinstance(values, list), "invalid_actions")
    output = []
    for value in values:
        check(isinstance(value, dict), "invalid_action")
        if not value:  # Some transition nodes carry a placeholder, not a directed action.
            continue
        action = {"type": identifier(value["type"])}
        for key in ("actor", "target", "performer"):
            if key in value:
                index = value[key]
                check(type(index) is int and 0 <= index < count, "invalid_role")
                action[key] = index
        output.append(action)
    return output


def stamp(path):
    info = plain(path)
    check(stat.S_ISREG(info.st_mode) and info.st_size <= 32 << 20, "invalid_layout")
    content = hashlib.sha256()
    with path.open("rb") as stream:
        for chunk in iter(lambda: stream.read(1 << 20), b""):
            content.update(chunk)
    current = plain(path)
    if (info.st_size, info.st_mtime_ns, info.st_ino) != (
            current.st_size, current.st_mtime_ns, current.st_ino):
        raise OSError("changed_during_scan")
    return [info.st_size, info.st_mtime_ns, info.st_ctime_ns, info.st_ino, content.hexdigest()]


def normalize(lib, pack, name, raw, override, counts, clips, old):
    actors, speeds = raw["actors"], raw["speeds"]
    check(isinstance(actors, list) and 0 < len(actors) <= 8
          and isinstance(speeds, list) and 0 < len(speeds) <= 256, "invalid_layout")
    check(all(isinstance(item, dict) for item in actors + speeds), "invalid_layout")
    for key in ("noRandomSelection", "isTransition"):
        check(type(raw.get(key, False)) is bool, "invalid_layout")
    fingerprint = hashlib.sha256(encoded(raw)).hexdigest()
    if override and override.get("revision") != fingerprint:
        counts["override_stale"] += 1
        override = {}
    if override.get("disabled") is True:
        counts["disabled"] += 1
        return None
    source = {"tags": raw.get("tags", []), "actions": raw.get("actions", [])}
    furniture = identifier(raw.get("furniture") or "none")
    scene = dict(packId=pack, sceneId=name, revision=fingerprint, declared=source,
                 corrected=sorted(set(override) & set(source)),
                 sourcePack=raw.get("modpack"), furniture="none" if furniture == "ground" else furniture,
                 offset=raw.get("offset", {}), actors=actors, speeds=[],
                 transition=bool(raw.get("destination") or raw.get("isTransition")),
                 noRandomSelection=raw.get("noRandomSelection", False),
                 tags=labels(override.get("tags", source["tags"])),
                 actions=actions(override.get("actions", source["actions"]), len(actors)))
    destinations = [raw.get("destination")]
    destinations.extend(nav.get("destination") for nav in raw.get("navigations", [])
                        if isinstance(nav, dict))
    scene["routes"] = sorted({identifier(dst) for dst in destinations if dst})
    incoming = [raw.get("origin")] if scene["transition"] else []
    incoming.extend(nav.get("origin") for nav in raw.get("navigations", [])
                    if isinstance(nav, dict) and not nav.get("destination"))
    scene["_incoming"] = {identifier(src) for src in incoming if src}
    # Reuse prior metadata only when the file and the manifest entry are unchanged.
    for row in speeds:
        base = identifier(row["animation"])
        for slot, actor in enumerate(actors):
            index = actor.get("animationIndex", slot)
            for stem in (f"{base}_{slot}", f"{base}_{index}"):
                item = old.get(stem)
                files = lib.files.get(stem, [])
                if not item or stem in lib.cache or len(files) != 1:
                    continue
                if stem not in lib.stamps:
                    lib.stamps[stem] = stamp(files[0])
                if (item["stamp"] == lib.stamps[stem] and
                        item["manifest"] == manifest_stamp(lib, stem)):
                    lib.cache[stem] = item["meta"], item["warning"]
                    counts["reused"] += 1
    for index, tracks in enumerate(lib.tracks(raw)):
        rate = speeds[index].get("playbackSpeed", 1.0)
        if type(rate) not in (int, float) or not math.isfinite(rate) or rate <= 0:
            counts["speed_unavailable"] += 1
            continue
        if any(t["error"] for t in tracks):
            counts["speed_unavailable"] += 1
            for track in tracks:
                if track["error"]:
                    counts[track["error"]] += 1
            continue
        for track in tracks:
            stem = track["resolved"]
            if stem not in clips:
                meta, warning = lib.cache[stem]
                path = lib.files[stem][0]
                entry = lib.entries.get(stem, [{}])[0]
                entry = entry if isinstance(entry, dict) else {}
                clips[stem] = dict(meta=meta, warning=warning, file=path.name,
                                   stamp=lib.stamps[stem] if stem in lib.stamps else stamp(path),
                                   manifest=manifest_stamp(lib, stem),
                                   sourceRel=entry.get("sourceRel"), sourcePack=entry.get("pack"))
                if warning:
                    counts[warning] += 1
        scene["speeds"].append(dict(index=index, tracks=tracks, rate=rate))
    if not scene["speeds"]:
        counts["scene_unavailable"] += 1
        return None
    preferred = raw.get("defaultSpeed", 0)
    scene["defaultSpeed"] = (preferred if type(preferred) is int and
                             any(x["index"] == preferred for x in scene["speeds"])
                             else scene["speeds"][0]["index"])
    return scene


def manifest_stamp(lib, key):
    return hashlib.sha256(encoded([lib.manifest_error, lib.entries.get(key)])).hexdigest()


def build(packs, overrides=None, previous=None):
    if overrides is not None:
        check(isinstance(overrides, dict), "invalid_override")
        for changes in overrides.values():
            check(isinstance(changes, dict), "invalid_override")
            for entry in changes.values():
                check(isinstance(entry, dict) and isinstance(entry.get("revision"), str)
                      and set(entry) <= {"revision", "tags", "actions", "disabled"}
                      and type(entry.get("disabled", False)) is bool, "invalid_override")
    counts = Counter()
    result = {"schema": 1, "packs": {}, "scenes": []}
    for pack, root in sorted(packs.items()):
        pack = identifier(pack)
        check(pack not in result["packs"], "duplicate_pack")
        lib = Library(root)
        current = {"root": str(lib.root.resolve()), "clips": {}}
        result["packs"][pack] = current
        old = (previous or {}).get("packs", {}).get(pack, {})
        prior = old["clips"] if old.get("root") == current["root"] else {}
        names = defaultdict(list)
        for path in scene_files(lib.root):
            names[identifier(path.stem)].append(path)
        scenes = {}
        corrections = (overrides or {}).get(pack, {})
        for name, paths in sorted(names.items()):
            if len(paths) > 1:
                counts["ambiguous_id"] += 1
                continue
            try:
                raw = read_json(paths[0])
                if not isinstance(raw, dict):
                    raise Problem("invalid_scene")
                scene = normalize(lib, pack, name, raw, corrections.get(name, {}),
                                  counts, current["clips"], prior)
            except (ValueError, TypeError, AttributeError, KeyError, RecursionError, OverflowError) as exc:
                counts[str(exc) if isinstance(exc, Problem) else "invalid_scene"] += 1
                continue
            if scene:
                scene["definition"] = paths[0].relative_to(lib.root).as_posix()
                scenes[name] = scene
        for name, scene in scenes.items():
            for src in scene.pop("_incoming"):
                if src in scenes:
                    scenes[src]["routes"].append(name)
        for scene in scenes.values():
            scene["routes"] = sorted(set(scene["routes"]).intersection(scenes))
            result["scenes"].append(scene)
    counts["scenes"] = len(result["scenes"])
    counts["clips"] = sum(len(p["clips"]) for p in result["packs"].values())
    result["catalogId"] = hashlib.sha256(encoded(result)).hexdigest()
    return result, dict(counts)


def active(output):
    pointer = output / "active.json"
    if not pointer.exists():
        return None
    tag = identifier(read_json(pointer)["catalogId"])
    snapshot = read_json(output / (tag + ".json"), 512 << 20)
    check(snapshot["schema"] == 1 and snapshot.pop("catalogId") == tag
          and hashlib.sha256(encoded(snapshot)).hexdigest() == tag, "invalid_snapshot")
    snapshot["catalogId"] = tag
    return snapshot


def atomic(path, data):
    temp = path.with_name(uuid.uuid4().hex + ".tmp")
    try:
        with temp.open("xb") as stream:
            stream.write(encoded(data))
            stream.flush()
            os.fsync(stream.fileno())
        os.replace(temp, path)
    finally:
        temp.unlink(missing_ok=True)


def publish(output, packs, overrides=None):
    output = Path(output)
    for root in packs.values():
        root = Path(root).resolve()
        check(output.resolve() != root and root not in output.resolve().parents, "unsafe_path")
    output.mkdir(parents=True, exist_ok=True)
    plain(output)
    lock = output / "writer.lock"
    lock.open("x").close()
    try:
        prior = active(output)
        snapshot, counts = build(packs, overrides, prior)
        tag = snapshot["catalogId"]
        if prior and prior["catalogId"] == tag:
            return counts
        check(len(encoded(snapshot)) <= 512 << 20, "invalid_layout")
        atomic(output / (tag + ".json"), snapshot)
        atomic(output / "active.json", {"catalogId": tag})
        return counts
    finally:
        lock.unlink()
