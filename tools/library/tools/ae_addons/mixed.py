# SPDX-License-Identifier: GPL-3.0-only
"""Origens locais explícitas e reconstrução sobre a cópia protegida da adoção."""
import os
import shutil

from tools.ae_convert import convert as convert_original
from . import adoption, inputs, prepared


def import_source(source, dest, *, base, progress, packs):
    if not base and prepared.accepts(source):
        return prepared.import_source(source, dest, progress, packs)
    return inputs.import_source(source, dest, base=base, progress=progress, packs=packs)


def external(path, packs):
    folder = path / "_prepared"
    if os.path.lexists(folder):
        packs.checked(folder)
        packs.require(not os.path.lexists(path / "_external"), "Ambiguidade entre fonte e conversão local.")
        return "prepared", folder, None
    return inputs.external(path, packs)


def convert(source, folder, label, fmt, *, clips):
    if fmt == "prepared":
        import packs
        return prepared.convert(source, folder, label, packs)
    return convert_original(source, folder, label, fmt, clips=clips)


def credits(root, dest, item, packs):
    """Conservar também o aviso do conversor offline e distinguir o ID da cópia."""
    original = root / "_prepared/CONVERSION.txt"
    packs.require(packs.checked(original, False).st_size <= 64 << 10, "Aviso de origem inválido.")
    with (dest / "CONVERSION.txt").open("xb") as out:
        out.write(original.read_bytes())
        out.write(("\nAE Animation Manager 0.6.0 / Local converted pack ID " + item["id"] + "\n").encode())
    return True


def assemble(store, stage, items, progress, cancel, workers):
    """Substitui somente a preparação HKX quando a primeira origem veio da adoção."""
    import game
    import packs
    import storage
    from bake_contacts import bake_dist
    from . import assembly

    packs.require("[" not in str(store.root) and "]" not in str(store.root),
                  "O cálculo de contatos exige uma pasta sem colchetes.")
    base = dict(items[0])
    caches, extras = [], []
    labels = {base["label"]}
    for item in items[1:]:
        path = store.cache(item)
        origin = external(path, packs)
        packs.require(origin, "Um complemento HKX precisa da base OStim original. "
                      "Nesta biblioteca use WW, VaM, SLAL com OANIM ou uma pasta convertida.")
        packs.require(item["label"] not in labels, "Dois pacotes têm o mesmo identificador curto.")
        labels.add(item["label"])
        extras.append((item, origin))
        caches.append((item, path))

    progress("Conferindo cópia original da adoção", 0, 0)
    info = adoption.prepare_base(store, stage, base, storage=storage, game=game, packs=packs, progress=progress)
    items[0] = base
    if extras:
        assembly.combine(stage, extras, info, packs, progress)
        progress("Building contact tracks", 0, info["total_playable"])
        result = bake_dist(str(stage), workers=workers, log=lambda *_: None, cancel=cancel,
                           progress=lambda i, n: progress("Building contact tracks", i, n))
        packs.require(result and not cancel.is_set(), "Operação cancelada. A biblioteca foi preservada.")
        folder = stage / "pack-credits"
        folder.mkdir(exist_ok=True)
        for item, path in caches:
            dest = folder / item["label"]
            packs.require(not os.path.lexists(dest), "Créditos já existentes no grupo protegido.")
            dest.mkdir()
            if (path / "_notices").is_dir():
                for notice in (path / "_notices").iterdir():
                    packs.checked(notice, False)
                    with notice.open("rb") as src, (dest / notice.name).open("xb") as target:
                        shutil.copyfileobj(src, target)
            packs.require(assembly.write_credits(item, path, dest, packs), "Origem sem créditos.")
    # Sem complementos, não reescrever manifesto, contatos, créditos ou arquivos de origem.
    summary = game.verify_catalog(stage, progress)
    packs.require((summary["scenes"], summary["clips"]) == (info["total_playable"], info["verified_files"]),
                  "A montagem diverge da seleção.")
    for item, path in caches:
        packs.require(store.cache(item) == path, "Uma fonte mudou durante a montagem.")
    counts = {key: record["total"] for key, record in info["pack_stats"].items()}
    return dict(summary, packScenes=counts, adopted=True)


def before_commit(store, items):
    if items[0].get("adopted"):
        import packs
        import storage
        adoption.verify_base(store, items[0], storage=storage, packs=packs)
