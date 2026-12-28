# SPDX-License-Identifier: GPL-3.0-only
"""Fontes de voz explícitas. Sem busca de arquivos vizinhos, reprodução ou ferramentas externas."""
from dataclasses import dataclass
import hashlib
import os
from pathlib import Path
import re
import stat

from tools.ae_catalog.catalog import encoded
from tools.ae_catalog.clips import check, parse_json, plain, read_bytes
from tools.ae_convert import _path
from tools.ae_scratch import ScratchDirectory
from . import voice_audio


CATEGORIES = frozenset(
    [f"{kind}/{sex}" for kind in ("moan", "moan_muffled", "moan_intense", "climax")
     for sex in ("female", "male")] + ["kiss", "laugh"])
WAV = Path("sounds/voices")
CREDITS = Path("pack-credits/AE-Voices")
_HEX = re.compile("[0-9a-f]{64}")
_NAME = re.compile(r"[A-Za-z0-9_-]{1,48}")
_MAX_ITEMS, _MAX_BYTES = 128, 32 << 20
_UNSUPPORTED = {".xwm": "voice_xwm", ".fuz": "voice_fuz", ".mp3": "voice_mp3",
                ".ogg": "voice_ogg", ".flac": "voice_flac", ".zip": "voice_zip",
                ".ba2": "voice_ba2", ".7z": "voice_7z"}
_DIAGNOSES = {
    "voice_container": "A extensão diverge do cabeçalho WAV ou BSA.",
    "voice_header": "Cabeçalho RIFF WAVE ausente, truncado ou com tamanho divergente.",
    "voice_layout": "Blocos ou amostras do WAV estão incompletos ou desalinhados.",
    "voice_channels": "O WAV precisa ter um ou dois canais.",
    "voice_rate": "A taxa aceita vai de 8.000 a 48.000 Hz.",
    "voice_duration": "Selecione um trecho com áudio de até 10,24 segundos.",
    "voice_sample": "O WAV contém amostras inválidas.",
    "voice_format": "Use WAV PCM de 8, 16, 24 ou 32 bits, ou float de 32 bits.",
    "voice_limit": "Confira os limites de entrada, quantidade de trechos e tamanho do pacote.",
    "voice_bsa_version": "O leitor aceita BSA de PC nas versões 104 e 105.",
    "voice_bsa_flags": "Este BSA requer nomes completos e opções compatíveis com a edição de PC.",
    "voice_bsa_limit": "O arquivo BSA ou a seleção descompactada excede os limites locais.",
    "voice_bsa_format": "Selecione somente os WAVs indicados no índice do BSA.",
    "voice_bsa_selection": "Selecione cada nome exato do BSA uma única vez.",
    "voice_bsa_lz4": "O bloco LZ4 do BSA está corrompido ou exige opções não suportadas.",
    "voice_bsa_zlib": "O trecho zlib do BSA está incompleto ou tem tamanho divergente.",
    "voice_bsa_duplicate": "Há nomes repetidos ou em conflito no índice do BSA.",
    "voice_bsa_path": "O BSA contém um caminho inválido ou um nome incompatível com UTF-8.",
    "voice_bsa_overlap": "Duas entradas do BSA ocupam a mesma região de dados.",
    "voice_bsa_index": "O índice do BSA não corresponde aos limites do arquivo.",
    "voice_bsa_header": "Cabeçalho BSA ausente ou truncado.",
    "source_changed": "A fonte mudou após a seleção. Confira os trechos de novo.",
    "voice_owner": "Somente um pacote registrado neste destino pode ser retirado.",
    "voice_collision": "Já existe um pacote com esse nome. A cópia existente foi preservada.",
    "voice_profile": "Este destino não tem suporte de voz confirmado.",
}


def diagnostic(code):
    """Explicação local sem incluir nomes de arquivo, caminhos ou dados dos trechos."""
    for suffix, error in _UNSUPPORTED.items():
        if code == error:
            return f"Formato {suffix[1:].upper()} sem leitor local. Selecione um WAV compatível."
    return _DIAGNOSES.get(code, "Não foi possível validar a seleção de vozes.")


@dataclass(frozen=True)
class Selection:
    path: Path
    sha256: str
    category: str
    member: str = ""


@dataclass(frozen=True)
class Clip:
    category: str
    source: str
    member: str
    pcm: bytes

    @property
    def digest(self):
        return hashlib.sha256(self.pcm).hexdigest()

    @property
    def rel(self):
        return self.category + "/" + self.digest + ".wav"


