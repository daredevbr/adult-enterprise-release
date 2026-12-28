# SPDX-License-Identifier: GPL-3.0-only
# Adaptado de charleskleinman/OStimGTA baf15f5f, tools/bsa_extract.py. Ver LICENSE.
# Adult Enterprise, 27/12/2026. Índice estrito em memória, seleção nominal e limites por trecho.
"""Listagem e extração seletiva de WAV em BSA Skyrim PC 104 e 105."""
from __future__ import annotations

import re
import struct
import unicodedata
import zlib

from tools.ae_catalog.clips import Problem, check
from .voice_audio import MAX_BYTES as MAX_WAV


MAX_ARCHIVE = 64 << 20
MAX_TOTAL = 32 << 20
_MAX_FILES = 65536
_MAX_NAMES = 8 << 20
_RESERVED = re.compile(r"(?:CON|PRN|AUX|NUL|CONIN\$|CONOUT\$|(?:COM|LPT)[0-9¹²³])", re.I)
_INDEX = "voice_bsa_index"
_PATH = "voice_bsa_path"
_LIMIT = "voice_bsa_limit"
_DUP = "voice_bsa_duplicate"
_LZ4 = "voice_bsa_lz4"


def _name(raw, *, leaf=False):
    try:
        value = raw.decode("utf8").replace("\\", "/")
    except UnicodeDecodeError:
        raise Problem(_PATH) from None
    check(value.isprintable() and unicodedata.normalize("NFC", value) == value, _PATH)
    parts = value.split("/")
    check(len(parts) <= (1 if leaf else 32), _PATH)
    for part in parts:
        check(part and part == part.strip() and not part.endswith(".")
              and not any(c in part for c in '<>:"|?*')
              and not _RESERVED.fullmatch(part.split(".", 1)[0].rstrip()), _PATH)
    return value


def _index(data):
    check(type(data) is bytes and len(data) >= 36 and data[:4] == b"BSA\0", "voice_bsa_header")
    check(len(data) <= MAX_ARCHIVE, _LIMIT)
    version, offset, flags, folders, count, dir_len, file_len, _ = struct.unpack_from("<8I", data, 4)
    check(version in (104, 105), "voice_bsa_version")
    check(offset == 36, _INDEX)
    # Nomes obrigatórios. Recusar console, XMem e bits desconhecidos.
    check(flags & 3 == 3 and not flags & ~0x1BF, "voice_bsa_flags")
    check(0 < folders <= count <= _MAX_FILES and dir_len + file_len <= _MAX_NAMES, _LIMIT)
    folder = struct.Struct("<QIIQ" if version == 105 else "<QII")
    pos = offset + folders * folder.size
    names = pos + folders + dir_len + 16 * count
    payload = names + file_len
    check(payload <= len(data), _INDEX)

    spans, paths, directories, parents = [], {}, set(), set()
    cursor = names
    path_bytes = 0
    for i in range(folders):
        record = folder.unpack_from(data, offset + i * folder.size)
        n = record[1]
        check(version == 104 or record[2] == 0, _INDEX)
        # O deslocamento de pasta inclui o tamanho da tabela de nomes dos arquivos.
        # https://fileformats.org/data/archive/bsa/#folder-records-and-file-record-blocks
        check(record[-1] == pos + file_len and 0 < n <= count - len(paths) and pos < names, _INDEX)
        length = data[pos]
        pos += 1
        end = pos + length
        check(length and end + 16 * n <= names and data[end - 1] == 0, _INDEX)
        directory = _name(data[pos:end - 1]) if length > 1 else ""
        pos = end
        folded = directory.casefold()
        check(folded not in directories, _DUP)
        directories.add(folded)
        while folded:
            parents.add(folded)
            folded = folded.rpartition("/")[0]
        for _ in range(n):
            _, size, start = struct.unpack_from("<QII", data, pos)
            pos += 16
            check(not size & 0x80000000, "voice_bsa_flags")
            compressed = bool(flags & 4) ^ bool(size & 0x40000000)
            stop = start + (size & 0x3FFFFFFF)
            check(payload <= start <= stop <= len(data), _INDEX)
            if stop != start:
                spans.append((start, stop))
            end = data.find(b"\0", cursor, min(cursor + 256, payload))
            check(end > cursor, _INDEX)
            path_bytes += length + end - cursor
            check(path_bytes <= _MAX_NAMES, _LIMIT)
            file = _name(data[cursor:end], leaf=True)
            cursor = end + 1
            key = directory + "/" + file if directory else file
            folded_key = key.casefold()
            check(folded_key not in paths, _DUP)
            if flags & 0x100:
                check(start < stop, _INDEX)
                embedded_end = start + 1 + data[start]
                check(embedded_end <= stop, _INDEX)
                embedded = data[start + 1:embedded_end].removesuffix(b"\0")
                check(_name(embedded).casefold() == folded_key, _PATH)
                start = embedded_end
            if compressed:
                check(start + 4 < stop, _INDEX)
                expected, = struct.unpack_from("<I", data, start)
                start += 4
            else:
                expected = stop - start
            paths[folded_key] = (key, start, stop, compressed, expected)
    check(pos == names and cursor == payload and len(paths) == count, _INDEX)
    check(parents.isdisjoint(paths), _DUP)
    spans.sort()
    check(all(spans[i - 1][1] <= spans[i][0] for i in range(1, len(spans))), "voice_bsa_overlap")
    return version, paths


