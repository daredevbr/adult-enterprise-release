# SPDX-License-Identifier: GPL-3.0-only
"""Adoção explícita de uma biblioteca já convertida, sob a trava do gestor."""
import hashlib
import os
import stat

from tools.ae_catalog.catalog import encoded
from .inputs import _copy


# Diretórios de metadados emitidos pelo conversor OStim de 8041cfa.
_DATA = {"scenes", "actions", "action tags", "facial expressions", "furniture types",
         "sequences", "voice sets", "options", "actor properties", "equip objects", "events"}
_EXTRA = "Arquivo não reconhecido em uma pasta gerenciada. Confira a biblioteca antes de adotar."
_CHANGED = "A biblioteca mudou. Confira o conteúdo novamente antes de adotar."
_HISTORY = "Não foi possível confirmar a cópia original da adoção. Preserve o histórico da biblioteca."


def _digest(stamps):
    return hashlib.sha256(encoded(stamps)).hexdigest()


def fingerprint(store, storage):
    """Vincula a prévia às seis pastas, sem incluir o recibo ou preferências."""
    return _digest(storage.stamps(store.base, storage.FOLDERS))


def _limit(folder, key, packs):
    name = key[-1].casefold()
    ext = os.path.splitext(name)[1]
    if folder == "animations" and len(key) == 1:
        if name == "manifest.json":
            return 128
        if ext == ".oanim":
            return 32
    if folder == "data":
        if len(key) == 1 and name == "contact_tracks.bin":
            return 128
        if len(key) >= 2 and key[0].casefold() in _DATA and ext == ".json":
            return packs.LIMITS[".json"]
    if folder == "icons" and ext == ".png":
        return packs.LIMITS[".dds"]
    if folder == "sounds" and ext == ".wav":
        return packs.LIMITS[".wav"]
    if folder == "translations" and ext == ".txt":
        return packs.LIMITS[".txt"]
    if folder == "pack-credits" and (ext in (".txt", ".md")
                                     or name in ("license", "licence", "notice", "copyright")):
        return packs.LIMITS[".txt"]
    raise packs.Problem(_EXTRA)


def _copy_folder(base, stage, folder, packs, progress):
    # folder_files só enumera arquivos. Preservar também os diretórios vazios.
    pending, count = [()], 0
    while pending:
        prefix = pending.pop()
        src = (base / folder).joinpath(*prefix)
        target = (stage / folder).joinpath(*prefix)
        packs.checked(src)
        packs.checked(target.parent)
        target.mkdir()
        with os.scandir(src) as children:
            for entry in children:
                count += 1
                packs.require(count <= packs.MAX_FILES and len(prefix) < 32, _EXTRA)
                path = src / packs.clean_name(entry.name)
                key = prefix + (entry.name,)
                if stat.S_ISDIR(path.lstat().st_mode):
                    packs.regular(path, True)
                    pending.append(key)
                    continue
                info = packs.regular(path)
                packs.require(info.st_size <= _limit(folder, key, packs) << 20, _EXTRA)
                dest = target / entry.name
                _copy(path, info, dest, packs)
                if dest.suffix.lower() == ".json":
                    packs.check_data(dest, key)
                if count % 50 == 0:
                    progress("Copiando biblioteca local", count, 0)


def adopt(store, *, storage, game, packs, progress, expected=None):
    """A chamada é exclusiva da ação de adoção confirmada, nunca da inspeção."""
    packs.require(store.status()["status"] == "unmanaged",
                  "A adoção exige uma biblioteca local sem registro do gestor.")
    tx, current, old = store.begin(replace=True)
    try:
        packs.require(current is None and old[storage.RECEIPT] is None, _CHANGED)
        original = {name: old[name] for name in storage.FOLDERS}
        uid = _digest(original)
        packs.require(expected is None or expected == uid, _CHANGED)
        summary = game.verify_catalog(store.base, progress)
        stage = tx / "new"
        for name, stamp in original.items():
            if stamp is not None:
                _copy_folder(store.base, stage, name, packs, progress)
        packs.require(game.verify_catalog(stage, progress) == summary, _CHANGED)
        progress("Saving previous library", 0, 0)
        packs.require(storage.stamps(stage, storage.FOLDERS) == original, _CHANGED)
        # commit reconfere os arquivos ativos antes de publicar o diário e mover as pastas.
        # O rótulo é exigido por validate_packs. Nenhum material de origem é inventado.
        item = dict(id=uid, name="Biblioteca local", label="OStim", adopted=True, adoptionId=tx.name)
        store.commit(tx, old, [item], dict(summary, adopted=True))
        return store.status()
    except BaseException:
        # Após o diário de operação existir, o histórico pode guardar a única cópia original.
        if not storage.exists(tx / "operation.json"):
            storage.clear_scratch(tx)
        raise


