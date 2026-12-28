# SPDX-License-Identifier: GPL-3.0-only
"""Destinos privados do gerenciador. Dependências do gestor são as da derivação local."""
from contextlib import contextmanager, ExitStack
from contextvars import ContextVar
import hashlib
import json
from pathlib import Path
import re

from . import adoption, host_limpa, offline, runners


_TARGET = ContextVar("ae_library_target")
_VOLTA = ContextVar("volta060", default=False)
_MIXED = "O host, o ASI e o manifesto precisam pertencer à mesma edição compatível."
_CHANGED = "O destino ou a biblioteca mudou. Confira a instalação novamente."
_MANUAL = ("Biblioteca manual. Verifique o conteúdo e adote com uma cópia de segurança. A base "
           "permanecerá agrupada e apenas os complementos posteriores poderão ser retirados.")


def _digest(value):
    return hashlib.sha256(json.dumps(value, sort_keys=True, separators=(",", ":")).encode()).hexdigest()


def _vodka_setup(runner, game, pair):
    """O instalador VODKA 0.5.0 usa o registro de esquema 1, sem campo plugins."""
    root = runner.root
    for name in ("vise.ini", "profiles/1.0.2.1.json"):
        path = root / name
        game.require(game.exists(path) and 0 < game.checked(path, False).st_size <= 16 << 20,
                     "Complete a instalação do VISE 0.9.8 do VODKA.")
    game.require(root == runner.installation and runner.plugins == root / "mods"
                 and not game.paired(root), "Confira a pasta original do VODKA.")
    for folder in ("WorkIssues.backup", "TMHT.backup", "AdultEnterprise.backup"):
        history = root / folder
        if game.exists(history):
            game.checked(history)
            game.require(not game.exists(history / "pending.json"), "Conclua a operação de instalação pendente.")
    journal = root / "AdultEnterprise.backup/active.json"
    if not game.exists(journal):
        return
    state = game.loads(game.config_text(journal, 65536), True)
    old = "OStimGTA.asi"
    message = "Confira a instalação com o gerenciador VODKA de origem."
    game.require(isinstance(state, dict) and len(state) == 4 and state.get("schema") == 1
                 and isinstance(state.get("id"), str) and re.fullmatch("[a-f0-9]{32}", state["id"])
                 and state.get("phase") == "active" and isinstance(state.get("sha256"), dict), message)
    pins = state["sha256"]
    game.require(set(pins) == {*pair, old} and all(pins[k] == v for k, v in pair.items())
                 and (pins[old] is None or isinstance(pins[old], str)
                      and re.fullmatch("[a-f0-9]{64}", pins[old])), message)


def _profile(runner, game, profiles, peer):
    def checksum(folder, name):
        path = folder / name
        game.require(game.exists(path) and 0 < game.checked(path, False).st_size <= 16 << 20, _MIXED)
        return game.file_hash(path)

    pair = {name: checksum(runner.plugins, name) for name in game.AE}
    options = [profile for profile in profiles if profile["pair"] == pair and
               host_limpa.eligible(profile, runner)]
    game.require(len(options) == 1, _MIXED)
    profile = options[0]
    if not host_limpa.flexible(profile, runner):
        game.require(all(checksum(runner.root, name) == digest for name, digest in profile["host"].items()), _MIXED)
    if profile["legacy"]:
        _vodka_setup(runner, game, pair)
    else:
        game.check_setup(runner.root, runner.plugins, version=profile["ae"], modules=pair, separate=peer is not None)
    game.check_locations(runner.root, runner.plugins, vodka=runner.family == "vodka",
                         separate_vodka=bool(peer and peer.family == "vodka" and peer.root == runner.root.parent))
    return profile


def _match(runner, game, profiles):
    if runner.peer:
        _profile(runner.peer, game, profiles, runner)
    profile = _profile(runner, game, profiles, runner.peer)
    base = runner.plugins / "AdultEnterprise"
    if game.exists(base):
        game.checked(base)
    # Mesma pasta relativa em outro volume ou outra instalação não autoriza retorno.
    token = _digest([game.directory_key(runner.root, runner.plugins), runner.family,
                     str(runner.root).casefold(), str(base).casefold(), profile,
                     [[p.name.casefold(), game.identity(p, False)] for p in runner.binaries]])
    return host_limpa.observed(profile, runner, game), token


@contextmanager
def _locked(selected, game, profiles):
    first = runners.resolve(selected, game)
    roots = (Path(selected), first.selected, first.installation, first.root)
    if first.peer:
        roots += (first.peer.root,)
    keys = sorted({hashlib.sha256(str(p).upper().encode("utf-8")).hexdigest() for p in roots})
    with ExitStack() as locks:
        for prefix in ("WorkIssues-", "TMHT-", "AdultEnterprise.Setup."):
            for key in keys:
                locks.enter_context(game.mutex("Local\\" + prefix + (key if prefix.endswith(".") else key.upper())))
        runner = runners.resolve(selected, game)
        game.require(runner == first, _CHANGED)
        profile, token = _match(runner, game, profiles)
        mark = _TARGET.set((runner, game, profiles, token, profile["host"]))
        current = _VOLTA.set(profile["revision"] in ("volta060", "sala060", "retomada060", "saida060", "pausa060", "folego060"))
        try:
            yield runner, profile, token
        finally:
            _VOLTA.reset(current)
            _TARGET.reset(mark)