def _inflate(raw, expected):
    stream = zlib.decompressobj()
    try:
        result = stream.decompress(raw, expected + 1)
    except zlib.error:
        raise Problem("voice_bsa_zlib") from None
    check(len(result) == expected and stream.eof and not stream.unused_data
          and not stream.unconsumed_tail, "voice_bsa_zlib")
    return result


def _xxh32(raw):
    """Soma de integridade XXH32 do LZ4, semente zero. Não autentica a origem."""
    # Especificação de Yann Collet, https://github.com/Cyan4973/xxHash/blob/dev/doc/xxhash_spec.md
    p1, p2, p3, p4, p5 = 0x9E3779B1, 0x85EBCA77, 0xC2B2AE3D, 0x27D4EB2F, 0x165667B1
    mask = 0xFFFFFFFF

    def rotate(value, n):
        value &= mask
        return ((value << n) | (value >> (32 - n))) & mask

    pos = 0
    value = p5
    if len(raw) >= 16:
        acc = [p1 + p2, p2, 0, -p1]
        while pos + 16 <= len(raw):
            for i, word in enumerate(struct.unpack_from("<4I", raw, pos)):
                acc[i] = rotate(acc[i] + word * p2, 13) * p1
            pos += 16
        value = sum(rotate(x, n) for x, n in zip(acc, (1, 7, 12, 18)))
    value += len(raw)
    while pos + 4 <= len(raw):
        word, = struct.unpack_from("<I", raw, pos)
        value = rotate(value + word * p3, 17) * p4
        pos += 4
    for byte in raw[pos:]:
        value = rotate(value + byte * p5, 11) * p1
    value &= mask
    value = ((value ^ (value >> 15)) * p2) & mask
    value = ((value ^ (value >> 13)) * p3) & mask
    return value ^ (value >> 16)


