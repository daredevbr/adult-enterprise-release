# SPDX-License-Identifier: GPL-3.0-only
"""Revalida o complemento de offline.prepare. O recibo confere integridade, não autoria."""
import hashlib
import math
import os
from pathlib import Path
import re
import stat

from tools.ae_catalog.catalog import build, encoded
from tools.ae_catalog.clips import check, parse_json, plain, read_bytes, read_clip
from . import inputs


_SCENE = re.compile(r"(?:ww|slal|vam)_[a-f0-9]{24}")
_FIELDS = {"name", "modpack", "length", "source", "actors", "tags", "actions",
           "navigations", "speeds", "defaultSpeed"}
_SOURCE = {"format", "trackSha256", "evidence"}
_DETAIL = {
    "ww": {"xml", "author", "title", "displayKey", "category", "stage", "nextStages", "locations",
           "actors", "interactions", "tags", "loops"},
    "slal": {"animationId", "stage", "actorTypes", "roles", "clips"},
    "vam": {"member", "kind", "licenseType"},
}
_INVALID = "Invalid prepared catalog. Prepare the original source again."


def accepts(path):
    """Identifica o marcador fixo sem abrir arquivos nem seguir redirecionamentos."""
    path = Path(path)
    if not path.is_absolute() or path.drive.startswith("\\\\") or ".." in path.parts:
        return False
    try:
        for directory in (*reversed(path.parents), path):
            if not stat.S_ISDIR(plain(directory).st_mode):
                return False
        marker = plain(path / "offline.json")
        return stat.S_ISREG(marker.st_mode) and marker.st_nlink == 1
    except (ValueError, OSError):
        return False


def _inventory(root, cached, packs):
    """Só nomes enumerados em níveis fixos. Nenhum caminho é obtido dos manifestos."""
    files = {}
    notices = (root.parent if cached else root) / "_notices"
    folders = [(root, ""), (root / "data", "data/"), (root / "data/scenes", "data/scenes/"),
               (root / "animations", "animations/")]
    if os.path.lexists(notices):
        folders.append((notices, "_notices/"))
    total = motion = 0
    for folder, prefix in folders:
        packs.checked(folder)
        for entry in inputs._children(folder, packs):
            name = packs.clean_name(entry.name)
            key = prefix + name
            if key in ("animations", "data", "data/scenes") or (not cached and key == "_notices"):
                packs.regular(entry, True)
                continue
            info = packs.regular(entry)
            if key in ("offline.json", "CONVERSION.txt"):
                limit = 64 << 10
            elif key == "animations/manifest.json":
                limit = 128 << 20
            elif prefix == "data/scenes/" and name.endswith(".json") and _SCENE.fullmatch(entry.stem):
                limit = packs.LIMITS[".json"] << 20
            elif prefix == "animations/" and re.fullmatch(_SCENE.pattern + r"_[0-7]\.oanim", name):
                limit = 12 << 20
                motion += info.st_size
            elif (prefix == "_notices/" and name.endswith(".txt")
                  and packs.accepted((name[:-4],), False) == ("_notices", name)):
                limit = packs.LIMITS[".txt"] << 20
            else:
                raise packs.Problem(_INVALID)
            total += info.st_size
            check(len(files) < packs.MAX_FILES and info.st_size <= limit
                  and motion <= 128 << 20 and total <= min(packs.MAX_TOTAL, 256 << 20), "input_limit")
            files[key] = entry, info, packs.file_hash(entry)
    check(len(files) == len({k.casefold() for k in files}), "ambiguous_id")
    return files


def _json(record):
    path, info, digest = record
    data = read_bytes(path, info.st_size)
    check(hashlib.sha256(data).hexdigest() == digest, "source_changed")
    value = parse_json(data)
    check(isinstance(value, dict) and encoded(value) == data, "invalid_json")
    return value


