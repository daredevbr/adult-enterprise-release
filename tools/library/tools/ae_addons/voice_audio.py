# SPDX-License-Identifier: GPL-3.0-only
"""Conversão de um trecho WAV autorizado para o PCM16 lido pelo AE, inteiramente em memória."""
import math
import struct

from tools.ae_catalog.clips import check


MAX_BYTES = 4 << 20
_MAX_CHUNKS = 256
_PCM, _FLOAT, _EXTENSIBLE = 1, 3, 0xFFFE
_GUID_SUFFIX = bytes.fromhex("00001000800000aa00389b71")


def _chunks(data):
    check(type(data) is bytes and len(data) >= 12, "voice_header")
    check(len(data) <= MAX_BYTES, "voice_limit")
    magic, size, kind = struct.unpack_from("<4sI4s", data)
    check(magic == b"RIFF" and kind == b"WAVE" and size == len(data) - 8, "voice_header")
    view = memoryview(data)
    fmt = samples = count = None
    pos, chunks = 12, 0
    while pos < len(data):
        chunks += 1
        check(chunks <= _MAX_CHUNKS, "voice_limit")
        check(pos + 8 <= len(data), "voice_layout")
        key, length = struct.unpack_from("<4sI", data, pos)
        pos += 8
        end = pos + length
        check(end <= len(data) and all(32 <= b <= 126 for b in key), "voice_layout")
        if length & 1:
            check(end < len(data) and data[end] == 0, "voice_layout")
        if key == b"fmt ":
            check(fmt is None, "voice_layout")
            fmt = view[pos:end]
        elif key == b"fact":
            check(count is None and length == 4, "voice_layout")
            count, = struct.unpack_from("<I", data, pos)
        elif key == b"data":
            check(fmt is not None and samples is None, "voice_layout")
            samples = view[pos:end]
        elif key == b"LIST":
            # wavl descreveria uma segunda sequência de amostras e silêncios.
            check(length >= 4 and data[pos:pos + 4] != b"wavl", "voice_layout")
        else:
            check(key not in (b"RIFF", b"RF64", b"ds64", b"slnt"), "voice_layout")
        pos = end + (length & 1)
    check(fmt is not None and samples is not None, "voice_layout")
    return fmt, samples, count


def _format(fmt):
    check(len(fmt) >= 16, "voice_layout")
    tag, channels, rate, byte_rate, align, bits = struct.unpack_from("<HHIIHH", fmt)
    check(channels in (1, 2), "voice_channels")
    check(8000 <= rate <= 48000, "voice_rate")
    valid = bits
    if tag == _EXTENSIBLE:
        check(len(fmt) == 40, "voice_layout")
        extra, valid, mask, tag = struct.unpack_from("<HHII", fmt, 16)
        check(extra == 22 and fmt[28:] == _GUID_SUFFIX, "voice_format")
        check(mask in (0, 4 if channels == 1 else 3), "voice_channels")
    else:
        check(len(fmt) == 16 or (len(fmt) == 18 and fmt[16:] == b"\0\0"), "voice_layout")
    check((tag == _PCM and bits in (8, 16, 24, 32) and (valid == bits or (bits, valid) == (32, 24)))
          or (tag == _FLOAT and bits == valid == 32), "voice_format")
    check(align == channels * (bits // 8) and byte_rate == rate * align, "voice_layout")
    return tag, channels, rate, align, bits, valid


def _pcm16(samples, tag, bits, valid):
    if tag == _FLOAT:
        out = bytearray(len(samples) // 2)
        for i, (value,) in enumerate(struct.iter_unpack("<f", samples)):
            check(math.isfinite(value), "voice_sample")
            sample = max(-32768, min(32767, round(value * 32768)))
            struct.pack_into("<h", out, 2 * i, sample)
        return out
    if bits == 16:
        return samples
    if bits == 8:
        # Envelopes PCM8 sem sinal têm silêncio em 128.
        out = bytearray(len(samples) * 2)
        out[1::2] = bytes(b ^ 128 for b in samples)
        return out
    if valid < bits:
        check(not any(samples[::4]), "voice_sample")  # PCM24 alinhado à esquerda em 32 bits.
    width = bits // 8
    out = bytearray(len(samples) // width * 2)
    # PCM inteiro com sinal. Conservar os 16 bits mais significativos de cada canal.
    out[0::2] = samples[width - 2::width]
    out[1::2] = samples[width - 1::width]
    return out


def normalize(data: bytes) -> bytes:
    """Mantém canais, taxa e duração. A cópia PCM16 contém apenas fmt e data."""
    fmt, samples, count = _chunks(data)
    tag, channels, rate, align, bits, valid = _format(fmt)
    frames, rest = divmod(len(samples), align)
    check(not rest and (count is None or count == frames), "voice_layout")
    # Limite exato de 10,24 s, equivalente a 512 intervalos de 20 ms.
    check(frames > 0 and frames * 1000 <= rate * 10240, "voice_duration")
    payload = _pcm16(samples, tag, bits, valid)
    step = channels * 2
    header = struct.pack("<4sI4s4sIHHIIHH4sI", b"RIFF", 36 + len(payload), b"WAVE", b"fmt ", 16,
                         _PCM, channels, rate, rate * step, step, 16, b"data", len(payload))
    return b"".join((header, payload))