def _lz4_block(block, out, limit, independent):
    """Expansão limitada, inclusive para cópias que alcançam a própria saída."""
    pos = 0
    first = len(out) if independent else 0
    last_match = None

    def length(n):
        nonlocal pos
        if n == 15:
            while True:
                check(pos < len(block), _LZ4)
                extra = block[pos]
                pos += 1
                n += extra
                check(n <= limit - len(out), _LZ4)
                if extra != 255:
                    break
        return n

    while pos < len(block):
        token = block[pos]
        pos += 1
        literal = length(token >> 4)
        check(pos + literal <= len(block) and len(out) + literal <= limit, _LZ4)
        out.extend(block[pos:pos + literal])
        pos += literal
        if pos == len(block):
            check(last_match is None or (literal >= 5 and len(out) - last_match >= 12), _LZ4)
            return
        check(pos + 2 <= len(block), _LZ4)
        offset, = struct.unpack_from("<H", block, pos)
        pos += 2
        last_match = len(out)
        count = 4 + length(token & 15)
        check(0 < offset <= last_match - first and last_match + count <= limit, _LZ4)
        start = last_match - offset
        pattern = out[start:start + count]
        out.extend((pattern * ((count + offset - 1) // offset))[:count])
    raise Problem(_LZ4)


def _lz4(raw, expected):
    # Um único quadro, sem dicionário externo. Formatos Frame e Block de Yann Collet.
    # https://github.com/lz4/lz4/tree/dev/doc
    check(len(raw) >= 7 and raw[:4] == b"\x04\x22\x4d\x18", _LZ4)
    flags, descriptor = raw[4], raw[5]
    check(flags & 0xC3 == 0x40 and descriptor in (0x40, 0x50, 0x60, 0x70), _LZ4)
    max_block = 1 << (8 + 2 * (descriptor >> 4))
    pos = 6
    if flags & 8:
        check(len(raw) >= 15 and struct.unpack_from("<Q", raw, pos)[0] == expected, _LZ4)
        pos += 8
    check(raw[pos] == (_xxh32(raw[4:pos]) >> 8) & 255, _LZ4)
    pos += 1
    out = bytearray()
    blocks = 0
    while True:
        check(pos + 4 <= len(raw), _LZ4)
        size, = struct.unpack_from("<I", raw, pos)
        pos += 4
        if size == 0:
            break
        blocks += 1
        check(blocks <= 1024, _LIMIT)
        length = size & 0x7FFFFFFF
        check(0 < length <= max_block and pos + length <= len(raw), _LZ4)
        block = raw[pos:pos + length]
        pos += length
        if flags & 0x10:
            check(pos + 4 <= len(raw) and struct.unpack_from("<I", raw, pos)[0] == _xxh32(block), _LZ4)
            pos += 4
        if size & 0x80000000:
            check(len(out) + length <= expected, _LZ4)
            out.extend(block)
        else:
            _lz4_block(block, out, min(len(out) + max_block, expected), bool(flags & 0x20))
    check(len(out) == expected, _LZ4)
    if flags & 4:
        check(pos + 4 <= len(raw) and struct.unpack_from("<I", raw, pos)[0] == _xxh32(out), _LZ4)
        pos += 4
    check(pos == len(raw), _LZ4)
    return bytes(out)


def members(data: bytes) -> tuple[str, ...]:
    """Lista todas as entradas na ordem original, sem descompactar os conteúdos."""
    _, paths = _index(data)
    return tuple(item[0] for item in paths.values())


def extract(data: bytes, names: tuple[str, ...]) -> dict[str, bytes]:
    """Devolve os WAV originais da seleção exata. A conversão cabe a voice_audio.normalize."""
    version, paths = _index(data)
    check(type(names) is tuple and 0 < len(names) <= len(paths), "voice_bsa_selection")
    chosen = {}
    total = 0
    for name in names:
        check(type(name) is str and 0 < len(name) <= 512, "voice_bsa_selection")
        item = paths.get(name.casefold())
        check(item and item[0] == name and name not in chosen, "voice_bsa_selection")
        check(name.lower().endswith(".wav") and len(name.rsplit("/", 1)[-1]) > 4, "voice_bsa_format")
        _, start, stop, compressed, expected = item
        total += expected
        check(0 < expected <= MAX_WAV and total <= MAX_TOTAL, _LIMIT)
        chosen[name] = (start, stop, compressed, expected)
    decode = _inflate if version == 104 else _lz4
    view = memoryview(data)
    return {key: decode(view[a:b], size) if compressed else data[a:b]
            for key, (a, b, compressed, size) in chosen.items()}
