# SPDX-License-Identifier: GPL-3.0-only
# charleskleinman/OStimGTA a5c8b03f e baf15f5f, tools/convert_sims4_ww.py, ver LICENSE.
# Adult Enterprise 2026-12-27. Papéis por ID, etapas locais e metadados sem efeitos.
# AE-OSTIM57. Validar os dois nomes do ângulo sem alterar a ordem das trilhas.
"""WickedWhims e WickedWoohoo. Cada conversão vê apenas um DBPF."""
from collections import defaultdict
from decimal import Decimal, InvalidOperation
import math
import re
from xml.etree import ElementTree as ET

import numpy as np

from tools.ae_catalog.catalog import encoded
from tools.ae_catalog.clips import Problem, check
from . import dbpf, ww_motion


_SUPPORT = {
    "FLOOR": "none", "GROUND": "none", "NONE": "none", "RUG": "none",
    "DOUBLE_BED": "doublebed", "BED": "bed", "SINGLE_BED": "singlebed",
    "BENCH": "bench", "SOFA": "sofa", "LOVESEAT": "loveseat",
    "CHAIR_DINING": "chair", "CHAIR_LIVING": "chair", "STOOL": "stool",
    "TABLE_DINING": "table", "TABLE_COFFEE": "table", "WALL": "wall",
    "DESK": "desk", "COUNTER": "counter",
}
_ACTION = {"HANDJOB": "handjob", "FOOTJOB": "footjob", "VAGINAL": "vaginalsex",
           "ANAL": "analsex", "KISSING": "kiss", "BLOWJOB": "blowjob"}
_NUMBERED = re.compile(r"(.+?)[ _-]+(?:(?:stage|part|pt\.?|phase|step|p)[ _-]*)?(\d{1,3})"
                       r"(?:\s*[:\-–_(].*)?", re.I)


def _text(obj, field):
    values = obj.findall(f"T[@n='{field}']")
    check(len(values) <= 1, "ambiguous_field")
    text = (values[0].text or "").strip() if values else ""
    check(len(text) <= 2048, "field_limit")
    return text


def _entries(obj, field):
    groups = [el for el in obj if el.get("n") == field and el.tag in ("L", "T")]
    check(len(groups) <= 1, "ambiguous_field")
    if not groups:
        return []
    check(all(el.tag in ("U", "T") for el in groups[0]), "invalid_xml")
    return list(groups[0])


def _items(obj, field):
    return [s.strip() for s in _text(obj, field).split(",") if s.strip()]


def _tuning(data):
    # Só tuning UTF-8 com valores literais. Nunca procurar entidades ou inclusões.
    check(len(data) <= 4 << 20 and b"\0" not in data and b"<!DOCTYPE" not in data
          and b"<!ENTITY" not in data, "unsafe_xml")
    try:
        root = ET.fromstring(data.decode("utf-8-sig"))
    except (ET.ParseError, UnicodeError):
        raise Problem("invalid_xml") from None
    if root.get("c") not in ("WickedWhimsAnimationPackage", "WickedWoohooAnimationPackage"):
        return
    for group in root.iter():
        if group.get("n") == "animations_list" and group.tag in ("L", "T"):
            for item in group:
                check(item.tag in ("U", "T"), "invalid_xml")
                yield item


def _offsets(actor):
    values = {}
    for field in ("x", "y", "z", "angle", "facing"):
        name = f"animation_{field}_offset"
        nodes = actor.findall(f"*[@n='{name}']")
        if not nodes:
            continue
        check(len(nodes) == 1, "ambiguous_field")
        node = nodes[0]
        text = (node.text or "").strip()
        check(node.tag == "T" and len(node) == 0 and 0 < len(text) <= 2048
              and text.isascii() and "_" not in text, "invalid_offset")
        try:
            value = Decimal(text)
        except InvalidOperation:
            raise Problem("invalid_offset") from None
        check(value.is_finite(), "invalid_offset")
        values[field] = value
    # Comparar antes de arredondar. Zero explícito também é uma declaração.
    angle = values.get("angle", values.get("facing", 0))
    check(values.get("facing", angle) == angle, "invalid_offset")
    check(not any(values.get(axis) for axis in ("x", "y", "z")), "unsupported_offset")
    degrees = float(angle)
    check(math.isfinite(degrees) and (degrees != 0 or angle == 0), "invalid_offset")
    return [0., 0., 0., degrees]