def _receipt(files, packs):
    receipt = _json(files["offline.json"])
    check(set(receipt) == {"schema", "mode", "format", "scenes", "clips", "warnings", "notices",
                           "id", "catalogSha256"} and receipt["mode"] == "offline"
          and all(type(receipt[k]) is int for k in ("schema", "scenes", "clips", "notices"))
          and receipt["schema"] == 1 and packs.HEX.fullmatch(receipt["id"])
          and 1 <= receipt["scenes"] <= 4096 and 1 <= receipt["clips"] <= 32768
          and receipt["notices"] == sum(k.startswith("_notices/") for k in files)
          and isinstance(receipt["warnings"], list)
          and all(isinstance(w, str) for w in receipt["warnings"]), "invalid_receipt")
    rows = [(key, record[2]) for key, record in files.items() if key != "offline.json"]
    check(packs.tree_hash(rows) == receipt["catalogSha256"], "catalog_mismatch")
    notice = read_bytes(files["CONVERSION.txt"][0], 64 << 10)
    check(notice.startswith(b"AE-OSTIM56 local import. ")
          and notice.endswith(b"Source ID " + receipt["id"].encode() + b"\n"), "invalid_credit")
    return receipt


def _known_converter(origin):
    return (origin["converter"] == "AE-OSTIM56"
            and (origin["upstream"] == "a5c8b03f"
                 or (origin["format"] == "ww" and origin["upstream"] == "baf15f5f")))


def _motion(files, receipt, pack, packs):
    manifest = _json(files["animations/manifest.json"])
    origin = manifest["source"]
    kind = receipt["format"]
    entries = manifest["animations"]
    check(set(manifest) == {"version", "source", "animations", "clipCount"}
          and manifest["version"] == 2 and isinstance(entries, dict)
          and manifest["clipCount"] == len(entries) == receipt["clips"]
          and set(origin) == {"format", "file", "sha256", "license", "converter", "upstream"}
          and origin["format"] == kind == inputs._MARKERS[origin["file"]][0]
          and _known_converter(origin)
          and packs.HEX.fullmatch(origin["sha256"]) and isinstance(origin["license"], str)
          and len(origin["license"]) <= 512, "invalid_manifest")
    if kind != "slal":
        # SLAL pode ter arquivos de movimento não referenciados, ausentes na conversão.
        rows = [("_external/" + origin["file"], origin["sha256"])]
        rows.extend((k, record[2]) for k, record in files.items() if k.startswith("_notices/"))
        check(packs.tree_hash(rows) == receipt["id"], "source_mismatch")
    frames = 0
    actual = set()
    for rel, (path, _, digest) in files.items():
        if not rel.endswith(".oanim"):
            continue
        meta = read_clip(path)
        frames += meta["numFrames"]
        check(meta["version"] == 2 and meta["numBones"] in (52, 56)
              and meta["numFrames"] <= 3600 and frames <= 60000 and meta["duration"] <= 120
              and meta["flags"] <= 3 and not meta["annotations"], "invalid_motion")
        entry = entries[path.stem]
        ref = packs.clean_name(entry["sourceRel"])
        check((ref.lower().endswith(".oanim") if kind == "slal" else ref == origin["file"])
              and entry == dict(meta, pack=pack, sourceFormat=kind, sourceRel=ref,
                                path=rel, sha256=digest), "clip_mismatch")
        actual.add(path.stem)
    check(actual == entries.keys(), "missing_motion")
    return manifest


def _ww_offsets(values, upstream):
    # A 02 produzia somente zeros. No leitor revisado o giro já está no OANIM.
    return (isinstance(values, list) and len(values) == 4
            and all(type(v) in (int, float) and math.isfinite(v) for v in values)
            and values[:3] == [0, 0, 0] and (upstream == "baf15f5f" or values[3] == 0))