@dataclass(frozen=True)
class Package:
    name: str
    credit: str
    clips: tuple

    def metadata(self):
        _name(self.name)
        check(isinstance(self.credit, str) and self.credit.strip() and len(self.credit) <= 2048
              and all(ch.isprintable() or ch == "\n" for ch in self.credit), "voice_credit")
        check(type(self.clips) is tuple and 0 < len(self.clips) <= _MAX_ITEMS, "voice_limit")
        rows, total = {}, 0
        for clip in self.clips:
            check(isinstance(clip, Clip) and clip.category in CATEGORIES, "voice_category")
            check(_HEX.fullmatch(clip.source) and (clip.member == "" or _HEX.fullmatch(clip.member)),
                  "voice_origin")
            total += len(clip.pcm)
            check(total <= _MAX_BYTES, "voice_limit")
            check(voice_audio.normalize(clip.pcm) == clip.pcm, "voice_pcm")
            check(clip.rel not in rows, "voice_duplicate")
            rows[clip.rel] = dict(source=clip.source, member=clip.member)
        return dict(schema=1, owner="AE-Voices", name=self.name, credit=self.credit, files=rows)

    def record(self):
        return dict(name=self.name, id=hashlib.sha256(encoded(self.metadata())).hexdigest())


def _name(value):
    check(isinstance(value, str) and _NAME.fullmatch(value)
          and value.lower() not in ("random", "default")
          and not re.fullmatch("con|prn|aux|nul|com[0-9]|lpt[0-9]", value, re.I), "voice_name")


def _local(path):
    path = Path(path)
    check(path.is_absolute() and not path.drive.startswith("\\\\"), "unsafe_path")
    if os.name == "nt":
        import ctypes
        check(ctypes.windll.kernel32.GetDriveTypeW(path.anchor) in (2, 3, 6), "unsafe_path")
    return path


def _source(path):
    path = _path(_local(path))
    ext = path.suffix.lower()
    check(ext in (".wav", ".bsa"), _UNSUPPORTED.get(ext, "voice_format"))
    info = plain(path)
    check(stat.S_ISREG(info.st_mode) and info.st_nlink == 1, "unsafe_path")
    limit = voice_audio.MAX_BYTES if ext == ".wav" else 64 << 20
    check(info.st_size <= limit, "voice_limit" if ext == ".wav" else "voice_bsa_limit")
    raw = read_bytes(path, limit)
    now = plain(path)
    check(os.path.samestat(info, now) and now.st_mtime_ns == info.st_mtime_ns
          and now.st_nlink == 1 and info.st_size == len(raw), "source_changed")
    check((ext == ".bsa" and raw.startswith(b"BSA\0")) or
          (ext == ".wav" and raw[:4] == b"RIFF" and raw[8:12] == b"WAVE"), "voice_container")
    return ext, hashlib.sha256(raw).hexdigest(), raw


