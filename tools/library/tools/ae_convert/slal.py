# SPDX-License-Identifier: GPL-3.0-only
"""SLAL com trilhas OANIM locais. Sem extração, execução de HKX ou criação de hubs.

Adaptado de charleskleinman/OStimGTA, tools/convert_slal.py, a5c8b03f (GPL-3.0).
AE, 27/12/2026. Resolução por pacote, validação integral e séries sem lacunas.
"""
from collections import defaultdict
import os
from pathlib import Path
import re
import stat

from tools.ae_catalog.clips import check, close, identifier, parse_json, plain, read_clip


_NONHUMAN = set("""
    creature creatures bestiality beast animal animals canine dog dogs wolf wolves horse horses
    equine bear bears troll trolls draugr spider spiders chaurus falmer giant giants werewolf
    werewolves dragon dragons sabrecat skeever mammoth horker spriggan gargoyle lurker seeker
    atronach netch riekling boar deer elk fox goat cow chicken rabbit mudcrab slaughterfish
    ashhopper bristleback vampirelord dwarven centurion sphere
""".split())
_SEX = {"female": "female", "f": "female", "male": "male", "m": "male"}
_SUPPORTS = {"bed", "singlebed", "doublebed", "bedroll", "chair", "throne", "bench",
             "stool", "sofa", "table", "desk", "counter", "wall", "standingwall"}


def _index(clips):
    check(stat.S_ISDIR(plain(clips).st_mode), "unsafe_path")
    exact, suffixes = {}, defaultdict(list)
    with os.scandir(clips) as entries:
        for n, entry in enumerate(entries):
            check(n < 60000, "invalid_layout")
            path = Path(entry.path)
            if path.suffix.lower() != ".oanim":
                continue
            check(stat.S_ISREG(plain(path).st_mode), "unsafe_path")
            key = identifier(path.stem).casefold()
            check(key not in exact, "ambiguous_id")
            exact[key] = path
            if "-" in key:
                suffixes[key.split("-", 1)[1]].append(path)
    return exact, suffixes


def _resolve(index, reference, animation, slot, number):
    # Um ID declarado nunca é trocado por uma aproximação de nome de arquivo.
    if reference == "":
        keys = (f"{animation}_a{slot}_s{number}", f"{animation}_s{number}_a{slot}")
    else:
        keys = (identifier(reference).casefold(),)
        # Um nome convencional declarado também deve corresponder à posição da etapa.
        match = re.search(r"_a([0-9]+)_s([0-9]+)$", keys[0])
        reverse = re.search(r"_s([0-9]+)_a([0-9]+)$", keys[0])
        if match or reverse:
            indices = tuple(map(int, (match or reverse).groups()))
            check(indices == ((slot, number) if match else (number, slot)), "incompatible_series")
    exact, suffixes = index
    paths = [exact[k] for k in keys if k in exact]
    if not paths:
        paths = [p for k in keys for p in suffixes.get(k, ())]
    check(paths, "clip_missing")
    check(len(paths) == 1, "ambiguous_id")
    return paths[0]


def _tags(raw):
    if isinstance(raw, str):
        raw = re.split(r"[,;\s]+", raw)
    check(isinstance(raw, list) and all(isinstance(t, str) for t in raw), "invalid_tags")
    tags = [t.strip().lower() for t in raw if t.strip()]
    check(not any(_NONHUMAN.intersection(re.split(r"[,;\s]+", t)) for t in tags), "nonhuman")
    return tags


def _human(obj):
    check(isinstance(obj, dict), "invalid_layout")
    check(not any(obj.get(k) for k in ("creature_race", "creatures", "creature")), "nonhuman")
    race = obj.get("race", "")
    check(isinstance(race, str) and race.strip().lower() in
          ("", "human", "nord", "imperial", "breton", "redguard"), "nonhuman")
    return _tags(obj.get("tags", []))