def _operation(store, tx_id, storage, packs):
    """Somente uma operação concluída, ainda instalada e no mesmo destino."""
    tx = store.history / storage.valid_id(tx_id)
    packs.checked(tx)
    data = storage.read_json(tx / "operation.json")
    packs.require(data["id"] == tx_id and data == storage.read_json(tx / "installed.json")
                 and not storage.exists(tx / "restored.json"), _HISTORY)
    if hasattr(storage, "check_history"):
        storage.check_history(data, store.location)
    else:
        packs.require(data.get("location") == store.location, _HISTORY)
    storage.check_stamps(data["old"])
    storage.check_stamps(data["new"])
    return data


def _original(store, item, storage, packs):
    # A origem vem do recibo ativo conferido, nunca de um caminho ou ID livre da interface.
    packs.require(not store.read_only and not storage.exists(store.pending), _HISTORY)
    state = storage.receipt(store.base)
    packs.require(state and state["summary"].get("adopted") is True, _HISTORY)
    saved = state["packs"][0]
    packs.require(saved.get("adopted") is True and item.get("adopted") is True
                  and saved["label"] == item["label"] == "OStim" and saved["id"] == item["id"], _HISTORY)
    current = _operation(store, state["id"], storage, packs)
    packs.require(current["new"] == {**state["digests"],
                                    storage.RECEIPT: storage.stamp(store.base / storage.RECEIPT)}, _HISTORY)
    # Sem adoptionId, só o próprio primeiro recibo prova que a versão anterior era manual.
    tx_id = storage.valid_id(saved.get("adoptionId", state["id"]))
    packs.require(item.get("adoptionId", state["id"]) == tx_id, _HISTORY)
    if tx_id == state["id"]:
        packs.require(len(state["packs"]) == 1, _HISTORY)
        adoption = current
    else:
        packs.require(current["old"][storage.RECEIPT] is not None, _HISTORY)
        adoption = _operation(store, tx_id, storage, packs)
    old, new = adoption["old"], adoption["new"]
    folders = {name: old[name] for name in storage.FOLDERS}
    packs.require(old[storage.RECEIPT] is None and new[storage.RECEIPT] is not None
                  and all(new[name] == stamp for name, stamp in folders.items())
                  and _digest(folders) == item["id"], _HISTORY)
    source = store.history / tx_id / "old"
    packs.checked(source)
    packs.require({p.name.casefold() for p in source.iterdir()} ==
                  {name.casefold() for name, stamp in folders.items() if stamp is not None}
                  and storage.stamps(source) == old, _HISTORY)
    return tx_id


def verify_base(store, item, *, storage, packs):
    """Repetir imediatamente antes do commit para conferir a adoção e sua cópia preservada."""
    try:
        return _original(store, item, storage, packs)
    except (OSError, ValueError, TypeError, LookupError, RecursionError, AttributeError):
        raise packs.Problem(_HISTORY) from None


def prepare_base(store, stage, item, *, storage, game, packs, progress):
    """Reconstrói só a base adotada em new/ antes de combinar os complementos selecionados."""
    packs.require(stage.name == "new" and stage.parent.parent == store.history, _HISTORY)
    storage.valid_id(stage.parent.name)
    packs.checked(stage)
    packs.require(not any(stage.iterdir()) and not storage.exists(stage.parent / "operation.json"),
                  "Escolha uma transação nova e vazia para reconstruir a biblioteca.")
    tx_id = verify_base(store, item, storage=storage, packs=packs)
    original = store.history / tx_id / "old"
    for name in storage.FOLDERS:
        if storage.exists(original / name):
            _copy_folder(original, stage, name, packs, progress)
    summary = game.verify_catalog(stage, progress)
    packs.require(_digest(storage.stamps(stage, storage.FOLDERS)) == item["id"], _HISTORY)
    # Persistir o vínculo legado somente no próximo recibo efetivamente publicado.
    item["adoptionId"] = tx_id
    return dict(pack_stats={item["label"]: {"total": summary["scenes"]}},
                total_playable=summary["scenes"], verified_files=summary["clips"], adoptionId=tx_id)
