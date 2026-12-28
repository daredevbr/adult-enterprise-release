# SPDX-License-Identifier: GPL-3.0-only
"""Descoberta local do destino do ASI. A edição, os hashes e as travas cabem ao gestor."""
import ctypes
from dataclasses import dataclass, replace
from itertools import islice
import os
from pathlib import Path
import re
import stat

from . import host_limpa


@dataclass(frozen=True)
class Runner:
    root: Path
    plugins: Path
    installation: Path
    family: str
    binaries: tuple
    selected: Path
    peer: "Runner | None" = None


_PROVIDER = "AdultEnterprise.asi"
_SELECTION = ("Escolha a instalação, o EXE ou AdultEnterprise.asi. Para um runner com outro nome, "
              "selecione diretamente o executável (.exe).")
_AMBIGUOUS = "Há duas instalações na raiz e em bin. Selecione diretamente o EXE ou o ASI da instalação desejada."
_SHARED = "Os destinos se sobrepõem ou há duas famílias no mesmo diretório. Confira o carregador e os ASIs."
_EXTRA_HELPER = re.compile(r"unins\d*|redist|bootstrap|manager|patcher|reporter|repair", re.I)


def _selection(selection, game):
    game.require(isinstance(selection, (str, Path)), _SELECTION)
    path = Path(selection)
    # Antes de qualquer acesso ao caminho, recusar UNC, dispositivos, ADS e unidades de rede.
    game.require(path.is_absolute() and re.fullmatch("[A-Za-z]:", path.drive)
                 and len(path.parts) > 1 and ".." not in path.parts
                 and all(not part.endswith((".", " ")) and ":" not in part and "\0" not in part
                         and not (os.path.isreserved(part) if hasattr(os.path, "isreserved")
                                  else Path(part).is_reserved()) for part in path.parts[1:]), _SELECTION)
    game.require(ctypes.windll.kernel32.GetDriveTypeW(path.anchor) == 3, _SELECTION)
    game.checked(path.parent)
    if stat.S_ISDIR(path.lstat().st_mode):
        return game.canonical(path), False
    game.checked(path, False)
    selected = path.resolve(strict=True)
    game.checked(selected, False)
    game.require(selected.suffix.lower() == ".exe" or selected.name.lower() == _PROVIDER.lower(),
                 _SELECTION)
    return selected, True


def _exists(path):
    try:
        path.lstat()
        return True
    except FileNotFoundError:
        return False


def _outer(path):
    return path.parent if path.name.lower() == "bin" else path


def _installations(selected, is_file):
    # Uma seleção de plugin só permite sondar nomes fixos em até quatro ancestrais.
    # Não enumerar o conteúdo da biblioteca nem procurar instalações no perfil do usuário.
    start = selected.parent if is_file else selected
    if is_file and selected.suffix.lower() == ".exe":
        yield _outer(start)
        return
    library = not is_file and start.name.lower() == "adultenterprise"
    folder = start.parent if library else start
    if not (is_file or library or folder.name.lower() in ("plugins", "mods") or
            _exists(folder / _PROVIDER)):
        yield _outer(start)
        if _exists(start / "vise.ini") or _exists(start / "vodka.exe"):
            return
    for parent in islice(folder.parents, 4):
        if len(parent.parts) == 1:
            break
        if _exists(parent / "vise.ini") or _exists(parent / "vodka.exe"):
            yield _outer(parent)


def _binaries(folder, selected_exe, game):
    if not _exists(folder):
        return
    game.checked(folder)
    for path in folder.iterdir():
        if (path.suffix.lower() != ".exe" or game.HELPER.search(path.name)
                or _EXTRA_HELPER.search(path.name)):
            continue
        if path.name.lower() == "vodka.exe":
            yield "vodka", path
        elif game.RUNNER.fullmatch(path.name):
            yield "larp", path
        elif path == selected_exe:
            # Outro nome exige seleção explícita e a mesma validação posterior do host e do AE.
            yield "other", path


def _check_image(path, game):
    message = "Select a 64-bit Windows runtime executable."
    size = game.regular(path).st_size
    with path.open("rb") as stream:
        header = stream.read(64)
        offset = int.from_bytes(header[60:64], "little")
        game.require(header[:2] == b"MZ" and 64 <= offset <= size - 24, message)
        stream.seek(offset)
        pe = stream.read(26)
    game.require(len(pe) >= 24 and pe[:6] == b"PE\0\0\x64\x86"
                 and not int.from_bytes(pe[22:24], "little") & 0x2000, message)
    optional = int.from_bytes(pe[20:22], "little")
    if optional:
        game.require(2 <= optional <= size - offset - 24 and pe[24:26] == b"\x0b\x02", message)


def _resolve(selection, game):
    selected, is_file = _selection(selection, game)
    explicit = selected if is_file and selected.suffix.lower() == ".exe" else None
    found = {}
    for outer in dict.fromkeys(_installations(selected, is_file)):
        game.require(len(outer.parts) > 1, _SELECTION)
        for root in (outer, outer / "bin"):
            for family, binary in _binaries(root, explicit, game):
                found.setdefault((root, family), []).append(binary)
    game.require(found, _SELECTION)
    game.require(len({family for _, family in found}) == 1,
                 "Separe o LARP e o VODKA. Confira a raiz e a pasta bin.")
    game.require(all(family != "vodka" or root == _outer(root) for root, family in found),
                 "Escolha a instalação com vodka.exe na raiz.")
    roots = {k[0] for k in found}
    game.require(len(found) == len(roots) <= 2, _SHARED)
    if len(roots) > 1:
        game.require(is_file, _AMBIGUOUS)
        outer = min(roots, key=lambda p: len(p.parts))
        game.require(outer / "bin" in roots, _SHARED)
    choices = {}
    for (root, family), binaries in found.items():
        game.require(game.canonical(root) == root, _SELECTION)
        for path in binaries:
            _check_image(path, game)
        plugins = host_limpa.plugins(root, family, game)
        game.require(root in plugins.parents and game.canonical(plugins) == plugins, _SELECTION)
        installation = root if len(roots) > 1 else _outer(root)
        choices[root] = Runner(root, plugins, installation, family, tuple(sorted(binaries)), selected)
    if len(choices) > 1:
        # Nunca desempatar por ordem, data, nome do ASI ou pasta configurada pelo outro runtime.
        nested = outer / "bin"
        game.require(not choices[outer].plugins.is_relative_to(nested), _SHARED)
        matches = [r for r in choices.values() if selected in r.binaries or selected == r.plugins / _PROVIDER]
        game.require(len(matches) == 1, _SELECTION)
        runner = matches[0]
        return replace(runner, peer=choices[nested if runner.root == outer else outer])
    runner = next(iter(choices.values()))
    if is_file:
        game.require(selected in runner.binaries or selected == runner.plugins / _PROVIDER, _SELECTION)
    else:
        game.require(selected in (runner.installation, runner.root, runner.plugins,
                                  runner.plugins / "AdultEnterprise"), _SELECTION)
    return runner


def resolve(selection, game):
    """Repetir com a seleção original sob as travas antes de usar o destino descoberto."""
    try:
        return _resolve(selection, game)
    except OSError:
        game.require(False, "Confira a pasta do runner e do AE. Há um arquivo ausente ou inacessível.")