def inspect_source(path):
    """Para BSA só enumerar o índice. A extração requer nomes marcados individualmente."""
    ext, digest, raw = _source(path)
    if ext == ".bsa":
        from .voice_bsa import members
        entries = members(raw)
        return dict(format="bsa", sha256=digest, members=[
            dict(name=name, code="ready" if name.lower().endswith(".wav") else
                 _UNSUPPORTED.get(Path(name).suffix.lower(), "voice_format")) for name in entries])
    pcm = voice_audio.normalize(raw)
    channels = int.from_bytes(pcm[22:24], "little")
    rate = int.from_bytes(pcm[24:28], "little")
    return dict(format="wav", sha256=digest, channels=channels, rate=rate,
                frames=(len(pcm) - 44) // (2 * channels))


def prepare(name, selection, credit, *, authorized):
    """Um pacote, uma confirmação. Os caminhos de origem não entram no recibo."""
    check(authorized is True, "voice_permission")
    _name(name)
    check(isinstance(selection, (list, tuple)) and 0 < len(selection) <= _MAX_ITEMS, "voice_selection")
    sources = {}
    for row in selection:
        check(isinstance(row, Selection) and row.category in CATEGORIES and isinstance(row.member, str),
              "voice_category")
        group = sources.setdefault(Path(row.path), {})
        check(row.member not in group, "voice_duplicate")
        group[row.member] = row

    clips, size, inputs = [], 0, 0
    for path, group in sources.items():
        ext, digest, raw = _source(path)
        inputs += len(raw)
        check(inputs <= 128 << 20, "voice_limit")
        check(all(item.sha256 == digest for item in group.values()), "source_changed")
        if ext == ".bsa":
            from .voice_bsa import extract
            chunks = extract(raw, tuple(group))
        else:
            check(list(group) == [""], "voice_selection")
            chunks = {"": raw}
        for member, item in group.items():
            pcm = voice_audio.normalize(chunks[member])
            size += len(pcm)
            check(size <= _MAX_BYTES, "voice_limit")
            member_id = hashlib.sha256(member.encode()).hexdigest() if member else ""
            clips.append(Clip(item.category, digest, member_id, pcm))
    result = Package(name, credit, tuple(clips))
    result.metadata()
    return result


def _files(root):
    """Percurso exato apenas das duas subpastas de um pacote já registrado."""
    pending = [(root, 0)]
    result, dirs = set(), set()
    while pending:
        path, level = pending.pop()
        check(level <= 2 and stat.S_ISDIR(plain(path).st_mode), "voice_layout")
        for child in path.iterdir():
            info = plain(child)
            key = child.relative_to(root).as_posix()
            if stat.S_ISDIR(info.st_mode):
                dirs.add(key)
                pending.append((child, level + 1))
            else:
                check(stat.S_ISREG(info.st_mode) and info.st_nlink == 1, "unsafe_path")
                result.add(key)
            check(len(result) <= _MAX_ITEMS and len(dirs) <= 16, "voice_limit")
    return result, dirs


def read(root, record):
    """Confere os dados com o ID do recibo do proprietário, inclusive arquivos inesperados."""
    check(isinstance(record, dict) and set(record) == {"id", "name"}, "voice_record")
    name = record["name"]
    _name(name)
    audio, meta = (_path(Path(root) / part / name) for part in (WAV, CREDITS))
    check(_files(meta) == ({"receipt.txt"}, set()), "voice_record")
    raw = read_bytes(meta / "receipt.txt", 64 << 10)
    check(hashlib.sha256(raw).hexdigest() == record["id"], "voice_record")
    info = parse_json(raw)
    check(isinstance(info, dict) and isinstance(info.get("files"), dict)
          and isinstance(info.get("credit"), str), "voice_record")
    keys, dirs = _files(audio)
    check(keys == info["files"].keys() and dirs == {p.as_posix() for f in keys
          for p in Path(f).parents if p != Path(".")}, "voice_record")
    clips, size = [], 0
    for rel in sorted(keys):
        entry = info["files"][rel]
        category, _, leaf = rel.rpartition("/")
        check(category in CATEGORIES and re.fullmatch(r"[0-9a-f]{64}\.wav", leaf)
              and isinstance(entry, dict) and all(isinstance(entry.get(k), str)
                                                  for k in ("source", "member")), "voice_record")
        pcm = read_bytes(audio / rel, voice_audio.MAX_BYTES)
        size += len(pcm)
        check(size <= _MAX_BYTES, "voice_limit")
        clips.append(Clip(category, entry["source"], entry["member"], pcm))
    result = Package(name, info["credit"], tuple(clips))
    check(encoded(result.metadata()) == raw, "voice_record")
    return result


def _write_stage(root, package):
    """Somente dentro de uma montagem inédita. Nunca substituir pastas de terceiros."""
    receipt = encoded(package.metadata())
    audio, meta = (Path(root) / part / package.name for part in (WAV, CREDITS))
    for folder in (audio, meta):
        for parent in (folder.parent.parent, folder.parent):
            parent.mkdir(exist_ok=True)
            check(stat.S_ISDIR(plain(parent).st_mode), "unsafe_path")
        check(not any(p.name.casefold() == package.name.casefold() for p in folder.parent.iterdir()),
              "voice_collision")
        folder.mkdir()
    for clip in package.clips:
        path = audio / clip.rel
        path.parent.mkdir(parents=True, exist_ok=True)
        with path.open("xb") as handle:
            handle.write(clip.pcm)
    with (meta / "receipt.txt").open("xb") as handle:
        handle.write(receipt)
    record = package.record()
    read(root, record)
    return record


def save_offline(package, output, *, packs):
    """Saída explícita em pasta nova, com as mesmas proteções do conversor offline."""
    from .offline import _protected
    target = _path(_local(output), new=True)
    check(not any(_protected(parent, packs) for parent in target.parents), "protected_output")
    with ScratchDirectory(dir=target.parent, prefix=".ae-voices-") as work:
        stage = Path(work) / "selection"
        stage.mkdir()
        record = _write_stage(stage, package)
        (stage / "voice.json").write_bytes(encoded(record))
        check(not any(_protected(parent, packs) for parent in target.parents), "protected_output")
        stage.rename(_path(target, new=True))
    return record


def load_offline(root):
    """Uma seleção externa não adquire propriedade sobre nenhuma pasta do destino."""
    root = _path(_local(root))
    marker = root / "voice.json"
    check(plain(marker).st_nlink == 1, "unsafe_path")
    return read(root, parse_json(read_bytes(marker, 4096)))
