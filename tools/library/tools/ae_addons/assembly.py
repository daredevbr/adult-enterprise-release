# SPDX-License-Identifier: GPL-3.0-only
"""Inclui conversões isoladas apenas na reconstrução privada anterior ao cálculo dos contatos."""
import os
from pathlib import Path

from tools.ae_catalog.catalog import encoded
from tools.ae_catalog.clips import Problem, read_json
from .mixed import convert
from tools.ae_scratch import ScratchDirectory

from .mixed import external, credits


def partition(items, paths, packs):
    legacy, extras = [], []
    labels = set()
    for index, (item, path) in enumerate(zip(items, paths)):
        label = item["label"]
        packs.require(label not in labels, "Two sources have the same short label.")
        labels.add(label)
        source = external(path, packs)
        if source:
            packs.require(index, "External packs cannot replace the OStim base.")
            extras.append((item, source))
        else:
            legacy.append(item)
    return legacy, extras


def write_credits(item, root, dest, packs):
    origin = external(root, packs)
    if not origin:
        return False
    if origin[0] == "prepared":
        return credits(root, dest, item, packs)
    kind = {"ww": "The Sims 4 WickedWhims", "vam": "Virt-A-Mate", "slal": "SLAL with local OANIM"}
    text = (f"AE-OSTIM56 local import. {kind[origin[0]]}.\n"
            "Keep the original files, notices and terms. No redistribution rights granted.\n"
            "Source ID " + item["id"] + "\n")
    with (dest / "CONVERSION.txt").open("xb") as stream:
        stream.write(text.encode())
    return True


def _append(stage, manifest, scenes, folder, item, counts, packs):
    label = item["label"]
    animations = manifest["animations"]
    incoming = read_json(folder / "animations/manifest.json", 128 << 20)
    entries = incoming["animations"]
    packs.require(len(entries) == counts["clips"] and
                  not set(entries).intersection(animations), "Clip name collision.")
    for name, meta in entries.items():
        # O leitor e o cálculo de contatos do gestor têm limites mais estritos que o índice.
        packs.require(meta["version"] == 2 and meta["numBones"] in (52, 56)
                      and 0 < meta["duration"] <= 120, "Expected compatible OANM v2 motion.")
        file = name + ".oanim"
        path = folder / "animations" / file
        target = stage / "animations" / file
        packs.require(not os.path.lexists(target), "Clip name collision.")
        path.rename(target)
        animations[name] = dict(meta, pack=label)
    destination = stage / "data/scenes" / label
    destination.mkdir()
    definitions = list((folder / "data/scenes").glob("*.json"))
    packs.require(len(definitions) == counts["scenes"], "Incomplete add-on catalog.")
    for path in definitions:
        key = path.stem.lower()
        packs.require(key not in scenes, "Scene name collision.")
        scenes.add(key)
        raw = read_json(path, 4 << 20)
        raw["modpack"] = label
        with (destination / path.name).open("xb") as output:
            output.write(encoded(raw))
    manifest["packs"][label] = len(entries)
    manifest.setdefault("externalSources", {})[label] = dict(incoming["source"], id=item["id"])


def combine(stage, extras, info, packs, progress):
    """O gestor conserva a transação, a validação final e o retorno da geração anterior."""
    if not extras:
        return
    target = stage / "animations/manifest.json"
    manifest = read_json(target, 128 << 20)
    entries = manifest["animations"]
    packs.require(isinstance(manifest.setdefault("packs", {}), dict), "Invalid pack metadata.")
    packs.require(manifest.get("version") == 2 and len(entries) == info["verified_files"] and
                  all(name == name.lower() for name in entries), "Unexpected base manifest.")
    scenes = {p.stem.lower() for _, _, p in packs.folder_files(stage / "data/scenes")
              if p.suffix.lower() == ".json"}
    for i, (item, (fmt, source, clips)) in enumerate(extras):
        progress("Converting local add-on", i, len(extras))
        label = item["label"]
        packs.require(label not in manifest["packs"] and label not in info["pack_stats"] and
                      label not in manifest.get("externalSources", {}),
                      "Duplicate source label.")
        try:
            with ScratchDirectory(dir=stage.parent, prefix="addon-") as work:
                folder = Path(work) / "converted"
                counts = convert(source, folder, label, fmt, clips=clips)
                progress("Checking local add-on", i + 1, len(extras))
                _append(stage, manifest, scenes, folder, item, counts, packs)
        except Problem as exc:
            raise packs.Problem("Cannot convert " + fmt + " add-on (" + str(exc) + ").") from None
        info["pack_stats"][label] = {"total": counts["scenes"]}
        info["total_playable"] += counts["scenes"]
        info["verified_files"] += counts["clips"]
        if "uniqueClips" in manifest:
            manifest["uniqueClips"] += counts["clips"]
    manifest["totalOanimFiles"] = len(entries)
    packs.require(len(entries) == info["verified_files"] and len(scenes) == info["total_playable"],
                  "Incomplete combined catalog.")
    # O manifesto original aqui pertence somente à pasta new/ desta transação.
    temp = target.with_suffix(".new")
    with temp.open("xb") as output:
        output.write(encoded(manifest))
    os.replace(temp, target)
