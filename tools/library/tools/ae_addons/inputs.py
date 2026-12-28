# SPDX-License-Identifier: GPL-3.0-only
"""Entradas opcionais do gestor. Só o cache privado recebe os bytes selecionados."""
import hashlib
import os
import stat


# Marcador da pasta, formato e limite da entrada do conversor em MiB.
_MARKERS = {
    "ww.package": ("ww", 256),
    "vam.var": ("vam", 64),
    "vam.vap": ("vam", 16),
    "vam.json": ("vam", 16),
    "vam.bvh": ("vam", 16),
    "slal.json": ("slal", 8),
}
_DIRECT = {"." + name.split(".")[1]: name for name in _MARKERS if name != "slal.json"}
_ROOT = "_external"
_LIMIT = "The selected add-on exceeds the size limit."
_AMBIGUOUS = "Choose a folder with one WW, VaM or SLAL source."


def _children(folder, packs):
    # Só um nível. Não seguir pastas vizinhas nem procurar dependências.
    with os.scandir(folder) as entries:
        for index, entry in enumerate(entries):
            packs.require(index < packs.MAX_FILES, _LIMIT)
            yield folder / entry.name


def _folder(source, packs):
    markers, notices = [], []
    clips = None
    for path in _children(source, packs):
        name = path.name.casefold()
        if name in _MARKERS:
            markers.append((name, path))
        elif name == "clips":
            clips = path
        else:
            rel = packs.accepted((path.name,), False)
            if rel and rel[0] == "_notices":
                notices.append((path, rel, packs.LIMITS[".txt"]))
    if not markers:
        return None
    packs.require(len(markers) == 1, _AMBIGUOUS)
    marker, path = markers[0]
    kind, limit = _MARKERS[marker]
    entries = [(path, (_ROOT, marker), limit)] + notices
    if kind == "slal":
        packs.require(clips is not None, "SLAL needs a clips folder beside slal.json.")
        packs.checked(clips)
        count = 0
        for track in _children(clips, packs):
            packs.require(track.suffix.lower() == ".oanim",
                          "Choose a flat SLAL clips folder containing only OANIM files.")
            entries.append((track, (_ROOT, "clips", track.name), 12))
            count += 1
        packs.require(0 < count <= 60000, "SLAL needs 1 to 60000 OANIM files.")
    return entries


def _copy(source, info, target, packs):
    digest, size = hashlib.sha256(), 0
    target.parent.mkdir(parents=True, exist_ok=True)
    packs.checked(target.parent)
    with source.open("rb") as inp, target.open("xb") as out:
        packs.require(os.path.samestat(info, os.fstat(inp.fileno())), "Source file replaced.")
        while chunk := inp.read(packs.CHUNK):
            size += len(chunk)
            packs.require(size <= info.st_size, "Source file grew during import.")
            out.write(chunk)
            digest.update(chunk)
    current = packs.checked(source, False)
    packs.require(os.path.samestat(info, current) and size == info.st_size == current.st_size
                  and info.st_mtime_ns == current.st_mtime_ns, "Source file changed during import.")
    return digest.hexdigest()


def import_source(source, dest, *, base, progress, packs):
    """Contrato de packs.import_pack com seleção privada para complementos."""
    suffix = source.suffix.lower()
    if base or suffix == ".zip":
        return packs.import_pack(source, dest, base=base, progress=progress)
    packs.checked(source.parent)
    if stat.S_ISDIR(source.lstat().st_mode):
        packs.checked(source)
        entries = _folder(source, packs)
    elif suffix in _DIRECT:
        marker = _DIRECT[suffix]
        entries = [(source, (_ROOT, marker), _MARKERS[marker][1])]
    else:
        entries = None
    if entries is None:
        return packs.import_pack(source, dest, base=base, progress=progress)

    packs.checked(dest.parent)
    packs.clean_name(dest.name)
    packs.require(source not in dest.parents, "Choose a cache outside the selected source.")
    packs.require(len(entries) <= packs.MAX_FILES, _LIMIT)
    total, names, plan = 0, set(), []
    for path, rel, limit in entries:
        packs.clean_name(path.name)
        info = packs.checked(path, False)
        total += info.st_size
        packs.require(info.st_size <= limit << 20 and total <= packs.MAX_TOTAL, _LIMIT)
        key = "/".join(rel).casefold()
        packs.require(key not in names, "Duplicate file in this add-on.")
        names.add(key)
        plan.append((path, rel, info))

    dest.mkdir()
    rows = []
    for path, rel, info in plan:
        target = dest.joinpath(*rel)
        checksum = _copy(path, info, target, packs)
        packs.check_data(target, rel)
        rows.append(("/".join(rel), checksum))
        if len(rows) == 1 or len(rows) % 50 == 0 or len(rows) == len(plan):
            progress("Reading pack", len(rows), len(plan))
    return packs.tree_hash(rows)


def external(path, packs):
    """Identifica o formato no cache já verificado pelo gestor, sem reler os clipes."""
    folder = path / _ROOT
    try:
        folder.lstat()
    except FileNotFoundError:
        return None
    packs.checked(folder)
    children = list(_children(folder, packs))
    markers = [p for p in children if p.name in _MARKERS]
    packs.require(len(markers) == 1, _AMBIGUOUS)
    item = markers[0]
    packs.regular(item)
    kind = _MARKERS[item.name][0]
    clips = None
    if kind == "slal":
        clips = folder / "clips"
        packs.require(clips in children, "Missing SLAL clips folder.")
        packs.regular(clips, True)
    packs.require(len(children) == (2 if clips else 1), _AMBIGUOUS)
    return kind, item, clips