def _scene(sid, scene, manifest, pack):
    entries, origin = manifest["animations"], manifest["source"]
    kind = origin["format"]
    source, actors = scene["source"], scene["actors"]
    rates = [.75, 1., 1.35] if kind == "ww" else [1.]
    check(set(scene) - {"furniture"} == _FIELDS and scene["modpack"] == pack
          and isinstance(scene["name"], str) and scene["name"].strip()
          and sid.startswith(kind + "_") and source["format"] == kind
          and isinstance(actors, list) and 1 <= len(actors) <= 8
          and scene["defaultSpeed"] == rates.index(1.)
          and scene["speeds"] == [dict(animation=sid, playbackSpeed=r, displaySpeed=r) for r in rates]
          and isinstance(scene["navigations"], list) and len(scene["navigations"]) <= 2,
          "invalid_scene")
    stems = []
    for i, actor in enumerate(actors):
        stem = f"{sid}_{i}"
        meta = entries[stem]
        check(set(actor) <= {"type", "intendedSex", "animationIndex", "offset"}
              and actor["type"] == "human" and type(actor["animationIndex"]) is int
              and actor["animationIndex"] == i and actor.get("intendedSex") in (None, "male", "female")
              and type(scene["length"]) in (int, float)
              and math.isclose(meta["duration"], scene["length"], abs_tol=1e-6, rel_tol=1e-7),
              "invalid_actor")
        if "offset" in actor:
            offset = actor["offset"]
            check(kind == "slal" and set(offset) <= {"x", "y", "z", "r"}
                  and all(type(v) in (int, float) and abs(v) < 3.4e38 for v in offset.values()),
                  "invalid_offset")
        stems.append(stem)
    check(source["trackSha256"] == [entries[k]["sha256"] for k in stems], "clip_mismatch")
    fields = _SOURCE | _DETAIL[kind]
    optional = {"sequence"}
    evidence = source["evidence"]
    check(set(evidence) == {"action", "direction", "roles"}
          and set(evidence.values()) <= {"declared", "unknown"}, "invalid_evidence")
    expected = []
    if kind == "ww":
        from tools.ae_convert.ww import _ACTION, _SUPPORT
        optional.update(("part", "suggestedNext"))
        supports = [_SUPPORT[s] for s in source["locations"] if s in _SUPPORT]
        furniture = "none" if not supports or "none" in supports else supports[0]
        check(len(source["actors"]) == len(actors)
              and len({b["actorId"] for b in source["actors"]}) == len(actors)
              and (not source["locations"] or supports) and scene.get("furniture", "none") == furniture
              and scene["tags"] == sorted({"sims4", "wickedwhims", *source["tags"]})
              and scene["name"] == "[WW] " + source["title"], "invalid_ww")
        for binding, actor in zip(source["actors"], actors):
            sex = binding["genders"].lower()
            check(set(binding) == {"actorId", "explicitId", "clip", "reference", "resource", "genders",
                                   "preference", "animationType", "offsets"}
                  and type(binding["explicitId"]) is bool and type(binding["actorId"]) is int
                  and 0 <= binding["actorId"] <= 0x7fffffff
                  and actor.get("intendedSex") == (sex if sex in ("male", "female") else None)
                  and _ww_offsets(binding["offsets"], origin["upstream"]), "invalid_ww")
        for pair in source["interactions"]:
            i, j = pair["actor"], pair["target"]
            check(set(pair) == {"actor", "target", "category"}
                  and type(i) is int and type(j) is int and 0 <= i < len(actors)
                  and 0 <= j < len(actors) and source["actors"][i]["explicitId"]
                  and source["actors"][j]["explicitId"], "invalid_role")
            verb = _ACTION.get(pair["category"])
            action = dict(type=verb, actor=i, performer=i, target=j)
            if verb and action not in expected:
                expected.append(action)
        directed = "declared" if source["interactions"] else "unknown"
        check(evidence == dict(roles=directed, direction=directed,
                               action="declared" if source["category"] or expected else "unknown"), "invalid_evidence")
    elif kind == "slal":
        from tools.ae_convert.slal import _SUPPORTS, _declared_sex, _tags
        check(source["clips"] == [entries[k]["sourceRel"] for k in stems]
              and type(source["stage"]) is int and 1 <= source["stage"] <= 256
              and len(source["roles"]) == len(actors)
              and all(r is None or isinstance(r, str) and r.strip() for r in source["roles"])
              and evidence == dict(roles="declared" if all(source["roles"]) else "unknown",
                                   direction="unknown", action="unknown")
              and [_declared_sex(t) for t in source["actorTypes"]] == [a.get("intendedSex") for a in actors]
              and _SUPPORTS.intersection(_tags(scene["tags"])) ==
                  ({scene["furniture"]} if "furniture" in scene else set()), "invalid_slal")
    else:
        check("furniture" not in scene and not any("intendedSex" in a for a in actors)
              and set(evidence.values()) == {"unknown"} and scene["tags"] == sorted(["vam", source["kind"]]),
              "invalid_vam")
        if source["kind"] == "timeline":
            fields.update(("actorIds", "animationName", "nextAnimationName"))
            check(len(source["actorIds"]) == len(actors)
                  and len({k.casefold() for k in source["actorIds"]}) == len(actors)
                  and scene["name"] == source["animationName"], "invalid_vam")
        else:
            check(source["kind"] == "bvh" and len(actors) == 1, "invalid_vam")
    check(set(source) - optional == fields and scene["actions"] == expected, "invalid_source")
    return stems


