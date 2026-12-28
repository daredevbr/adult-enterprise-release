# SPDX-License-Identifier: GPL-3.0-only
# charleskleinman/OStimGTA a5c8b03f, tools/convert_sims4_ww.py:210-373, ver LICENSE.
# Adult Enterprise 2026-12-27. Leitura em memória, validação integral do índice,
# limites de descompressão e recusa de recursos ambíguos ou truncados.
"""Recursos CLIP, XML e STBL de um único pacote DBPF 2.0 ou 2.1."""
import struct
import zlib

from tools.ae_catalog.clips import Problem, check


CLIP = 0x6B20C4F3
XML = 0x7DF2169C
STBL = 0x220557DA
MAX_PACKAGE = 256 << 20
MAX_RESOURCE = 32 << 20
MAX_TOTAL = 256 << 20
MAX_ENTRIES = 65536
MAX_STRINGS = 65536


def _refpack(raw, expected):
    """Expande RefPack/QFS até o terminador, validando cada cópia antes de fazê-la."""
    code = "dbpf_refpack"

    def signature(at):
        return len(raw) >= at + 2 and raw[at + 1] == 0xfb and raw[at] & 0x3e == 0x10

    # Há recursos com um tamanho extra em little-endian antes do cabeçalho QFS.
    start = 0 if signature(0) else 4
    check(signature(start), code)
    if start:
        check(int.from_bytes(raw[:4], "little") in (expected, len(raw), len(raw) - 4), code)
    tag = raw[start]
    width = 4 if tag & 0x80 else 3
    pos = start + 2
    if tag & 1:
        check(int.from_bytes(raw[pos:pos + width], "big") == len(raw) - start, code)
        pos += width
    check(pos + width <= len(raw) and
          int.from_bytes(raw[pos:pos + width], "big") == expected, code)
    pos += width
    out = bytearray()
    while pos < len(raw):
        ctrl = raw[pos]
        pos += 1
        plain = ctrl & 3
        count = 0
        if ctrl < 0x80:
            check(pos < len(raw), code)
            count = ((ctrl & 0x1c) >> 2) + 3
            distance = ((ctrl & 0x60) << 3) + raw[pos] + 1
            pos += 1
        elif ctrl < 0xc0:
            check(pos + 2 <= len(raw), code)
            plain = raw[pos] >> 6
            count = (ctrl & 0x3f) + 4
            distance = ((raw[pos] & 0x3f) << 8) + raw[pos + 1] + 1
            pos += 2
        elif ctrl < 0xe0:
            check(pos + 3 <= len(raw), code)
            count = ((ctrl & 0x0c) << 6) + raw[pos + 2] + 5
            distance = ((ctrl & 0x10) << 12) + (raw[pos] << 8) + raw[pos + 1] + 1
            pos += 3
        elif ctrl < 0xfc:
            plain = ((ctrl & 0x1f) + 1) * 4

        check(pos + plain <= len(raw) and len(out) + plain + count <= expected, code)
        out.extend(raw[pos:pos + plain])
        pos += plain
        if ctrl >= 0xfc:
            check(pos == len(raw) and len(out) == expected, code)
            return bytes(out)
        if count:
            at = len(out) - distance
            check(at >= 0, code)
            # Se a cópia alcança a própria saída, a mesma sequência se repete.
            block = out[at:at + count]
            out.extend((block * ((count + distance - 1) // distance))[:count])
    raise Problem(code)


def _inflate(raw, expected):
    stream = zlib.decompressobj()
    try:
        payload = stream.decompress(raw, expected + 1)
    except zlib.error:
        raise Problem("dbpf_zlib") from None
    check(len(payload) == expected and stream.eof and not stream.unused_data
          and not stream.unconsumed_tail, "dbpf_zlib")
    return payload


def _index(data):
    check(len(data) <= MAX_PACKAGE, "dbpf_limit")
    check(len(data) >= 96 and data[:4] == b"DBPF", "dbpf_header")
    check(struct.unpack_from("<II", data, 4) in ((2, 0), (2, 1)), "dbpf_version")
    count, old, length = struct.unpack_from("<III", data, 0x24)
    check(count <= MAX_ENTRIES, "dbpf_limit")
    pos = struct.unpack_from("<Q", data, 0x40)[0] or old
    end = pos + length
    check(96 <= pos and end <= len(data) and old in (0, pos), "dbpf_index")
    spans = [(pos, end)]

    def read(fmt):
        nonlocal pos
        size = struct.calcsize(fmt)
        check(pos + size <= end, "dbpf_index")
        fields = struct.unpack_from(fmt, data, pos)
        pos += size
        return fields

    flags, = read("<I")
    check(flags < 8, "dbpf_index")
    shared = [read("<I")[0] if flags & bit else None for bit in (1, 2, 4)]
    seen = set()
    selected = []
    total = 0
    for _ in range(count):
        kind, group, high = (read("<I")[0] if v is None else v for v in shared)
        low, offset, packed, size = read("<4I")
        key = kind, group, (high << 32) | low
        check(key not in seen, "dbpf_duplicate")
        seen.add(key)
        method = read("<HH")[0] if packed & 0x80000000 else 0
        packed &= 0x7fffffff
        stop = offset + packed
        check(stop <= len(data) and (not packed or offset >= 96), "dbpf_index")
        if packed:
            spans.append((offset, stop))
        if kind not in (CLIP, XML, STBL):
            continue
        check(method in (0, 0x5a42, 0xffff), "dbpf_compression")
        total += size
        check(max(size, packed) <= MAX_RESOURCE and total <= MAX_TOTAL, "dbpf_limit")
        check(size and packed and (method or packed == size), "dbpf_size")
        selected.append((key, offset, stop, method, size))

    check(pos == end, "dbpf_index")
    spans.sort()
    for i in range(1, len(spans)):
        check(spans[i - 1][1] <= spans[i][0], "dbpf_overlap")
    return selected


def resources(data: bytes):
    """Valida o índice inteiro antes de descomprimir os recursos na ordem do pacote."""
    for key, start, stop, method, size in _index(data):
        raw = memoryview(data)[start:stop]
        if method == 0x5a42:
            payload = _inflate(raw, size)
        elif method == 0xffff:
            payload = _refpack(raw, size)
        else:
            payload = bytes(raw)
        yield (*key, payload)


def strings(data: bytes) -> dict:
    """Uma STBL v5, sem combinar idiomas ou sobrescrever uma chave repetida."""
    check(len(data) <= MAX_RESOURCE, "stbl_limit")
    check(len(data) >= 21 and data[:4] == b"STBL", "stbl_header")
    check(struct.unpack_from("<H", data, 4)[0] == 5, "stbl_version")
    count, = struct.unpack_from("<Q", data, 7)
    check(count <= MAX_STRINGS, "stbl_limit")
    pos = 21
    result = {}
    for _ in range(count):
        check(pos + 7 <= len(data), "stbl_length")
        key, _, size = struct.unpack_from("<IBH", data, pos)
        pos += 7
        check(key not in result, "stbl_duplicate")
        check(pos + size <= len(data), "stbl_length")
        try:
            result[key] = data[pos:pos + size].decode("utf-8")
        except UnicodeDecodeError:
            raise Problem("stbl_encoding") from None
        pos += size
    check(pos == len(data), "stbl_length")
    return result