def stopped():
    runner, game, _, _, _ = _TARGET.get()
    game.stopped(extra={p.name.casefold() for p in runner.binaries})


def binding():
    return _TARGET.get()[3]


def check_game(root):
    """Chamado por Store antes de abrir, antes de mover e durante o retorno."""
    runner, game, profiles, expected, host = _TARGET.get()
    game.require(runner.root == root and runners.resolve(runner.selected, game) == runner, _CHANGED)
    current, token = _match(runner, game, profiles)
    game.require(token == expected and current["host"] == host, _CHANGED)
    return runner.plugins / "AdultEnterprise"


def check_history(data, location):
    runner, game, _, token, _ = _TARGET.get()
    # Aceitar o formato de origem só na sua própria edição. Nunca usar um caminho do recibo.
    game.require(data.get("location") == location or
                 ("location" not in data and runner.family == "vodka" and runner.plugins == runner.root / "mods"), _CHANGED)
    if _VOLTA.get():
        game.require("binding" in data, _CHANGED)
    if "binding" in data:
        game.require(data["binding"] == token, _CHANGED)


def _preview(store, storage, runner, profile, token, local=False):
    info = store.status()
    status = info["status"]
    if status == "unmanaged":
        revision = adoption.fingerprint(store, storage)
    elif status == "interrupted":
        revision = storage.file_hash(store.pending)
    elif status == "installed":
        revision = storage.file_hash(store.base / storage.RECEIPT)
    else:
        revision = ""
    info["destination"] = dict(family=runner.family, runtime=runner.root.name, ae=profile["ae"],
                               revision=profile["revision"], vise=profile["vise"], pair=profile["pair"],
                               library=store.location, history=store.home.name)
    info["destination"]["voices"] = profile.get("voices") is True
    confirmation = [token, status, revision]
    if host_limpa.flexible(profile, runner):
        confirmation.append(profile["host"])
        if status == "installed":
            import packs
            operation = adoption._operation(store, info["id"], storage, packs)
            packs.require(operation["new"][storage.RECEIPT] == revision, _CHANGED)
        elif status == "interrupted":
            check_history(storage.read_json(store.pending), store.location)
    info["confirmation"] = _digest(confirmation)
    if local:
        info["paths"] = dict(library=str(store.base), history=str(store.home), root=str(runner.root))
        # O rótulo de apresentação nunca integra o recibo nem substitui um ID completo.
        for index, item in enumerate(info.get("packs", [])):
            kind = "Local" if item.get("adopted") else "OStim"
            if index:
                from .mixed import external
                import packs
                try:
                    cached = store.sources / item["id"]
                    packs.checked(cached)
                    source = external(cached, packs)
                    if source:
                        kind = {"ww": "WickedWhims", "vam": "VaM", "slal": "SLAL",
                                "prepared": "Convertido"}[source[0]]
                except (OSError, packs.Problem):
                    kind = "Rever fonte"
            item["format"] = kind
    if status == "unmanaged":
        info["notice"] = _MANUAL
    if info.get("packs") and info["packs"][0].get("adopted"):
        info["protectedBase"] = True
    return info, revision


def execute(action, folder, *, confirmation=None, progress=lambda *args: None, output=None, local=False, **options):
    """O chamador apresenta inspect e confirma esse destino antes de qualquer troca."""
    import packs
    if action in ("analyze", "prepare"):
        if action == "prepare":
            packs.require(output, "Selecione uma pasta nova para o resultado offline.")
            report = offline.prepare(folder, output, packs, progress)
        else:
            report = offline.inspect_source(folder, packs)
        return {k: v for k, v in report.items() if k not in ("source", "output")}

    import game
    import storage
    import library
    from _ae_profiles import PROFILES

    packs.require(action in ("inspect", "verify", "apply", "adopt", "recover", "restore"),
                  "Operação desconhecida.")
    with _locked(folder, game, PROFILES) as (runner, profile, token):
        store = storage.Store(runner.root)
        state, revision = _preview(store, storage, runner, profile, token, local)
        if action == "verify":
            if local:
                packs.require(confirmation == state["confirmation"], _CHANGED)
            return library.verify(store, progress)
        if action == "inspect":
            return state
        packs.require(confirmation == state["confirmation"], _CHANGED)
        if action == "adopt":
            packs.require(state["status"] == "unmanaged", "A adoção requer uma biblioteca manual.")
            adoption.adopt(store, storage=storage, game=game, packs=packs, progress=progress, expected=revision)
        elif action in ("recover", "restore"):
            packs.require(state.get("restore") and (state["status"] == "interrupted") == (action == "recover"),
                          "Confira se há uma operação pendente ou uma versão anterior.")
            store.restore(recovery=action == "recover")
        else:
            packs.require(state["status"] in ("installed", "empty") and not state.get("notice")
                          and not options.get("replace"), _MANUAL)
            if state.get("protectedBase"):
                packs.require(not options.get("base"), "A base adotada é protegida. Use complementos ou restaure.")
                packs.require(len(state["packs"]) > 1 or options.get("add"),
                              "A base adotada já está preservada. Adicione um complemento ou use Verificar.")
            if profile.get("voices") is True and state["status"] == "installed":
                operation = adoption._operation(store, state["id"], storage, packs)
                packs.require(operation["new"][storage.RECEIPT] == storage.stamp(store.base / storage.RECEIPT), _CHANGED)
            library.apply(store, progress=progress, expected=state.get("id", ""), **options)
        return _preview(store, storage, runner, profile, token, local)[0]