def _graph(scenes):
    forward, back = {}, {}
    for sid, scene in scenes.items():
        for edge in scene["navigations"]:
            dst, name = edge["destination"], edge["description"]
            check(name in ("Next", "Prev") and dst in scenes and dst != sid
                  and edge == dict(destination=dst, description=name, priority=1 if name == "Next" else 3),
                  "invalid_link")
            links = forward if name == "Next" else back
            check(sid not in links, "ambiguous_series")
            links[sid] = dst
        check((scene["source"].get("sequence") == "declared") == (sid in forward), "missing_stage")
    check(len(forward) == len(back), "incomplete_series")
    for sid, scene in scenes.items():
        source = scene["source"]
        following = scenes[forward[sid]]["source"] if sid in forward else None
        if source["format"] == "slal":
            check((sid in back) == (source["stage"] != 1), "missing_stage")
            if following:
                check(following["stage"] == source["stage"] + 1 and
                      all(source[k] == following[k] for k in ("animationId", "roles", "actorTypes")),
                      "incompatible_series")
        elif source["format"] == "ww":
            from tools.ae_convert.ww import _NUMBERED
            check(bool(source["nextStages"]) == bool(following), "missing_stage")
            if following:
                a, b = (_NUMBERED.fullmatch(s["title"]) for s in (source, following))
                if a and b and a[1].casefold() == b[1].casefold():
                    check(int(b[2]) == int(a[2]) + 1, "missing_stage")
                check(len(source["nextStages"]) == 1 and source["nextStages"][0].casefold() in
                      (following["title"].casefold(), following["stage"].casefold())
                      and _ww_group(source) == _ww_group(following), "incompatible_series")
        elif source.get("nextAnimationName"):
            if following:
                check(source["member"] == following["member"] and source["actorIds"] == following["actorIds"]
                      and source["nextAnimationName"].casefold() == following["animationName"].strip().casefold(),
                      "incompatible_series")
            else:
                check(source.get("sequence") == "unresolved" and sid not in back, "missing_stage")
        else:
            check(not following, "invalid_link")
    visited = 0
    for sid in scenes.keys() - back.keys():
        for _ in range(256):
            visited += 1
            if sid not in forward:
                break
            dst = forward[sid]
            a, b = scenes[sid], scenes[dst]
            check(back.get(dst) == sid and a.get("furniture") == b.get("furniture")
                  and [x.get("intendedSex") for x in a["actors"]] ==
                      [x.get("intendedSex") for x in b["actors"]], "incompatible_series")
            sid = dst
        else:
            check(False, "series_limit")
    check(visited == len(scenes), "cyclic_series")


