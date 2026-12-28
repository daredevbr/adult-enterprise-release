# SPDX-License-Identifier: GPL-3.0-only
"""Resumo local para a janela. A autorização de escrita continua no backend sob trava."""
from collections import Counter
import hashlib
import os
import stat

from tools.ae_catalog.clips import check, parse_json, read_bytes
from . import adoption, controller, voice_library, voice_packages as voice


def reason(info, pending=False):
    if not info:
        return "Abra uma instalação para aplicar vozes."
    if info["status"] == "interrupted":
        return "Recupere a operação interrompida no Histórico."
    if pending:
        return "Aplique ou descarte a seleção de animações primeiro."
    if info["destination"].get("voices") is not True or info["destination"]["revision"] not in ("estudio57", "volta060", "sala060", "retomada060", "saida060", "pausa060", "folego060"):
        return "Esta edição permite gerenciar animações e preparar vozes offline."
    if info["status"] == "unmanaged":
        return "Verifique e adote a biblioteca com uma cópia de segurança."
    if (info["status"] != "installed" or info.get("notice") or not info.get("confirmation")
            or not info.get("packs")):
        return "Conclua a instalação da base de animações para incluir vozes."
    return ""


def _details(base, row, packs):
    # O resumo usa apenas o crédito conferido pelo ID. A transação confere os WAVs.
    path = base / voice.CREDITS / row["name"] / "receipt.txt"
    packs.checked(path, False)
    raw = read_bytes(path, 64 << 10)
    check(hashlib.sha256(raw).hexdigest() == row["id"], "voice_record")
    data = parse_json(raw)
    check(isinstance(data, dict) and data.get("name") == row["name"] and data.get("schema") == 1
          and data.get("owner") == "AE-Voices" and isinstance(data.get("files"), dict)
          and 0 < len(data["files"]) <= 128 and isinstance(data.get("credit"), str)
          and 0 < len(data["credit"]) <= 2048
          and all(c.isprintable() or c == "\n" for c in data["credit"]), "voice_record")
    groups = Counter(key.rpartition("/")[0] for key in data["files"])
    check(set(groups) <= voice.CATEGORIES, "voice_category")
    return dict(row, categories=dict(groups), credit=data["credit"])


def _foreign(base, names, packs):
    result = []
    folder = base / voice.WAV
    for path in (folder.parent, folder):
        if not os.path.lexists(path):
            return []
        packs.checked(path)
    # A pasta selecionada é o limite. Nunca abrir ou procurar clipes de terceiros.
    for count, child in enumerate(folder.iterdir(), 1):
        check(count <= packs.MAX_FILES, "voice_limit")
        if child.name.casefold() not in names:
            packs.checked(child, stat.S_ISDIR(child.lstat().st_mode))
            result.append(packs.clean_name(child.name))
    return sorted(result, key=str.casefold)


def _saved(store, tx_id, storage, packs):
    operation = adoption._operation(store, tx_id, storage, packs)
    saved = store.history / tx_id / "old"
    packs.checked(saved)
    check(storage.stamp(saved / storage.RECEIPT) == operation["old"][storage.RECEIPT], "voice_backup")
    previous = storage.receipt(saved)
    if previous:
        check(previous["digests"] == {k: operation["old"][k] for k in storage.FOLDERS}, "voice_backup")
        return previous["summary"]
    return None


def snapshot(store, state, storage, packs, *, history):
    """Lê somente resumos ligados ao destino. O retorno revalida o conteúdo integral."""
    operation = adoption._operation(store, state["id"], storage, packs)
    check(operation["new"][storage.RECEIPT] == storage.stamp(store.base / storage.RECEIPT),
          "voice_record")
    rows = voice_library._records(state["summary"])
    if not history:
        return dict(rows=[_details(store.base, row, packs) for row in rows],
                    protected=_foreign(store.base, {row["name"].casefold() for row in rows}, packs))
    prior = _saved(store, state["id"], storage, packs)
    undo = state["summary"].get("voiceUndo")
    earlier = None
    if undo and state["destination"].get("voices") is True:
        saved = prior if undo == state["id"] else _saved(store, undo, storage, packs)
        check(saved is not None, "voice_backup")
        earlier = [row["name"] for row in voice_library._records(saved)]
    return dict(previous=prior, previousVoices=earlier)


def inspect(folder, expected, *, history=False):
    import game
    import packs
    import storage
    from _ae_profiles import PROFILES

    with controller._locked(folder, game, PROFILES) as (runner, profile, token):
        store = storage.Store(runner.root)
        state, _ = controller._preview(store, storage, runner, profile, token)
        check(state["status"] == "installed" and state["confirmation"] == expected
              and (history or not reason(state)), "voice_state")
        result = snapshot(store, state, storage, packs, history=history)
        controller.check_game(runner.root)
        check(controller._preview(store, storage, runner, profile, token)[0]["confirmation"] == expected,
              "voice_state")
        return result


def change(folder, expected, *, progress, **operation):
    """Nunca aproveitar uma nova confirmação se o destino mudou entre as duas leituras."""
    state = voice_library.execute(folder, confirmation=expected, progress=progress, **operation)
    local = controller.execute("inspect", folder, local=True)
    check(state["confirmation"] == local["confirmation"] and state["destination"] == local["destination"],
          "voice_state")
    return local
