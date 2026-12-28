# SPDX-License-Identifier: GPL-3.0-only
"""VaM conforme charleskleinman/OStimGTA tools/convert_vam.py, v5.6.0.3,
a5c8b03f01d16504a4c322f2b6e1aed28500a3a0. Adaptação AE, 27/12/2026.
Leitura em memória, elenco na ordem declarada, sem classificação por nomes.
"""
import io
import stat
import zipfile
import zlib
from pathlib import PurePosixPath

import numpy as np

from tools.ae_catalog.clips import Problem, check, parse_json
from . import vam_motion as motion


_MAX_MEMBER = 16 << 20
_MAX_ARCHIVE = 64 << 20


def _members(data):
    # Uma assinatura de diretório central por entrada, inclusive para ZIP64.
    check(data.count(b"PK\x01\x02") <= 2048, "archive_limit")
    with zipfile.ZipFile(io.BytesIO(data)) as archive:
        members = {}
        total = 0
        for info in archive.infolist():
            raw = info.orig_filename
            name = raw[:-1] if raw.endswith("/") else raw
            check(0 < len(name) <= 512 and "\\" not in name and ":" not in name
                  and all(c.isprintable() for c in name)
                  and all(p and not p.endswith((".", " ")) for p in name.split("/"))
                  and stat.S_IFMT(info.external_attr >> 16) in (0, stat.S_IFREG, stat.S_IFDIR),
                  "unsafe_path")
            key = name.casefold()
            check(key not in members, "ambiguous_id")
            total += info.file_size
            check(total <= _MAX_ARCHIVE and info.file_size <= _MAX_MEMBER, "archive_limit")
            check(not info.flag_bits & 1 and info.compress_type in
                  (zipfile.ZIP_STORED, zipfile.ZIP_DEFLATED), "unsupported_archive")
            members[key] = info

        def read(info):
            with archive.open(info) as stream:
                payload = stream.read(_MAX_MEMBER + 1)
            check(len(payload) == info.file_size, "invalid_archive")
            return payload

        meta = parse_json(read(members.pop("meta.json"))) if "meta.json" in members else {}
        check(isinstance(meta, dict), "invalid_metadata")
        license_type = meta.get("licenseType")
        check(license_type is None or isinstance(license_type, str) and len(license_type) <= 512,
              "invalid_metadata")
        for key, info in sorted(members.items()):
            if not info.is_dir() and key.endswith((".json", ".vap", ".bvh")):
                yield info.filename, PurePosixPath(key).suffix, read(info), license_type


def _name(value):
    check(isinstance(value, str) and value.strip() and len(value) <= 256 and value.isprintable(),
          "invalid_name")
    return value.strip()


def _person(atom):
    position = np.zeros(3)
    rotation = np.array([0., 0., 0., 1.])
    clips = {}
    has_control = False
    storables = atom.get("storables")
    check(isinstance(storables, list), "invalid_actor")
    for item in storables:
        check(isinstance(item, dict), "invalid_actor")
        if item.get("id") == "control":
            check(not has_control, "ambiguous_id")
            has_control = True
            pos, rot = item.get("position", {}), item.get("rotation", {})
            check(isinstance(pos, dict) and isinstance(rot, dict), "invalid_actor")
            position = np.array([motion.number(pos.get(k, 0)) for k in "xyz"])
            rotation = motion.unity_euler_to_quat_lh(*(motion.number(rot.get(k, 0)) for k in "xyz"))
        animation = item.get("Animation", item)
        if not isinstance(animation, dict) or "Clips" not in animation:
            continue
        check(isinstance(animation["Clips"], list), "invalid_layout")
        for clip in animation["Clips"]:
            check(isinstance(clip, dict), "invalid_layout")
            key = _name(clip.get("AnimationName")).casefold()
            check(key not in clips, "ambiguous_id")
            clips[key] = clip
    return position, rotation, clips


def _controllers(clip):
    entries = clip.get("Controllers")
    check(isinstance(entries, list) and 0 < len(entries) <= 64, "invalid_controllers")
    controllers, names = {}, set()
    for item in entries:
        check(isinstance(item, dict), "invalid_controllers")
        name = _name(item.get("Controller"))
        check(name.casefold() not in names, "ambiguous_id")
        names.add(name.casefold())
        parent = item.get("Parent")
        if parent:
            check(name != "control" and isinstance(parent, dict) and not parent.get("Atom")
                  and isinstance(parent.get("Rigidbody"), str) and parent["Rigidbody"],
                  "invalid_parent")
        controllers[name] = item

    # A prioridade das âncoras acompanha a usada pelo solucionador. A rotação
    # de uma pelve sem posição não pode ocultar o deslocamento do quadril.
    if {"lThighControl", "rThighControl"} <= controllers.keys():
        anchors = ("lThighControl", "rThighControl")
    else:
        anchors = ("pelvisControl" if "pelvisControl" in controllers else "hipControl",)
    for name in anchors:
        check(name in controllers and any(controllers[name].get(axis) for axis in "XYZ"),
              "unsupported_skeleton")
    return controllers