def _ww_group(source):
    return (source["xml"], source["author"].casefold(),
            [(a["actorId"], a["explicitId"], a["genders"]) for a in source["actors"]],
            {(i["actor"], i["target"]) for i in source["interactions"]})


def _validate(root, cached, packs):
    try:
        files = _inventory(root, cached, packs)
        receipt = _receipt(files, packs)
        pack = "pack_" + receipt["id"][:12]
        manifest = _motion(files, receipt, pack, packs)
        scenes, used = {}, set()
        for rel, record in files.items():
            if rel.startswith("data/scenes/"):
                sid = record[0].stem
                scenes[sid] = scene = _json(record)
                used.update(_scene(sid, scene, manifest, pack))
        check(len(scenes) == receipt["scenes"] and used == manifest["animations"].keys(), "bad_counts")
        _graph(scenes)
        counts = dict(scenes=len(scenes), clips=len(used))
        check(build({pack: root})[1] == counts, "catalog_mismatch")
        return files, receipt, manifest, scenes, counts
    except (KeyError, IndexError, ValueError, TypeError, AttributeError, ArithmeticError, RecursionError):
        raise packs.Problem(_INVALID) from None


def _destination(source, dest, packs):
    packs.checked(source)
    packs.checked(dest.parent)
    packs.clean_name(dest.name)
    packs.require(not os.path.lexists(dest) and source.resolve(strict=True) not in
                  dest.parent.resolve(strict=True).joinpath(dest.name).parents,
                  "Choose a new folder outside the prepared catalog.")


def _copy(record, target, packs):
    path, info, expected = record
    packs.require(inputs._copy(path, info, target, packs) == expected, "Prepared source changed.")


def _key(rel):
    return rel if rel.startswith("_notices/") else "_prepared/" + rel


def import_source(source, dest, progress, packs):
    """Só a árvore verificada compõe o ID do cache. Os avisos acompanham o gestor."""
    _destination(source, dest, packs)
    files, *_ = _validate(source, False, packs)
    dest.mkdir()
    rows = []
    for step, (rel, record) in enumerate(files.items(), 1):
        key = _key(rel)
        _copy(record, dest / key, packs)
        rows.append((key, record[2]))
        if step == 1 or step % 50 == 0 or step == len(files):
            progress("Reading prepared add-on", step, len(files))
    return packs.tree_hash(rows)


def convert(source, folder, label, packs):
    """Monta a raiz privada que assembly._append consome. Nunca chama o conversor de HKX."""
    packs.require(source.name == "_prepared" and re.fullmatch(r"Pack_[0-9a-f]{12}", label), _INVALID)
    _destination(source.parent, folder, packs)
    files, receipt, manifest, scenes, counts = _validate(source, True, packs)
    uid = packs.tree_hash([(_key(rel), record[2]) for rel, record in files.items()])
    packs.require(label == "Pack_" + uid[:12], _INVALID)
    folder.mkdir()
    pack = label.lower()
    for rel, record in files.items():
        if rel.endswith(".oanim"):
            _copy(record, folder / rel, packs)
    manifest["source"].update(prepared=True, preparedId=receipt["id"], catalogSha256=receipt["catalogSha256"])
    for entry in manifest["animations"].values():
        entry["pack"] = pack
    with (folder / "animations/manifest.json").open("xb") as output:
        output.write(encoded(manifest))
    definitions = folder / "data/scenes"
    definitions.mkdir(parents=True)
    for sid, scene in scenes.items():
        scene["modpack"] = pack
        with (definitions / (sid + ".json")).open("xb") as output:
            output.write(encoded(scene))
    packs.require(build({pack: folder})[1] == counts, _INVALID)
    return counts