def _binding(actor, slot, clips, aliases):
    ref = _text(actor, "animation_clip_name") or _text(actor, "animation_name")
    key = ref.casefold()
    check(key and not any(c in key for c in "/\\"), "unsafe_clip")
    if ":" not in key:
        choices = aliases.get(key, [])
        check(len(choices) <= 1, "ambiguous_clip")
        key = choices[0] if choices else key
    check(key in clips, "clip_missing")
    original, resource, payload = clips[key]
    raw_id = _text(actor, "actor_id")
    actor_id = int(raw_id) if raw_id else slot
    check(0 <= actor_id <= 0x7fffffff, "invalid_role")
    gender = _text(actor, "animation_genders").upper()
    entry = dict(type="human")
    if gender in ("MALE", "FEMALE"):
        entry["intendedSex"] = gender.lower()
    info = dict(actorId=actor_id, explicitId=bool(raw_id), clip=original, reference=ref,
                resource=resource, genders=gender, preference=_text(actor, "animation_pref_gender"),
                animationType=_text(actor, "animation_type"), offsets=_offsets(actor))
    return entry, info, payload


def _interactions(nodes, bindings):
    slots = {b["actorId"]: i for i, b in enumerate(bindings)}
    check(len(slots) == len(nodes), "duplicate_actor")
    actions, pairs = [], []
    for i, node in enumerate(nodes):
        for item in _entries(node, "actor_interactions"):
            raw = _text(item, "receiving_actor_id")
            check(raw and int(raw) in slots, "invalid_role")
            j = slots[int(raw)]
            check(bindings[i]["explicitId"] and bindings[j]["explicitId"], "invalid_role")
            kind = _text(item, "receiving_actor_category").upper()
            pairs.append(dict(actor=i, target=j, category=kind))
            # Categoria genérica, sexo, palavras do título e clímax não definem gesto.
            if kind in _ACTION:
                action = dict(type=_ACTION[kind], actor=i, performer=i, target=j)
                if action not in actions:
                    actions.append(action)
    return actions, pairs


def _scene(item, xml_id, strings, clips, aliases, sink):
    nodes = _entries(item, "animation_actors_list")
    check(1 <= len(nodes) <= 8, "invalid_actors")
    actors, bindings, tracks = zip(*(_binding(a, i, clips, aliases) for i, a in enumerate(nodes)))
    actions, pairs = _interactions(nodes, bindings)
    name_hash = _text(item, "animation_display_name")
    raw_title = _text(item, "animation_raw_display_name")
    title = raw_title
    if not title and name_hash:
        title = strings.get(int(name_hash, 0), "")
    title = title or bindings[0]["clip"].split(":")[-1]
    check(0 < len(title) <= 2048 and "\0" not in title, "invalid_name")
    author = _text(item, "animation_author")
    category = _text(item, "animation_category").upper()
    locations = [loc.upper() for loc in _items(item, "animation_locations")]
    supports = [_SUPPORT[s] for s in locations if s in _SUPPORT]
    check(not locations or supports, "unknown_furniture")
    furniture = "none" if not supports or "none" in supports else supports[0]
    tags = _items(item, "animation_tags")
    stage = _text(item, "animation_stage_name")
    targets = _items(item, "animation_next_stages")
    evidence = dict(action="declared" if category or actions else "unknown",
                    roles="declared" if pairs else "unknown",
                    direction="declared" if pairs else "unknown")
    source = dict(xml=xml_id, author=author, title=title, displayKey=name_hash, category=category,
                  stage=stage, nextStages=targets, locations=locations, actors=bindings,
                  interactions=pairs, evidence=evidence, tags=tags, loops=_text(item, "animation_loops"))
    # Um pacote pode conter dois títulos iguais. Evitar usar o texto localizado como chave.
    identity = stage or [name_hash or raw_title, [b["resource"] for b in bindings]]
    key = encoded([xml_id, author, identity]).decode()
    durations = []
    evals = []
    for binding, payload in zip(bindings, tracks):
        clip = ww_motion.decode(payload)
        durations.append(clip.duration)
        check(abs(durations[0] - clip.duration) < 1e-5, "incompatible_tracks")
        samples = np.linspace(0., clip.duration, 1 + round(clip.duration * 30))
        evals.append(ww_motion.evaluate_s4_clip_to_ostim(clip, samples, facing_deg=binding["offsets"][3]))
    sid = sink.add(key, "[WW] " + title, actors, evals, durations[0], actions=actions,
                   furniture=furniture, tags=["sims4", "wickedwhims", *tags], source=source)
    group = (xml_id, author.casefold(), furniture,
             tuple((b["actorId"], b["explicitId"], b["genders"]) for b in bindings),
             tuple(sorted({(p["actor"], p["target"]) for p in pairs})))
    return sid, group, sink.scenes[sid]["source"]