def _identity(member, clip):
    # Os dois rótulos são imprimíveis. O separador não pode fazer parte deles.
    return member + "\0" + clip


def _settings(clip):
    duration = motion.number(clip.get("AnimationLength"))
    loop = str(clip.get("Loop", "1")).lower()
    check(loop in ("0", "1", "true", "false"), "invalid_loop")
    following = clip.get("NextAnimationName") or ""
    return duration, loop in ("1", "true"), _name(following) if following else ""


def _timeline(doc, source, sink):
    if not isinstance(doc, dict):
        return 0
    if "atoms" in doc:
        atoms = doc["atoms"]
        check(isinstance(atoms, list) and all(isinstance(a, dict) for a in atoms), "invalid_layout")
        actors = [a for a in atoms if a.get("type") == "Person"]
    elif "Clips" in doc:
        actors = [dict(id="Person", storables=[doc])]
    else:
        return 0
    check(len(actors) <= 8, "invalid_layout")
    cast = [_person(atom) for atom in actors]
    if not any(actor[2] for actor in cast):
        return 0
    names = [_name(a.get("id")) for a in actors]
    check(len({name.casefold() for name in names}) == len(names), "ambiguous_id")
    first = cast[0][2]
    check(all(person[2].keys() == first.keys() for person in cast), "incomplete_series")
    ids, links = {}, {}
    for key, clip in first.items():
        settings = _settings(clip)
        check(all(_settings(p[2][key]) == settings for p in cast), "incompatible_tracks")
        duration, loop, following = settings
        frames = motion.frame_count(duration)
        times = np.linspace(0., duration, frames)
        evals = []
        for pos, rot, by_name in cast:
            controllers = _controllers(by_name[key])
            world = motion.eval_timeline_controller_world(controllers, pos, rot, times)
            evals.append(motion.solve_vam_controllers_to_ostim(*world, frames))
        title = clip["AnimationName"]
        meta = dict(source, kind="timeline", actorIds=names, animationName=title,
                    nextAnimationName=following)
        if following and following.casefold() not in first:
            meta["sequence"] = "unresolved"
        ids[key] = sink.add(_identity(source["member"], key), title,
                            [{"type": "human"} for _ in cast], evals, duration,
                            tags=["vam", "timeline"], loop=loop, source=meta)
        if following:
            links[key] = following.casefold()
    for origin, target in links.items():
        if target in ids:
            # Não truncar uma série do membro local quando uma etapa futura faltar.
            check(target not in links or links[target] in ids, "missing_stage")
            sink.link(ids[origin], ids[target])
    return len(ids)


def convert(data: bytes, suffix: str, sink):
    """Lê apenas o arquivo recebido. Não procura dependências ou plugins."""
    check(suffix in (".json", ".vap", ".var", ".bvh"), "unsupported_format")
    check(len(data) <= (_MAX_ARCHIVE if suffix == ".var" else _MAX_MEMBER), "archive_limit")
    members = _members(data) if suffix == ".var" else [("", suffix, data, None)]
    scenes = 0
    try:
        for member, extension, payload, license_type in members:
            if license_type:
                sink.source["license"] = license_type
            source = dict(member=member, licenseType=license_type,
                          evidence=dict(roles="unknown", action="unknown", direction="unknown"))
            if extension == ".bvh":
                evaluated, duration = motion.convert_bvh_to_ostim_eval(payload.decode("utf-8-sig"))
                title = PurePosixPath(member).stem if member else "BVH"
                sink.add(_identity(member, "bvh"), title, [{"type": "human"}], [evaluated],
                         duration, tags=["vam", "bvh"], loop=False, source=dict(source, kind="bvh"))
                scenes += 1
            else:
                scenes += _timeline(parse_json(payload), source, sink)
        check(scenes, "no_scenes")
    except Problem:
        raise
    except (zipfile.BadZipFile, zlib.error, EOFError, NotImplementedError):
        raise Problem("invalid_archive") from None
    except (ArithmeticError, ValueError, TypeError, RecursionError):
        raise Problem("invalid_vam") from None
