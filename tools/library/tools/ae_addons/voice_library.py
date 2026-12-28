# SPDX-License-Identifier: GPL-3.0-only
"""Vozes na mesma transação de seis pastas do gestor. Uso sob a trava do destino."""
import os
import stat

from tools.ae_catalog.clips import check
from . import adoption, inputs, voice_packages as voice


_PARENTS = (voice.WAV.parent, voice.CREDITS.parent, voice.WAV, voice.CREDITS)


def _parents(summary):
    values = summary.get("voiceParents", [])
    check(isinstance(values, list) and len(values) <= len(_PARENTS)
          and all(value in [p.as_posix() for p in _PARENTS] for value in values), "voice_record")
    return {p for p in _PARENTS if p.as_posix() in values}


def _remember(summary, parents, stage):
    summary["voiceParents"] = sorted(p.as_posix() for p in parents if os.path.lexists(stage / p))


def _records(summary):
    rows = summary.get("voicePacks", [])
    check(isinstance(rows, list) and len(rows) <= 32, "voice_limit")
    names, ids = set(), set()
    for row in rows:
        check(isinstance(row, dict) and set(row) == {"name", "id"}, "voice_record")
        voice._name(row["name"])
        check(isinstance(row["id"], str) and voice._HEX.fullmatch(row["id"]), "voice_record")
        names.add(row["name"].lower())
        ids.add(row["id"])
    check(len(names) == len(ids) == len(rows), "voice_duplicate")
    return rows


def _active(store, state, storage, packs):
    """Vincular a propriedade ao recibo instalado e ao diário deste destino."""
    check(state and not storage.exists(store.pending) and not store.read_only, "voice_state")
    operation = adoption._operation(store, state["id"], storage, packs)
    check(operation["new"] == {**state["digests"],
          storage.RECEIPT: storage.stamp(store.base / storage.RECEIPT)}, "voice_record")
    storage.verify_unchanged(state, store.base)
    return _records(state["summary"])


def _previous(store, summary, storage, packs):
    tx_id = storage.valid_id(summary.get("voiceUndo"))
    operation = adoption._operation(store, tx_id, storage, packs)
    saved = store.history / tx_id / "old"
    packs.checked(saved)
    check(storage.stamps(saved) == operation["old"], "voice_backup")
    state = storage.receipt(saved)
    check(state and state["digests"] == {k: operation["old"][k] for k in storage.FOLDERS}, "voice_backup")
    return saved, _records(state["summary"])


def _copy_branch(base, stage, branch, packs):
    """Preservar também pacotes manuais. Nunca mesclar arquivos de mesmo nome divergentes."""
    source, dest = base / branch, stage / branch
    if not os.path.lexists(source):
        return
    packs.checked(source)
    dest.parent.mkdir(exist_ok=True)
    packs.checked(dest.parent)
    pending, count, size = [(source, dest, 0)], 0, 0
    while pending:
        src, out, depth = pending.pop()
        packs.checked(src)
        if depth and os.path.lexists(out):
            packs.checked(out)
            # Sob a mesma chave, uma pasta vinda da base só pode ser a mesma cópia.
            check({p.name for p in src.iterdir()} == {p.name for p in out.iterdir()}, "voice_collision")
        out.mkdir(exist_ok=True)
        packs.checked(out)
        for p in src.iterdir():
            count += 1
            check(count <= packs.MAX_FILES and depth < 32, "voice_limit")
            target = out / packs.clean_name(p.name)
            if stat.S_ISDIR(p.lstat().st_mode):
                packs.regular(p, True)
                pending.append((p, target, depth + 1))
                continue
            info = packs.regular(p)
            size += info.st_size
            limit = adoption._limit(branch.parts[0], (p.name,), packs)
            check(info.st_size <= limit << 20
                  and size <= packs.MAX_TOTAL, "voice_foreign")
            if os.path.lexists(target):
                packs.regular(target)
                check(packs.file_hash(p) == packs.file_hash(target), "voice_collision")
            else:
                inputs._copy(p, info, target, packs)