def _offset(obj):
    # Coordenadas e ângulos permanecem em unidades Skyrim e graus, como em ostim_graph.h.
    raw = obj.get("offset", {})
    check(isinstance(raw, dict) and set(raw) <= {"x", "y", "z", "r", "rot"}, "invalid_offset")
    result = dict(raw)
    if "rot" in result:
        check("r" not in result, "invalid_offset")
        result["r"] = result.pop("rot")
    for field, axis in (("side", "x"), ("forward", "y"), ("up", "z"), ("rotate", "r")):
        if field in obj:
            check(axis not in result, "invalid_offset")
            result[axis] = obj[field]
    check(all(type(v) in (int, float) and abs(v) < 3.4e38 for v in result.values()),
          "invalid_offset")
    return result


def _declared_sex(kind):
    check(isinstance(kind, str), "nonhuman")
    kind = kind.strip().lower()
    check(kind in _SEX or kind == "human", "nonhuman")
    return _SEX.get(kind)


def _actor(actor, stage):
    _human(stage)
    sex = _declared_sex(actor.get("type"))
    if "type" in stage:
        check(_declared_sex(stage["type"]) == sex, "incompatible_series")
    result = {"type": "human"}
    if sex:
        result["intendedSex"] = sex
    offset = {**_offset(actor), **_offset(stage)}
    if offset:
        result["offset"] = offset
    return result


def _role(actor):
    """O papel funcional precisa ser constante no mesmo slot da série inteira."""
    def label(value):
        check(value is None or (isinstance(value, str) and value.strip()), "invalid_role")
        return value.strip().casefold() if value is not None else None

    stages = actor["stages"]
    check(all(isinstance(s, dict) for s in stages), "invalid_layout")
    role = actor.get("role", stages[0].get("role"))
    expected = label(role)
    for stage in stages:
        check(label(stage.get("role", actor.get("role"))) == expected, "incompatible_series")
    return role


def convert(data: bytes, clips: Path, sink):
    """Uma definição SLAL explícita e uma pasta plana de OANIM do mesmo pacote."""
    document = parse_json(data)
    check(isinstance(document, dict), "invalid_layout")
    animations = document.get("animations")
    check(isinstance(animations, list) and animations, "invalid_layout")
    index = _index(clips)
    seen = set()
    for anim in animations:
        tags = _human(anim)
        original = anim.get("id") or anim.get("name")
        key = identifier(original).casefold()
        check(key not in seen, "ambiguous_id")
        seen.add(key)
        name = anim.get("name") or original
        check(isinstance(name, str) and name.strip(), "invalid_layout")
        supports = _SUPPORTS.intersection(tags)
        check(len(supports) <= 1, "ambiguous_furniture")
        furniture = next(iter(supports), "none")
        cast = anim.get("actors")
        check(isinstance(cast, list) and 1 <= len(cast) <= 8, "invalid_layout")
        for actor in cast:
            _human(actor)
            check(isinstance(actor.get("stages"), list) and actor["stages"], "incomplete_series")
        total = len(cast[0]["stages"])
        check(all(len(a["stages"]) == total for a in cast), "incomplete_series")
        roles = [_role(actor) for actor in cast]
        previous = None
        for number in range(1, total + 1):
            actors, paths = [], []
            for slot, actor in enumerate(cast, start=1):
                stage = actor["stages"][number - 1]
                actors.append(_actor(actor, stage))
                paths.append(_resolve(index, stage.get("id", ""), key, slot, number))
            meta = [read_clip(p) for p in paths]
            duration, loop = meta[0]["duration"], meta[0]["looping"]
            check(all(close(m["duration"], duration, 1e-6) and m["looping"] == loop
                      for m in meta), "incompatible_tracks")
            # Preservar papéis declarados. Tipo e tags não identificam o executante.
            source = dict(animationId=original, stage=number, clips=[p.name for p in paths],
                          actorTypes=[a["type"] for a in cast], roles=roles,
                          evidence=dict(roles="declared" if all(roles) else "unknown",
                                        action="unknown", direction="unknown"))
            title = f"{name} (S{number})" if total > 1 else name
            current = sink.add(f"{key}_s{number}", title, actors, paths, duration,
                               tags=tags, furniture=furniture, loop=loop, source=source)
            if previous is not None:
                sink.link(previous, current)
            previous = current
