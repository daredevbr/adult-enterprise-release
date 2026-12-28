# SPDX-License-Identifier: GPL-3.0-only
"""VISE local do Fôlego. Inspecionar bytes e configuração sem carregar DLLs."""
import hashlib
import re
import struct


REVISION = "folego060"
DLLS = ("xinput1_4.dll", "ViceHook.dll", "vise_core.dll")
PROFILE = "profiles/1.0.2.1.json"
DESCRIPTOR = "vise-bundle.json"
UNKNOWN = "sem versão informada"
RECOMMEND = "Recomendamos VISE 1.1.0 ou mais recente. Outras versões podem não funcionar."
_CHANGED = "O VISE mudou. Confira a instalação novamente."
_MISSING = "VISE ausente ou incompleto. Confira {} junto do executável do jogo. " + RECOMMEND


def plugins(root, family, game):
    """Só o par legado pode ocupar mods. Uma instalação parcial nunca autoriza outra rota."""
    if family == "vodka":
        mods = root / "mods"
        if game.exists(mods):
            game.checked(mods)
            if any(game.exists(mods / name) for name in game.AE):
                return mods
    game.require(game.exists(root / "vise.ini"), _MISSING.format("vise.ini"))
    return game.plugin_folder(root)


def flexible(profile, runner):
    return (profile["revision"] == REVISION and runner.family in ("larp", "vodka")
            and runner.plugins != runner.root / "mods")


def eligible(profile, runner):
    if runner.family == "vodka":
        return (profile["legacy"] and runner.plugins == runner.root / "mods") or flexible(profile, runner)
    return not profile["legacy"]


def _dll(stream, size):
    """PE32+ AMD64, imagem executável de DLL, com cabeçalho e tabela de seções no arquivo."""
    dos = stream.read(64)
    if len(dos) != 64 or dos[:2] != b"MZ":
        return False
    start = struct.unpack_from("<I", dos, 60)[0]
    if not 64 <= start <= size - 26:
        return False
    stream.seek(start)
    head = stream.read(26)
    if len(head) != 26 or head[:6] != b"PE\0\0\x64\x86":
        return False
    sections, optional, flags, magic = struct.unpack_from("<H12xHHH", head, 6)
    return (magic == 0x20b and flags & 0x2002 == 0x2002 and sections > 0 and optional >= 112
            and start + 24 + optional + sections * 40 <= size)


def _version(raw, game):
    # O descritor informa o rótulo. Nenhum nome de arquivo ou caminho dele dirige a leitura.
    try:
        obj = game.loads(raw.decode("utf-8-sig"), True)
    except (ValueError, RecursionError, game.Problem):
        return UNKNOWN
    value = obj.get("version") if isinstance(obj, dict) else None
    if isinstance(value, str) and re.fullmatch(r"[A-Za-z0-9][A-Za-z0-9._+-]{0,63}", value):
        return value
    return UNKNOWN


def observed(profile, runner, game):
    """Os seis campos só pertencem à confirmação transitória. Não mudam a origem dos recibos."""
    if not flexible(profile, runner):
        return profile
    stamps = {}
    version = UNKNOWN
    for name in (*DLLS, PROFILE, "vise.ini", DESCRIPTOR):
        path = runner.root / name
        if name == DESCRIPTOR and not game.exists(path):
            stamps[name] = None
            continue
        message = _MISSING.format(name)
        game.require(game.exists(path), message)
        before = game.checked(path, False)
        game.require(before.st_size > 0 or name == DESCRIPTOR, message)
        with path.open("rb") as stream:
            if name in DLLS:
                game.require(_dll(stream, before.st_size), message)
                stream.seek(0)
            if name == DESCRIPTOR and before.st_size <= 1 << 20:
                data = stream.read(before.st_size + 1)
                game.require(len(data) == before.st_size, _CHANGED)
                version = _version(data, game)
                stamps[name] = hashlib.sha256(data).hexdigest()
            else:
                stamps[name] = hashlib.file_digest(stream, "sha256").hexdigest()
        after = game.checked(path, False)
        game.require((before.st_dev, before.st_ino, before.st_size, before.st_mtime_ns)
                     == (after.st_dev, after.st_ino, after.st_size, after.st_mtime_ns), _CHANGED)
    return dict(profile, host=stamps, vise=version)