def preserve(store, stage, current, summary, *, storage, packs):
    """Chamado na remontagem de animações, antes de commit e dentro da mesma trava."""
    if not current:
        return
    prior = current["summary"]
    if not (os.path.lexists(store.base / voice.WAV) or os.path.lexists(store.base / voice.CREDITS)
            or "voicePacks" in prior or "voiceUndo" in prior):
        return
    check(stage.name == "new" and stage.parent.parent == store.history, "voice_stage")
    storage.valid_id(stage.parent.name)
    packs.checked(stage)
    check(not storage.exists(stage.parent / "operation.json"), "voice_stage")
    records = _active(store, current, storage, packs)
    owned = {p for p in _parents(prior) if not os.path.lexists(stage / p)}
    for row in records:
        voice.read(store.base, row)
        check(not any(os.path.lexists(stage / branch / row["name"])
                      for branch in (voice.WAV, voice.CREDITS)), "voice_collision")
    _copy_branch(store.base, stage, voice.WAV, packs)
    _copy_branch(store.base, stage, voice.CREDITS, packs)
    for row in records:
        voice.read(stage, row)
    for key in ("voicePacks", "voiceUndo"):
        if key in prior:
            summary[key] = prior[key]
    if "voiceParents" in prior:
        _remember(summary, owned, stage)


def _discard_staged(stage, row, storage):
    # Nunca retirar uma pasta ativa. Esta é uma cópia recém-criada, antes do diário.
    voice.read(stage, row)
    for branch in (voice.WAV, voice.CREDITS):
        storage.clear_scratch(stage / branch / row["name"])


def change(store, *, expected, storage, packs, add=None, remove=None, restore=False,
           progress=lambda *_: None):
    """Uma inclusão, uma retirada integral pelo ID completo ou o retorno das vozes."""
    check(type(restore) is bool and sum((add is not None, remove is not None, restore)) == 1,
          "voice_selection")
    if add is not None:
        check(isinstance(add, voice.Package), "voice_selection")
        addition = add.record()
    tx, state, old = store.begin()
    try:
        check(state and state["id"] == expected, "voice_state")
        summary = dict(state["summary"])
        records = list(_active(store, state, storage, packs))
        if add is not None:
            check(len(records) < 32, "voice_limit")
            check(all(r["name"].lower() != addition["name"].lower() for r in records), "voice_collision")
        if remove is not None:
            check(any(row["id"] == remove for row in records), "voice_owner")
        if restore:
            saved, previous = _previous(store, summary, storage, packs)

        stage = tx / "new"
        for folder in storage.FOLDERS:
            if old[folder] is not None:
                adoption._copy_folder(store.base, stage, folder, packs, progress)
        check(storage.stamps(stage, storage.FOLDERS) == state["digests"], "voice_stage")
        owned = _parents(summary) | {p for p in _PARENTS if not os.path.lexists(stage / p)}
        for row in records[:]:
            if restore or remove == row["id"]:
                _discard_staged(stage, row, storage)
                records.remove(row)
        if restore:
            for row in previous:
                records.append(voice._write_stage(stage, voice.read(saved, row)))
        elif add is not None:
            records.append(voice._write_stage(stage, add))
        for parent in reversed(_PARENTS):
            folder = stage / parent
            if parent in owned and os.path.lexists(folder):
                packs.checked(folder)
                if not any(folder.iterdir()):
                    folder.rmdir()
        _remember(summary, owned, stage)
        staged = storage.stamps(stage)
        progress("Conferindo vozes", len(records), len(records))
        check(storage.stamps(stage) == staged, "voice_stage")
        if restore:
            check(_previous(store, summary, storage, packs) == (saved, previous), "voice_backup")
        for row in records:
            voice.read(stage, row)
        summary.update(voicePacks=records, voiceUndo=tx.name)
        items = state["packs"]
        if items[0].get("adopted"):
            original = adoption.verify_base(store, items[0], storage=storage, packs=packs)
            items[0]["adoptionId"] = original
        store.commit(tx, old, items, summary)
        return store.status()
    except BaseException:
        if not storage.exists(tx / "operation.json"):
            storage.clear_scratch(tx)
        raise


def execute(folder, *, confirmation, add=None, remove=None, restore=False, progress=lambda *_: None):
    """Fronteira do backend. O perfil revisado deve habilitar vozes explicitamente."""
    import game
    import packs
    import storage
    from _ae_profiles import PROFILES
    from . import controller

    with controller._locked(folder, game, PROFILES) as (runner, profile, token):
        store = storage.Store(runner.root)
        status, _ = controller._preview(store, storage, runner, profile, token)
        check(status["status"] == "installed" and status["confirmation"] == confirmation, "voice_state")
        check(profile.get("voices") is True, "voice_profile")
        change(store, expected=status["id"], storage=storage, packs=packs, add=add, remove=remove,
               restore=restore, progress=progress)
        return controller._preview(store, storage, runner, profile, token)[0]