def _series(scenes, sink):
    by_name = defaultdict(set)
    numbered = defaultdict(dict)
    parts = {}
    for sid, group, source in scenes:
        for label in (source["stage"], source["title"]):
            if label:
                by_name[group, label.casefold()].add(sid)
        match = _NUMBERED.fullmatch(source["title"])
        if match:
            family, part = match.groups()
            parts[sid] = (family.casefold(), int(part))
            order = numbered[group, family.casefold()]
            order.setdefault(int(part), []).append((sid, source))
    for sid, group, source in scenes:
        targets = source["nextStages"]
        if not targets:
            continue
        check(len(targets) == 1, "ambiguous_series")
        matches = by_name[group, targets[0].casefold()]
        check(matches, "missing_stage")
        check(len(matches) == 1, "ambiguous_series")
        target = next(iter(matches))
        if sid in parts and target in parts and parts[sid][0] == parts[target][0]:
            check(parts[target][1] == parts[sid][1] + 1, "missing_stage")
        sink.link(sid, target)
    # Uma numeração pode ajudar a consulta manual, sem conceder avanço automático.
    for order in numbered.values():
        if (len(order) < 2 or sorted(order) != list(range(1, len(order) + 1))
                or any(len(v) != 1 for v in order.values())):
            continue
        for i in range(1, len(order)):
            _, source = order[i][0]
            target, dest = order[i + 1][0]
            if source["nextStages"] or target in sink.previous:
                continue
            source.update(sequence="inferred", part=i, suggestedNext=target)
            dest["part"] = i + 1


def convert(data, sink):
    clips, aliases, strings, xml = {}, defaultdict(list), {}, []
    xml_size = 0
    for kind, group, instance, payload in dbpf.resources(data):
        resource = f"{kind:08x}:{group:08x}:{instance:016x}"
        if kind == dbpf.CLIP:
            name = ww_motion.clip_name(payload)
            key = name.casefold()
            check(key not in clips, "ambiguous_clip")
            clips[key] = name, resource, payload
            aliases[key.split(":")[-1]].append(key)
        elif kind == dbpf.STBL:
            for k, value in dbpf.strings(payload).items():
                check(len(strings) < 65536, "string_limit")
                strings.setdefault(k, value)
        elif kind == dbpf.XML:
            xml_size += len(payload)
            check(xml_size <= 16 << 20, "xml_limit")
            xml.append((resource, payload))
    scenes = [_scene(item, ref, strings, clips, aliases, sink)
              for ref, payload in xml for item in _tuning(payload)]
    _series(scenes, sink)
