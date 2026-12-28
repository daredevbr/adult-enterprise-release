#!/usr/bin/env python3
# SPDX-License-Identifier: GPL-3.0-only
# charleskleinman/OStimGTA, tools/inspect_hkx.py, revision baf15f5f, see LICENSE.
# Includes Adult Enterprise 8041cfa safeguards (tools/library/inspect_hkx.py, 2026-12-23).
# Adult Enterprise 2026-12-27: bounded v8 packfile parsing, strict references and sample checks.
"""
Inspect and verify OStimNG Havok .hkx animations, DDS icons, and WAV sounds.

Supports:
  - Little-endian 32/64-bit Havok Packfile v8 (hk_2010.2.0-r1) binary .hkx files
  - hkaInterleavedUncompressedAnimation (unit scale)
  - Havok Tagfile v1 XML .hkx files (e.g. OStim2PCowgirlIdleMF_0/1.hkx)
  - Full hkaSplineCompressedAnimation block/track decoding & byte-exact verification
  - Annotation extraction (trackNames & timed events)
  - DDS icon & WAV sound asset inspection
"""

from __future__ import annotations

import argparse
import glob
import math
import os
import re
import struct
import sys
import wave
import xml.etree.ElementTree as ET
from bisect import bisect_right
from collections import Counter
from dataclasses import dataclass, field
from typing import Dict, List, Optional, Tuple



ROT_QUANT_NAMES = {
    0: "POLAR32",
    1: "THREECOMP40",
    2: "THREECOMP48",
    3: "THREECOMP24",
    4: "STRAIGHT16",
    5: "UNCOMPRESSED",
}

ROT_QUANT_BYTES = {
    0: 4,
    1: 5,
    2: 6,
    3: 3,
    4: 2,
    5: 16,
}

ROT_QUANT_ALIGN = {
    0: 4,
    1: 1,
    2: 2,
    3: 1,
    4: 2,
    5: 4,
}

SCALAR_QUANT_NAMES = {
    0: "8BIT",
    1: "16BIT",
}


def align_up(offset: int, alignment: int) -> int:
    if alignment <= 1:
        return offset
    rem = offset % alignment
    return offset if rem == 0 else offset + (alignment - rem)


# ---------------------------------------------------------------------------
# Quaternion unpacking (Havok 2010 hkaSplineCompressedAnimation)
# ---------------------------------------------------------------------------

def unpack_quat_40(buf: bytes, off: int) -> Tuple[float, float, float, float]:
    """40-bit (5-byte) THREECOMP40 quaternion (3x 12-bit signed + 2-bit shift + 1-bit sign + 1-bit unused)."""
    # 40 bits little-endian
    b0, b1, b2, b3, b4 = buf[off:off + 5]
    val = b0 | (b1 << 8) | (b2 << 16) | (b3 << 24) | (b4 << 32)

    mask12 = (1 << 12) - 1
    x_raw = val & mask12
    y_raw = (val >> 12) & mask12
    z_raw = (val >> 24) & mask12
    # Havok hkQuaternion40 layout:
    #   bits 0..11: c0, 12..23: c1, 24..35: c2 (12-bit unsigned, biased by 2047.5)
    #   bits 36..37: shift (index 0..3 of reconstructed largest component)
    #   bit 38: sign of largest component (1 = negative), bit 39: unused (always 0)
    shift = (val >> 36) & 3
    sign_bit = (val >> 38) & 1

    scale = math.sqrt(0.5) / 2047.5
    c0 = (x_raw - 2047.5) * scale
    c1 = (y_raw - 2047.5) * scale
    c2 = (z_raw - 2047.5) * scale
    sq = max(0.0, 1.0 - (c0 * c0 + c1 * c1 + c2 * c2))
    c3 = math.sqrt(sq)
    if sign_bit:
        c3 = -c3

    if shift == 0:
        q = (c3, c0, c1, c2)
    elif shift == 1:
        q = (c0, c3, c1, c2)
    elif shift == 2:
        q = (c0, c1, c3, c2)
    else:
        q = (c0, c1, c2, c3)
    return q


def unpack_quat_48(buf: bytes, off: int) -> Tuple[float, float, float, float]:
    """48-bit (6-byte) THREECOMP48 quaternion (3x int16: top bit of c0/c1 = shift, top bit of c2 = sign)."""
    x_raw, y_raw, z_raw = struct.unpack_from("<HHH", buf, off)
    # Havok THREECOMP48 layout:
    #   shift = bit15(x_raw) | (bit15(y_raw) << 1)
    #   sign  = bit15(z_raw)
    #   lower 15 bits of each uint16 store the 3 remaining components biased by 16383.5
    shift = ((x_raw >> 15) & 1) | (((y_raw >> 15) & 1) << 1)
    sign_bit = (z_raw >> 15) & 1

    mask15 = (1 << 15) - 1
    scale = math.sqrt(0.5) / 16383.5
    c0 = ((x_raw & mask15) - 16383.5) * scale
    c1 = ((y_raw & mask15) - 16383.5) * scale
    c2 = ((z_raw & mask15) - 16383.5) * scale
    sq = max(0.0, 1.0 - (c0 * c0 + c1 * c1 + c2 * c2))
    c3 = math.sqrt(sq)
    if sign_bit:
        c3 = -c3

    if shift == 0:
        return (c3, c0, c1, c2)
    elif shift == 1:
        return (c0, c3, c1, c2)
    elif shift == 2:
        return (c0, c1, c3, c2)
    else:
        return (c0, c1, c2, c3)


def unpack_quat_32(buf: bytes, off: int) -> Tuple[float, float, float, float]:
    """32-bit POLAR32 quaternion."""
    val = struct.unpack_from("<I", buf, off)[0]
    r_mask = (1 << 10) - 1
    r_frac = 1.0 / r_mask
    r = (val & r_mask) * r_frac
    theta_mask = (1 << 10) - 1
    phi_mask = (1 << 11) - 1
    theta = ((val >> 10) & theta_mask) * (math.pi / theta_mask)
    phi = ((val >> 20) & phi_mask) * (2.0 * math.pi / phi_mask)
    sign = (val >> 31) & 1
    # Polar to Cartesian
    sin_t = math.sin(theta)
    w = math.cos(r * math.pi * 0.5)
    s = math.sin(r * math.pi * 0.5)
    x = s * sin_t * math.cos(phi)
    y = s * sin_t * math.sin(phi)
    z = s * math.cos(theta)
    if sign:
        w = -w
    return (x, y, z, w)


def unpack_quat(buf: bytes, off: int, rtype: int) -> Tuple[float, float, float, float]:
    if rtype == 1:
        return unpack_quat_40(buf, off)
    elif rtype == 2:
        return unpack_quat_48(buf, off)
    elif rtype == 0:
        return unpack_quat_32(buf, off)
    elif rtype == 5:
        return struct.unpack_from("<4f", buf, off)
    elif rtype == 3:
        # THREECOMP24 (3 bytes)
        b0, b1, b2 = buf[off:off + 3]
        val = b0 | (b1 << 8) | (b2 << 16)
        mask7 = (1 << 7) - 1
        shift = (val >> 21) & 3
        sign_bit = (val >> 23) & 1
        scale = math.sqrt(0.5) / 63.5
        c0 = ((val & mask7) - 63.5) * scale
        c1 = (((val >> 7) & mask7) - 63.5) * scale
        c2 = (((val >> 14) & mask7) - 63.5) * scale
        c3 = math.sqrt(max(0.0, 1.0 - (c0 * c0 + c1 * c1 + c2 * c2)))
        if sign_bit:
            c3 = -c3
        return [(c3, c0, c1, c2), (c0, c3, c1, c2), (c0, c1, c3, c2), (c0, c1, c2, c3)][shift]
    elif rtype == 4:
        # STRAIGHT16
        return (0.0, 0.0, 0.0, 1.0)
    raise ValueError(f"Unknown rotation quantization type: {rtype}")


# ---------------------------------------------------------------------------
# Cox-de Boor B-spline evaluator
# ---------------------------------------------------------------------------

def find_knot_span(degree: int, u: float, num_ctrl: int, knots: List[int]) -> int:
    if not (0 <= degree < num_ctrl and len(knots) >= num_ctrl + degree + 1):
        raise ValueError("Invalid B-spline dimensions")
    n = num_ctrl - 1
    if u >= knots[n + 1]:
        return n
    if u <= knots[degree]:
        return degree
    low = degree
    high = n + 1
    mid = (low + high) // 2
    while u < knots[mid] or u >= knots[mid + 1]:
        if u < knots[mid]:
            high = mid
        else:
            low = mid
        following = (low + high) // 2
        if following == mid:
            raise ValueError("Invalid B-spline knot vector")
        mid = following
    return mid


def eval_bspline_vec3(t: float, degree: int, knots: List[int], ctrl_pts: List[Tuple[float, float, float]]) -> Tuple[float, float, float]:
    num_ctrl = len(ctrl_pts)
    span = find_knot_span(degree, t, num_ctrl, knots)
    N = [0.0] * (degree + 1)
    left = [0.0] * (degree + 1)
    right = [0.0] * (degree + 1)
    N[0] = 1.0
    for j in range(1, degree + 1):
        left[j] = t - knots[span + 1 - j]
        right[j] = knots[span + j] - t
        saved = 0.0
        for r in range(j):
            denom = right[r + 1] + left[j - r]
            temp = N[r] / denom if denom != 0.0 else 0.0
            N[r] = saved + right[r + 1] * temp
            saved = left[j - r] * temp
        N[j] = saved
    x = y = z = 0.0
    for i in range(degree + 1):
        px, py, pz = ctrl_pts[span - degree + i]
        w = N[i]
        x += w * px
        y += w * py
        z += w * pz
    return (x, y, z)


def eval_bspline_quat(t: float, degree: int, knots: List[int], ctrl_pts: List[Tuple[float, float, float, float]]) -> Tuple[float, float, float, float]:
    num_ctrl = len(ctrl_pts)
    span = find_knot_span(degree, t, num_ctrl, knots)
    N = [0.0] * (degree + 1)
    left = [0.0] * (degree + 1)
    right = [0.0] * (degree + 1)
    N[0] = 1.0
    for j in range(1, degree + 1):
        left[j] = t - knots[span + 1 - j]
        right[j] = knots[span + j] - t
        saved = 0.0
        for r in range(j):
            denom = right[r + 1] + left[j - r]
            temp = N[r] / denom if denom != 0.0 else 0.0
            N[r] = saved + right[r + 1] * temp
            saved = left[j - r] * temp
        N[j] = saved
    x = y = z = w = 0.0
    for i in range(degree + 1):
        qx, qy, qz, qw = ctrl_pts[span - degree + i]
        b = N[i]
        x += b * qx
        y += b * qy
        z += b * qz
        w += b * qw
    norm = math.sqrt(x * x + y * y + z * z + w * w)
    if norm > 1e-8:
        return (x / norm, y / norm, z / norm, w / norm)
    return (0.0, 0.0, 0.0, 1.0)


# ---------------------------------------------------------------------------
# Parsed data structures
# ---------------------------------------------------------------------------

@dataclass
class SplineTrackData:
    pos_quant: int
    rot_quant: int
    scale_quant: int
    pos_mask: int
    rot_mask: int
    scale_mask: int
    pos_static: Tuple[float, float, float] = (0.0, 0.0, 0.0)
    pos_spline: Optional[Tuple[int, List[int], List[Tuple[float, float, float]]]] = None
    rot_static: Tuple[float, float, float, float] = (0.0, 0.0, 0.0, 1.0)
    rot_spline: Optional[Tuple[int, List[int], List[Tuple[float, float, float, float]]]] = None
    scale_static: Tuple[float, float, float] = (1.0, 1.0, 1.0)
    scale_spline: Optional[Tuple[int, List[int], List[Tuple[float, float, float]]]] = None

    def sample(self, local_frame: float) -> Tuple[Tuple[float, float, float], Tuple[float, float, float, float], Tuple[float, float, float]]:
        if self.pos_spline is not None:
            deg, knots, pts = self.pos_spline
            pos = eval_bspline_vec3(local_frame, deg, knots, pts)
        else:
            pos = self.pos_static
        if self.rot_spline is not None:
            deg, knots, pts = self.rot_spline
            rot = eval_bspline_quat(local_frame, deg, knots, pts)
        else:
            rot = self.rot_static
        if self.scale_spline is not None:
            deg, knots, pts = self.scale_spline
            scale = eval_bspline_vec3(local_frame, deg, knots, pts)
        else:
            scale = self.scale_static
        return pos, rot, scale


@dataclass
class HKXAnimationInfo:
    path: str
    format_type: str  # "packfile_v8", "packfile_v8_32" or "xml_tagfile_v1"
    magic: str = ""
    file_version: int = 0
    contents_version: str = ""
    layout_rules: Tuple[int, int, int, int] = (0, 0, 0, 0)
    section_names: Tuple[str, ...] = ()
    root_class: str = ""
    instantiated_classes: List[str] = field(default_factory=list)
    anim_class: str = ""
    anim_type: int = 0
    duration: float = 0.0
    num_transform_tracks: int = 0
    num_float_tracks: int = 0
    num_frames: int = 0
    num_blocks: int = 0
    max_frames_per_block: int = 0
    mask_and_quant_size: int = 0
    block_duration: float = 0.0
    block_inv_duration: float = 0.0
    frame_duration: float = 0.0
    block_offsets: List[int] = field(default_factory=list)
    float_block_offsets: List[int] = field(default_factory=list)
    spline_data: bytes = b""
    original_skeleton_name: str = ""
    track_to_bone_indices: List[int] = field(default_factory=list)
    float_track_to_slot_indices: List[int] = field(default_factory=list)
    blend_hint: int = 0
    has_ref_frame: bool = False
    ref_frame_up: Tuple[float, float, float, float] = (0.0, 0.0, 0.0, 0.0)
    ref_frame_forward: Tuple[float, float, float, float] = (0.0, 0.0, 0.0, 0.0)
    ref_frame_duration: float = 0.0
    ref_frame_num_samples: int = 0
    annotation_track_names: List[str] = field(default_factory=list)
    annotations: List[Tuple[int, str, float, str]] = field(default_factory=list)
    interleaved_transforms: bytes = b""  # [frame][track] hkQsTransform, 12 little-endian floats


_HKX_MAGIC = b"\x57\xe0\xe0\x57\x10\xc0\xc0\x10"
_MAX_PACKFILE = 16 << 20
_MAX_RECORDS = 65536
_MAX_TRACKS = 512
_MAX_BLOCKS = 2048
_INTERLEAVED = "hkaInterleavedUncompressedAnimation"
_SPLINE = "hkaSplineCompressedAnimation"


def _check(ok, reason):
    if not ok:
        raise ValueError(f"Invalid HKX: {reason}")


def _validate_motion(info):
    _check(math.isfinite(info.duration) and 0 <= info.duration <= 180
           and 0 < info.num_frames <= 32768
           and 0 < info.num_transform_tracks <= _MAX_TRACKS
           and 0 <= info.num_float_tracks <= _MAX_TRACKS, "motion length or skeleton")
    if info.anim_class == _INTERLEAVED:
        _check(info.duration > 0, "interleaved duration")
    else:
        _check(0 < info.num_blocks <= _MAX_BLOCKS
               and 0 < info.max_frames_per_block <= 4096, "spline block count or duration")


def _fixups(data, start, end, fmt):
    """Read complete relocation records and at most one alignment pad."""
    width = struct.calcsize(fmt)
    _check(end - start <= width * _MAX_RECORDS + 15, "too many fixups")
    while start + width <= end and data[start:start+4] != b"\xff" * 4:
        yield struct.unpack_from(fmt, data, start)
        start += width
    _check(end - start < 16 and data[start:end] == b"\xff" * (end - start), "fixup padding")


def _class_names(data, start, length):
    names = {}
    pos, end = start, start + length
    while pos < end:
        if end - pos < 16 and data[pos:end] == b"\xff" * (end - pos):
            break
        # 4-byte signature, string tag, NUL-terminated class name.
        _check(pos + 5 < end and data[pos+4] == 9 and len(names) < _MAX_RECORDS, "class record")
        pos += 5
        stop = data.find(b"\0", pos, min(end, pos + 1024))
        _check(stop > pos, "class name")
        names[pos - start] = data[pos:stop].decode("ascii")
        pos = stop + 1
    return names


class _Packfile:
    """Offsets below are relative to __data__, never native addresses."""

    def __init__(self, path: str, data: bytes):
        _check(64 <= len(data) <= _MAX_PACKFILE and data[:8] == _HKX_MAGIC, "header or file size")
        m0, m1, _, version = struct.unpack_from("<4I", data)
        layout = tuple(data[16:20])
        self.ptr = layout[0]
        _check(version == 8 and self.ptr in (4, 8) and layout[1] == 1, "expected v8 LE 32/64")
        count, ds, root, cs, root_name = struct.unpack_from("<5I", data, 20)
        table_end = 64 + count * 48
        _check(2 <= count <= 64 and table_end <= len(data), "section table")
        names, sections, ranges = [], [], []
        for i in range(count):
            tag, base, *offsets = struct.unpack_from("<20s7I", data, 64 + 48*i)
            name = tag[:19].split(b"\0", 1)[0].decode("ascii")
            _check(name and name not in names, "section name")
            _check(offsets == sorted(offsets) and base + offsets[-1] <= len(data), "section extent")
            if offsets[-1]:
                ranges.append((base, base + offsets[-1]))
            names.append(name)
            sections.append((base, *offsets))
        for start, stop in sorted(ranges):
            _check(start >= table_end, "section overlap")
            table_end = stop
        _check(ds < count and names[ds] == "__data__" and cs < count and names[cs] == "__classnames__",
               "root sections")
        classes = _class_names(data, *sections[cs][:2])
        base, local, glob, virt, export, _, _ = sections[ds]
        self.body = data[base:base + local]
        self.local, self.refs, self.objects = {}, {}, {}
        p = self.ptr
        for src, dst in _fixups(data, base + local, base + glob, "<II"):
            _check(src % p == 0 and src + p <= local and dst < local and src not in self.local,
                   "local fixup")
            self.local[src] = dst
        for src, sec, dst in _fixups(data, base + glob, base + virt, "<III"):
            _check(src % p == 0 and src + p <= local and sec < count and dst < sections[sec][1]
                   and src not in self.local and src not in self.refs, "global fixup")
            self.refs[src] = (sec, dst)
        for obj, sec, dst in _fixups(data, base + virt, base + export, "<III"):
            _check(obj % p == 0 and obj + p <= local and sec == cs and dst in classes
                   and obj not in self.objects, "virtual fixup")
            self.objects[obj] = classes[dst]
        _check(root_name in classes and self.objects.get(root) == classes[root_name], "root object")
        self.data_section = ds
        # A valid offset alone does not prove an array or string fits before
        # the next independently addressed object. Strings may be shared.
        global_targets = {dst for sec, dst in self.refs.values() if sec == ds}
        starts = sorted(set(self.local.values()) | set(self.objects) | global_targets | {local})
        self.spans = {a: b-a for a, b in zip(starts, starts[1:])}
        self.reachable = self._reachable(root, starts)
        self.arrays = set()
        self.strings = {}
        self.info = HKXAnimationInfo(
            path=path, format_type="packfile_v8" if p == 8 else "packfile_v8_32",
            magic=f"{m0:#010x} {m1:#010x}", file_version=version,
            contents_version=data[40:56].split(b"\0", 1)[0].decode("ascii"),
            layout_rules=layout, section_names=tuple(names), root_class=classes[root_name],
            instantiated_classes=list(self.objects.values()),
        )

    def _reachable(self, root, starts):
        # Follow relocation records only, including array elements between
        # containers. A virtual fixup alone can describe an orphan animation.
        edges = {}
        for src in (*self.local, *self.refs):
            owner = starts[bisect_right(starts, src) - 1]
            _check(owner <= src and src + self.ptr <= owner + self.spans[owner], "split reference")
            sec, dst = self.refs.get(src, (self.data_section, self.local.get(src)))
            if sec == self.data_section:
                edges.setdefault(owner, []).append(dst)
        reached, pending = {root}, [root]
        while pending:
            for target in edges.get(pending.pop(), ()):
                if target not in reached:
                    reached.add(target)
                    pending.append(target)
        return reached

    def object(self, kinds, size):
        matches = [off for off, cls in self.objects.items() if cls in kinds]
        _check(len(matches) <= 1, "ambiguous " + "/".join(kinds))
        if not matches:
            return None
        off = matches[0]
        _check(self.spans[off] >= size, "truncated " + self.objects[off])
        return off

    def reference(self, where, target):
        ref = self.refs.get(where)
        if where in self.local:
            ref = (self.data_section, self.local[where])
        expected = None if target is None else (self.data_section, target)
        _check(ref == expected, "mismatched object reference")

    def array(self, where, stride, limit=_MAX_RECORDS):
        size, flags = struct.unpack_from("<iI", self.body, where + self.ptr)
        capacity = flags & 0x3fffffff
        _check(0 <= size <= limit and (capacity == 0 or size <= capacity), "array count")
        _check(where not in self.refs, "external array")
        if not size:
            _check(where not in self.local, "empty array with fixup")
            return 0, 0
        dst = self.local.get(where)
        _check(dst is not None and dst not in self.objects and dst not in self.arrays
               and dst not in self.strings and size * stride <= self.spans[dst], "array extent")
        self.arrays.add(dst)
        return dst, size

    def string(self, where, required=False):
        dst = self.local.get(where)
        _check(where not in self.refs and (not required or dst is not None), "string reference")
        if dst is None:
            return ""
        _check(dst not in self.objects and dst not in self.arrays, "string alias")
        if dst not in self.strings:
            end = self.body.find(b"\0", dst, dst + min(4096, self.spans[dst]))
            _check(end >= dst, "unterminated string")
            self.strings[dst] = self.body[dst:end].decode("utf-8")
        return self.strings[dst]

    def indices(self, where, fmt, limit):
        dst, count = self.array(where, struct.calcsize("<" + fmt), limit)
        _check(count in (0, limit), "index count")
        return list(struct.unpack_from(f"<{count}{fmt}", self.body, dst))

    def annotations(self, where):
        info, p = self.info, self.ptr
        stride = 2*p + 8
        tracks, count = self.array(where, stride, _MAX_TRACKS)
        for i in range(count):
            track = tracks + i*stride
            name = self.string(track)
            info.annotation_track_names.append(name)
            events, n = self.array(track + p, 2*p, _MAX_RECORDS - len(info.annotations))
            for j in range(n):
                event = events + j*2*p
                t, = struct.unpack_from("<f", self.body, event)
                _check(0 <= t <= info.duration, "annotation time")
                info.annotations.append((i, name, t, self.string(event + p, required=True)))

    def interleaved(self, where):
        info = self.info
        off, count = self.array(where, 48, _MAX_PACKFILE // 48)
        _check(count and count % info.num_transform_tracks == 0, "partial interleaved frame")
        info.num_frames = count // info.num_transform_tracks
        _validate_motion(info)
        if info.num_frames > 1:
            info.frame_duration = info.duration / (info.num_frames - 1)
        raw = self.body[off:off + count*48]
        for row in struct.iter_unpack("<12f", raw):
            _check(all(map(math.isfinite, row)), "non-finite transform")
            _check(sum(v*v for v in row[4:8]) > 1e-12, "zero quaternion")
            _check(all(abs(v - 1) <= 1e-4 for v in row[8:11]), "unsupported transform scale")
        info.interleaved_transforms = raw
        off, n = self.array(where + self.ptr + 8, 4, _MAX_PACKFILE // 4)
        _check(n == info.num_frames * info.num_float_tracks, "float sample count")
        self.finite_samples(off, 4*n)

    def finite_samples(self, off, length):
        rows = struct.iter_unpack("<f", memoryview(self.body)[off:off + length])
        _check(all(math.isfinite(value) for value, in rows), "non-finite sample")

    def spline(self, where):
        info = self.info
        (info.num_frames, info.num_blocks, info.max_frames_per_block, info.mask_and_quant_size,
         info.block_duration, info.block_inv_duration, info.frame_duration) = struct.unpack_from(
            "<4i3f", self.body, where)
        _validate_motion(info)
        _check(info.num_blocks <= info.num_frames <= info.num_blocks * info.max_frames_per_block
               and info.mask_and_quant_size >= 4 * info.num_transform_tracks, "spline dimensions")
        _check(all(math.isfinite(t) and t >= 0 for t in
                   (info.block_duration, info.block_inv_duration, info.frame_duration)), "spline timing")
        first = where + (32 if self.ptr == 8 else 28)
        stride = self.ptr + 8
        info.block_offsets = self.indices(first, "I", info.num_blocks)
        info.float_block_offsets = self.indices(first + stride, "I", info.num_blocks)
        off, size = self.array(first + 4*stride, 1, _MAX_PACKFILE)
        _check(info.block_offsets and info.block_offsets[0] == 0, "first spline block")
        for i, (start, end) in enumerate(zip(info.block_offsets, info.block_offsets[1:] + [size])):
            limit = info.float_block_offsets[i] if info.float_block_offsets else end - start
            _check(info.mask_and_quant_size <= limit <= end - start, "spline block extent")
        info.spline_data = self.body[off:off + size]

    def parse(self):
        info, p = self.info, self.ptr
        obj = self.object((_INTERLEAVED, _SPLINE), 88 if p == 8 else 64)
        _check(obj in self.reachable, "missing or disconnected animation")
        info.anim_class = self.objects[obj]
        (info.anim_type, info.duration, info.num_transform_tracks,
         info.num_float_tracks) = struct.unpack_from("<ifii", self.body, obj + 2*p)
        sub = obj + (56 if p == 8 else 40)
        if info.anim_class == _INTERLEAVED:
            _check(info.anim_type == 1 and info.num_transform_tracks > 0, "interleaved header")
            self.interleaved(sub)
        else:
            # A base OStim contém as duas etiquetas na mesma classe spline
            # de packfile v8. A classe e a estrutura validada definem o leitor.
            _check(info.anim_type in (3, 5) and self.spans[obj] >= (168 if p == 8 else 128), "spline header")
            self.spline(sub)
        self.annotations(obj + (40 if p == 8 else 28))

        bind = self.object(("hkaAnimationBinding",), 65 if p == 8 else 41)
        if bind is not None:
            self.reference(bind + 3*p, obj)
            info.original_skeleton_name = self.string(bind + 2*p)
            info.track_to_bone_indices = self.indices(bind + 4*p, "h", info.num_transform_tracks)
            info.float_track_to_slot_indices = self.indices(bind + 5*p + 8, "h", info.num_float_tracks)
            info.blend_hint = struct.unpack_from("<b", self.body, bind + 6*p + 16)[0]

        ref = self.object(("hkaDefaultAnimatedReferenceFrame",), 72 if p == 8 else 64)
        self.reference(obj + 2*p + 16, ref)
        if ref is not None:
            info.has_ref_frame = True
            info.ref_frame_up = struct.unpack_from("<4f", self.body, ref + 16)
            info.ref_frame_forward = struct.unpack_from("<4f", self.body, ref + 32)
            info.ref_frame_duration, = struct.unpack_from("<f", self.body, ref + 48)
            self.finite_samples(ref + 16, 36)
            _check(info.ref_frame_duration >= 0, "reference duration")
            off, info.ref_frame_num_samples = self.array(ref + (56 if p == 8 else 52), 16)
            self.finite_samples(off, info.ref_frame_num_samples * 16)
        return info


def parse_hkx_binary(path: str, data: bytes) -> HKXAnimationInfo:
    return _Packfile(path, data).parse()


def _parse_hex_float(s: str) -> float:
    s = s.strip()
    if s.startswith("x"):
        return struct.unpack("<f", struct.pack("<I", int(s[1:], 16)))[0]
    return float(s)


def _xml_array(text, limit, convert=int):
    values = text.split(maxsplit=limit)
    _check(len(values) <= limit, "XML array size")
    return [convert(x) for x in values]


def parse_hkx_xml(path: str, data: bytes) -> HKXAnimationInfo:
    _check(len(data) <= _MAX_PACKFILE, "XML file size")
    if b"\0" in data or b"<!DOCTYPE" in data or b"<!ENTITY" in data:
        raise ValueError("Unsupported XML declaration")
    try:
        root = ET.fromstring(data)
    except (ET.ParseError, LookupError) as exc:
        raise ValueError("Invalid HKX XML") from exc
    _check(root.tag == "hktagfile" and len(root) <= _MAX_RECORDS, "XML tagfile or object count")
    info = HKXAnimationInfo(
        path=path,
        format_type="xml_tagfile_v1",
        magic="XML <hktagfile>",
        file_version=int(root.attrib.get("version", "1")),
        contents_version="hktagfile_v1_xml",
        root_class="hkRootLevelContainer",
    )
    objs: Dict[str, ET.Element] = {}
    classes = set()
    for obj in root.findall("object"):
        oid = obj.attrib.get("id", "")
        otype = obj.attrib.get("type", "")
        objs[oid] = obj
        if otype not in classes:
            classes.add(otype)
            info.instantiated_classes.append(otype)

    for obj in root.findall("object"):
        otype = obj.attrib.get("type", "")
        if otype == "hkaSplineCompressedAnimation":
            _check(not info.anim_class, "ambiguous XML animation")
            info.anim_class = otype
            for child in obj:
                name = child.attrib.get("name", "")
                txt = (child.text or "").strip()
                if name == "type":
                    info.anim_type = int(txt)
                elif name == "duration":
                    info.duration = _parse_hex_float(txt)
                elif name == "numberOfTransformTracks":
                    info.num_transform_tracks = int(txt)
                elif name == "numberOfFloatTracks":
                    info.num_float_tracks = int(txt)
                elif name == "numFrames":
                    info.num_frames = int(txt)
                elif name == "numBlocks":
                    info.num_blocks = int(txt)
                elif name == "maxFramesPerBlock":
                    info.max_frames_per_block = int(txt)
                elif name == "maskAndQuantizationSize":
                    info.mask_and_quant_size = int(txt)
                elif name == "blockDuration":
                    info.block_duration = _parse_hex_float(txt)
                elif name == "blockInverseDuration":
                    info.block_inv_duration = _parse_hex_float(txt)
                elif name == "frameDuration":
                    info.frame_duration = _parse_hex_float(txt)
                elif name == "blockOffsets" and txt:
                    info.block_offsets = _xml_array(txt, _MAX_BLOCKS)
                elif name == "floatBlockOffsets" and txt:
                    info.float_block_offsets = _xml_array(txt, _MAX_BLOCKS)
                elif name == "data" and txt:
                    info.spline_data = bytes(int(m[0]) for m in re.finditer(r"\S+", txt))
                elif name == "annotationTracks":
                    _check(len(info.annotation_track_names) + len(child) <= _MAX_TRACKS,
                           "XML annotation tracks")
                    for ti, ref_el in enumerate(child):
                        ref_id = ref_el.attrib.get("id", "") or (ref_el.text or "").strip()
                        track_obj = objs.get(ref_id)
                        if track_obj is None:
                            info.annotation_track_names.append("")
                            continue
                        tname = ""
                        for tc in track_obj:
                            if tc.attrib.get("name") == "trackName":
                                tname = (tc.text or "").strip()
                            elif tc.attrib.get("name") == "annotations":
                                _check(len(info.annotations) + len(tc) <= _MAX_RECORDS,
                                       "XML annotations")
                                for st in tc:
                                    atime = 0.0
                                    atext = ""
                                    for f_el in st:
                                        if f_el.attrib.get("name") == "time":
                                            atime = _parse_hex_float(f_el.text or "0")
                                        elif f_el.attrib.get("name") == "text":
                                            atext = (f_el.text or "").strip()
                                    info.annotations.append((ti, tname, atime, atext))
                        info.annotation_track_names.append(tname)
        elif otype == "hkaAnimationBinding":
            for child in obj:
                name = child.attrib.get("name", "")
                txt = (child.text or "").strip()
                if name == "originalSkeletonName":
                    info.original_skeleton_name = txt
                elif name == "transformTrackToBoneIndices" and txt:
                    info.track_to_bone_indices = _xml_array(txt, _MAX_TRACKS)
                elif name == "blendHint" and txt:
                    info.blend_hint = int(txt)
        elif otype == "hkaDefaultAnimatedReferenceFrame":
            info.has_ref_frame = True
            for child in obj:
                name = child.attrib.get("name", "")
                txt = (child.text or "").strip()
                if name == "up" and txt:
                    info.ref_frame_up = tuple(_xml_array(txt, 4, _parse_hex_float))
                elif name == "forward" and txt:
                    info.ref_frame_forward = tuple(_xml_array(txt, 4, _parse_hex_float))
                elif name == "duration" and txt:
                    info.ref_frame_duration = _parse_hex_float(txt)
                elif name == "referenceFrameSamples":
                    info.ref_frame_num_samples = int(child.attrib.get("size", "0"))
                    _check(0 <= info.ref_frame_num_samples <= _MAX_RECORDS, "XML reference samples")
    _validate_motion(info)
    return info


def parse_hkx(path: str) -> HKXAnimationInfo:
    with open(path, "rb") as f:
        head = f.read(8)
        if head == _HKX_MAGIC:
            return parse_hkx_binary(path, head + f.read(_MAX_PACKFILE + 1 - len(head)))
        if head.startswith(b"<?xml"):
            return parse_hkx_xml(path, head + f.read(_MAX_PACKFILE + 1 - len(head)))
    raise ValueError(f"Unrecognized HKX magic in {path}: {head!r}")


# ---------------------------------------------------------------------------
# Spline block decoder + byte-exact verification
# ---------------------------------------------------------------------------

def _decode_vec3_subtrack(
    buf: bytes, pos: int, mask: int, quant: int, default_val: float
) -> Tuple[int, Tuple[float, float, float], Optional[Tuple[int, List[int], List[Tuple[float, float, float]]]]]:
    has_spline = (mask & 0x70) != 0
    has_static = (mask & 0x07) != 0

    if not has_spline and not has_static:
        return pos, (default_val, default_val, default_val), None

    if not has_spline:
        vals = [default_val, default_val, default_val]
        for c in range(3):
            if mask & (1 << c):
                vals[c] = struct.unpack_from("<f", buf, pos)[0]
                pos += 4
        return pos, (vals[0], vals[1], vals[2]), None

    # Spline + optional static per-axis
    num_items = struct.unpack_from("<H", buf, pos)[0]
    pos += 2
    degree = buf[pos]
    pos += 1
    num_knots = num_items + degree + 2
    knots = list(buf[pos:pos + num_knots])
    pos += num_knots
    pos = align_up(pos, 4)

    mins = [default_val, default_val, default_val]
    maxs = [default_val, default_val, default_val]
    is_spline = [False, False, False]
    for c in range(3):
        if mask & (0x10 << c):
            is_spline[c] = True
            mins[c], maxs[c] = struct.unpack_from("<2f", buf, pos)
            pos += 8
        elif mask & (1 << c):
            v = struct.unpack_from("<f", buf, pos)[0]
            pos += 4
            mins[c] = maxs[c] = v

    num_ctrl = num_items + 1
    ctrl_pts: List[Tuple[float, float, float]] = []
    if quant == 0:  # 8-bit
        inv = 1.0 / 255.0
        for _ in range(num_ctrl):
            pt = [mins[0], mins[1], mins[2]]
            for c in range(3):
                if is_spline[c]:
                    q = buf[pos]
                    pos += 1
                    pt[c] = mins[c] + (maxs[c] - mins[c]) * (q * inv)
            ctrl_pts.append((pt[0], pt[1], pt[2]))
    elif quant == 1:  # 16-bit
        inv = 1.0 / 65535.0
        for _ in range(num_ctrl):
            pt = [mins[0], mins[1], mins[2]]
            for c in range(3):
                if is_spline[c]:
                    q = struct.unpack_from("<H", buf, pos)[0]
                    pos += 2
                    pt[c] = mins[c] + (maxs[c] - mins[c]) * (q * inv)
            ctrl_pts.append((pt[0], pt[1], pt[2]))
    else:
        raise ValueError(f"Unknown scalar quantization: {quant}")

    pos = align_up(pos, 4)
    return pos, (default_val, default_val, default_val), (degree, knots, ctrl_pts)


def decode_spline_block(
    info: HKXAnimationInfo, block_idx: int
) -> Tuple[List[SplineTrackData], int, int]:
    """Decode all transform tracks in a single spline block.
    Returns (tracks, bytes_consumed_in_block, expected_float_block_offset).
    """
    _check(0 <= block_idx < len(info.block_offsets), "spline block index")
    block_start = info.block_offsets[block_idx]
    block_end = (info.block_offsets[block_idx + 1] if block_idx + 1 < len(info.block_offsets)
                 else len(info.spline_data))
    expected = (info.float_block_offsets[block_idx] if block_idx < len(info.float_block_offsets)
                else block_end - block_start)
    _check(0 <= block_start < block_start + expected <= block_end <= len(info.spline_data)
           and 0 < 4 * info.num_transform_tracks <= info.mask_and_quant_size <= expected,
           "spline transform bounds")
    # Keep original alignment while excluding subsequent float tracks and blocks.
    buf = memoryview(info.spline_data)[:block_start + expected]
    try:
        tracks, consumed = _decode_transform_tracks(info, buf, block_start)
    except (struct.error, IndexError, KeyError) as exc:
        raise ValueError("Invalid HKX spline track or quantization") from exc
    _check(consumed <= expected, "spline track overrun")
    return tracks, consumed, expected


def _decode_transform_tracks(info, buf, block_start):
    n_tracks = info.num_transform_tracks
    masks = []
    pos = block_start
    for _ in range(n_tracks):
        qbyte, pmask, rmask, smask = buf[pos:pos + 4]
        pos += 4
        masks.append((qbyte, pmask, rmask, smask))
    # Align after masks (should match mask_and_quant_size when no float tracks)
    pos = block_start + info.mask_and_quant_size

    tracks: List[SplineTrackData] = []
    for qbyte, pmask, rmask, smask in masks:
        pq = qbyte & 0x03
        rq = (qbyte >> 2) & 0x0F
        sq = (qbyte >> 6) & 0x03
        tr = SplineTrackData(pq, rq, sq, pmask, rmask, smask)

        # Position
        pos, tr.pos_static, tr.pos_spline = _decode_vec3_subtrack(buf, pos, pmask, pq, 0.0)

        # Rotation
        if rmask & 0xF0:  # spline rotation
            num_items = struct.unpack_from("<H", buf, pos)[0]
            pos += 2
            degree = buf[pos]
            pos += 1
            num_knots = num_items + degree + 2
            knots = list(buf[pos:pos + num_knots])
            pos += num_knots
            pos = align_up(pos, ROT_QUANT_ALIGN[rq])
            qbytes = ROT_QUANT_BYTES[rq]
            num_ctrl = num_items + 1
            qpts = []
            for _ in range(num_ctrl):
                qpts.append(unpack_quat(buf, pos, rq))
                pos += qbytes
            pos = align_up(pos, 4)
            tr.rot_spline = (degree, knots, qpts)
        elif rmask & 0x0F:  # static rotation
            pos = align_up(pos, ROT_QUANT_ALIGN[rq])
            tr.rot_static = unpack_quat(buf, pos, rq)
            pos += ROT_QUANT_BYTES[rq]
            pos = align_up(pos, 4)

        # Scale
        pos, tr.scale_static, tr.scale_spline = _decode_vec3_subtrack(buf, pos, smask, sq, 1.0)
        tracks.append(tr)

    return tracks, pos - block_start


# ---------------------------------------------------------------------------
# CLI commands
# ---------------------------------------------------------------------------

def cmd_inspect_file(path: str) -> None:
    info = parse_hkx(path)
    fps = (1.0 / info.frame_duration) if info.frame_duration > 0 else 0.0
    print(f"=== {os.path.basename(path)} ===")
    print(f"Path:              {path}")
    print(f"File size:         {os.path.getsize(path):,} bytes")
    print(f"Format:            {info.format_type}")
    print(f"Magic:             {info.magic}")
    print(f"File version:      {info.file_version}")
    print(f"Contents version:  {info.contents_version}")
    print(f"Layout rules:      ptr={info.layout_rules[0]}B, littleEndian={info.layout_rules[1]}, reusePad={info.layout_rules[2]}, emptyBase={info.layout_rules[3]}")
    print(f"Sections:          {info.section_names}")
    print(f"Root class:        {info.root_class}")
    print(f"Classes in file:   {info.instantiated_classes}")
    print(f"Anim class:        {info.anim_class} (type={info.anim_type})")
    print(f"Duration:          {info.duration:.4f}s | Frames: {info.num_frames} | FPS: {fps:.2f} (dt={info.frame_duration:.6f})")
    print(f"Transform tracks:  {info.num_transform_tracks} | Float tracks: {info.num_float_tracks}")
    print(f"Blocks:            {info.num_blocks} (maxFramesPerBlock={info.max_frames_per_block}, blockDur={info.block_duration:.4f}s)")
    print(f"Block offsets:     {info.block_offsets}")
    print(f"Float blk offsets: {info.float_block_offsets}")
    if info.interleaved_transforms:
        print(f"Interleaved bytes: {len(info.interleaved_transforms):,}")
    else:
        print(f"Spline data bytes: {len(info.spline_data):,} | maskAndQuantSize: {info.mask_and_quant_size}")
    print(f"Skeleton name:     {info.original_skeleton_name!r}")
    print(f"trackToBoneIdx:    len={len(info.track_to_bone_indices)} {info.track_to_bone_indices[:15]}")
    print(f"Blend hint:        {info.blend_hint}")
    print(f"RefFrame motion:   {info.has_ref_frame} (samples={info.ref_frame_num_samples}, dur={info.ref_frame_duration:.3f}s, up={info.ref_frame_up}, fwd={info.ref_frame_forward})")
    non_empty_names = [n for n in info.annotation_track_names if n]
    print(f"Annotation tracks: {len(info.annotation_track_names)} (non-empty names: {len(non_empty_names)})")
    if non_empty_names:
        print(f"  First 15 track names: {info.annotation_track_names[:15]}")
    print(f"Annotations ({len(info.annotations)}):")
    for ti, tname, atime, atext in info.annotations[:20]:
        print(f"  track[{ti}] ({tname!r}) @ t={atime:.4f}s: {atext!r}")

    # Decode all blocks and verify byte-exact consumption + sample keyframe 0 & mid
    print("\nBlock decode verification:")
    for b in range(info.num_blocks):
        tracks, consumed, expected = decode_spline_block(info, b)
        rq_c = Counter(ROT_QUANT_NAMES.get(t.rot_quant, str(t.rot_quant)) for t in tracks)
        pq_c = Counter(SCALAR_QUANT_NAMES.get(t.pos_quant, str(t.pos_quant)) for t in tracks)
        n_pos_spl = sum(1 for t in tracks if t.pos_spline is not None)
        n_rot_spl = sum(1 for t in tracks if t.rot_spline is not None)
        n_scl_spl = sum(1 for t in tracks if t.scale_spline is not None)
        delta = consumed - expected
        print(
            f"  Block {b}: consumed={consumed} vs expected={expected} (diff={delta:+d}) | "
            f"spline tracks: pos={n_pos_spl}, rot={n_rot_spl}, scale={n_scl_spl} | "
            f"rotQuant={dict(rq_c)} posQuant={dict(pq_c)}"
        )
        if b == 0:
            print("  Sample decoded transforms (block 0, frame 0.0 vs frame 15.0):")
            for tidx in [0, 4, 5, 6, 24, 27]:
                if tidx < len(tracks):
                    tname = info.annotation_track_names[tidx] if tidx < len(info.annotation_track_names) else f"track_{tidx}"
                    p0, r0, s0 = tracks[tidx].sample(0.0)
                    p1, r1, s1 = tracks[tidx].sample(min(15.0, float(info.num_frames - 1)))
                    n0 = math.sqrt(sum(c * c for c in r0))
                    print(
                        f"    [{tidx:3d}] {tname:<24s} "
                        f"f0: pos=({p0[0]:6.2f},{p0[1]:6.2f},{p0[2]:6.2f}) rot=({r0[0]:+.3f},{r0[1]:+.3f},{r0[2]:+.3f},{r0[3]:+.3f}) |q|={n0:.4f} | "
                        f"f15: rot=({r1[0]:+.3f},{r1[1]:+.3f},{r1[2]:+.3f},{r1[3]:+.3f})"
                    )


def cmd_scan_all(ref_data: str) -> None:
    anim_root = os.path.join(ref_data, "meshes", "actors", "character", "animations", "OStim")
    files = sorted(glob.glob(os.path.join(anim_root, "**", "*.hkx"), recursive=True))
    print(f"Scanning {len(files)} .hkx files under {anim_root} ...\n")

    fmt_counter = Counter()
    anim_cls_counter = Counter()
    tracks_counter = Counter()
    float_tracks_counter = Counter()
    fps_counter = Counter()
    skel_name_counter = Counter()
    track_to_bone_len_counter = Counter()
    blend_hint_counter = Counter()
    ref_frame_counter = Counter()
    ann_track_names_present = Counter()
    unique_bone_layouts = Counter()
    ann_texts = Counter()
    rot_quant_counter = Counter()
    pos_quant_counter = Counter()
    scale_quant_counter = Counter()
    block_diff_counter = Counter()
    decode_errors = []
    total_blocks = 0
    total_frames = 0
    total_duration = 0.0
    files_with_annotations = 0
    nan_count = 0

    for path in files:
        try:
            info = parse_hkx(path)
        except Exception as e:
            decode_errors.append((path, f"parse: {e}"))
            continue

        fmt_counter[info.format_type] += 1
        anim_cls_counter[info.anim_class] += 1
        tracks_counter[info.num_transform_tracks] += 1
        float_tracks_counter[info.num_float_tracks] += 1
        fps = round(1.0 / info.frame_duration, 2) if info.frame_duration > 0 else 0.0
        fps_counter[fps] += 1
        skel_name_counter[info.original_skeleton_name] += 1
        track_to_bone_len_counter[len(info.track_to_bone_indices)] += 1
        blend_hint_counter[info.blend_hint] += 1
        ref_frame_counter[info.has_ref_frame] += 1
        total_frames += info.num_frames
        total_duration += info.duration

        non_empty = sum(1 for n in info.annotation_track_names if n)
        ann_track_names_present[(len(info.annotation_track_names), non_empty)] += 1
        if non_empty == info.num_transform_tracks and non_empty > 0:
            unique_bone_layouts[tuple(info.annotation_track_names)] += 1

        if info.annotations:
            files_with_annotations += 1
            for _, _, _, txt in info.annotations:
                ann_texts[txt] += 1

        # Decode every block and verify byte-exact offset match
        for b in range(info.num_blocks):
            total_blocks += 1
            try:
                tracks, consumed, expected = decode_spline_block(info, b)
                block_diff_counter[consumed - expected] += 1
                for tr in tracks:
                    rot_quant_counter[ROT_QUANT_NAMES.get(tr.rot_quant, str(tr.rot_quant))] += 1
                    pos_quant_counter[SCALAR_QUANT_NAMES.get(tr.pos_quant, str(tr.pos_quant))] += 1
                    scale_quant_counter[SCALAR_QUANT_NAMES.get(tr.scale_quant, str(tr.scale_quant))] += 1
                # Quick spot check frame 0 for NaN
                if b == 0:
                    for tr in tracks:
                        p0, r0, s0 = tr.sample(0.0)
                        if any(math.isnan(v) or math.isinf(v) for v in (*p0, *r0, *s0)):
                            nan_count += 1
            except Exception as e:
                decode_errors.append((path, f"block {b}: {e}"))

    print(f"Total .hkx files:              {len(files)}")
    print(f"Format breakdown:              {dict(fmt_counter)}")
    print(f"Animation class breakdown:     {dict(anim_cls_counter)}")
    print(f"FPS breakdown:                 {dict(fps_counter)}")
    print(f"Total frames across all anims: {total_frames:,} (total duration: {total_duration:.1f}s)")
    print(f"Transform track counts:        {dict(tracks_counter.most_common())}")
    print(f"Float track counts:            {dict(float_tracks_counter)}")
    print(f"Original skeleton names:       {dict(skel_name_counter)}")
    print(f"trackToBoneIndices len dist:   {dict(track_to_bone_len_counter)}")
    print(f"BlendHint dist (0=NORM,1=ADD): {dict(blend_hint_counter)}")
    print(f"Has RefFrame (root motion):    {dict(ref_frame_counter)}")
    print(f"Annotation track name counts (total_ann_tracks, non_empty_names): {dict(ann_track_names_present)}")
    print(f"Unique complete bone-name layouts embedded in annotationTracks:   {len(unique_bone_layouts)}")
    for idx, (layout, cnt) in enumerate(unique_bone_layouts.most_common(5)):
        print(f"  Layout #{idx+1}: {len(layout)} bones ({cnt} files) -> first 8: {layout[:8]}")

    print(f"\nSpline block decode verification:")
    print(f"  Total blocks decoded:        {total_blocks:,}")
    print(f"  Byte diff (consumed-expect): {dict(block_diff_counter)}")
    print(f"  Decode errors:               {len(decode_errors)}")
    if decode_errors:
        for p, e in decode_errors[:10]:
            print(f"    ERR {os.path.basename(p)}: {e}")
    print(f"  Frame-0 NaN/Inf values:      {nan_count}")
    print(f"  Rotation quantization used:  {dict(rot_quant_counter)}")
    print(f"  Position quantization used:  {dict(pos_quant_counter)}")
    print(f"  Scale quantization used:     {dict(scale_quant_counter)}")

    print(f"\nAnnotations summary:")
    print(f"  Files with >=1 annotation:   {files_with_annotations} / {len(files)}")
    print(f"  Total annotation events:     {sum(ann_texts.values())}")
    print(f"  Top 30 annotation strings:")
    for txt, cnt in ann_texts.most_common(30):
        print(f"    {cnt:5d}x  {txt!r}")


def cmd_inspect_assets(ref_data: str) -> None:
    # 1. Interface/OStim icons
    iface_dir = os.path.join(ref_data, "Interface", "OStim")
    all_iface = sorted(glob.glob(os.path.join(iface_dir, "**", "*"), recursive=True))
    iface_files = [p for p in all_iface if os.path.isfile(p)]
    ext_counts = Counter(os.path.splitext(p)[1].lower() for p in iface_files)
    dds_files = [p for p in iface_files if p.lower().endswith(".dds")]

    print(f"=== Interface/OStim Assets ({iface_dir}) ===")
    print(f"Total files: {len(iface_files)} | By extension: {dict(ext_counts)}")

    from PIL import Image
    import io

    dds_fourcc = Counter()
    dds_sizes = Counter()
    dds_modes = Counter()
    pil_ok = 0
    pil_fail = []
    png_test_ok = 0

    for p in dds_files:
        with open(p, "rb") as f:
            hdr = f.read(128)
        magic = hdr[:4]
        if magic == b"DDS ":
            height, width = struct.unpack_from("<II", hdr, 12)
            pf_flags = struct.unpack_from("<I", hdr, 80)[0]
            fourcc = hdr[84:88].decode("ascii", errors="replace") if (pf_flags & 0x4) else f"RGB(bpp={struct.unpack_from('<I', hdr, 88)[0]})"
            dds_fourcc[fourcc] += 1
        else:
            dds_fourcc[f"NON-DDS({magic!r})"] += 1

        try:
            with Image.open(p) as im:
                dds_sizes[im.size] += 1
                dds_modes[im.mode] += 1
                im.load()
                pil_ok += 1
                if png_test_ok < 5:
                    buf = io.BytesIO()
                    im.convert("RGBA").save(buf, format="PNG")
                    if buf.getvalue()[:8] == b"\x89PNG\r\n\x1a\n":
                        png_test_ok += 1
        except Exception as e:
            pil_fail.append((os.path.relpath(p, iface_dir), str(e)))

    print(f"DDS pixel formats / FourCC:  {dict(dds_fourcc)}")
    print(f"DDS dimensions:              {dict(dds_sizes.most_common(10))}")
    print(f"PIL decoded modes:           {dict(dds_modes)}")
    print(f"Pillow decode success:       {pil_ok} / {len(dds_files)} (failures: {len(pil_fail)})")
    print(f"PNG conversion smoke test:   {png_test_ok} / 5 verified PNG headers")
    if pil_fail:
        for rel, err in pil_fail[:10]:
            print(f"  PIL FAIL {rel}: {err}")

    # 2. Sound assets
    sound_dir = os.path.join(ref_data, "Sound")
    all_sound = sorted(glob.glob(os.path.join(sound_dir, "**", "*"), recursive=True))
    sound_files = [p for p in all_sound if os.path.isfile(p)]
    sext_counts = Counter(os.path.splitext(p)[1].lower() for p in sound_files)

    print(f"\n=== Sound Assets ({sound_dir}) ===")
    print(f"Total files: {len(sound_files)} | By extension: {dict(sext_counts)}")

    wav_specs = Counter()
    wav_dirs = Counter()
    wav_errors = []
    total_dur = 0.0
    min_dur = float("inf")
    max_dur = 0.0
    total_bytes = 0

    for p in sound_files:
        total_bytes += os.path.getsize(p)
        wav_dirs[os.path.relpath(os.path.dirname(p), sound_dir)] += 1
        try:
            with wave.open(p, "rb") as w:
                ch = w.getnchannels()
                sr = w.getframerate()
                sw = w.getsampwidth() * 8
                nf = w.getnframes()
                ct = w.getcomptype()
                dur = nf / sr if sr > 0 else 0.0
                wav_specs[(sr, ch, sw, ct)] += 1
                total_dur += dur
                min_dur = min(min_dur, dur)
                max_dur = max(max_dur, dur)
        except Exception as e:
            # Check RIFF/format tag in case it's non-PCM WAV (e.g. ADPCM / IEEE float)
            with open(p, "rb") as f:
                hdr = f.read(64)
            wav_errors.append((os.path.relpath(p, sound_dir), str(e), hdr[:16]))

    print(f"Total size:                  {total_bytes / (1024*1024):.2f} MB")
    print(f"WAV specs (Hz, ch, bits, comp): {dict(wav_specs)}")
    print(f"Duration:                    total={total_dur:.1f}s, min={min_dur:.2f}s, max={max_dur:.2f}s")
    print(f"Subdirectories ({len(wav_dirs)}):")
    for d, cnt in wav_dirs.most_common():
        print(f"  {cnt:3d} files  {d}")
    if wav_errors:
        print(f"WAV read errors ({len(wav_errors)}):")
        for rel, err, hdr in wav_errors[:10]:
            print(f"  {rel}: {err} hdr={hdr!r}")


def main() -> None:
    ap = argparse.ArgumentParser(description="Inspect OStimNG HKX, DDS, and WAV assets")
    ap.add_argument("--file", help="Inspect a single .hkx file in detail")
    ap.add_argument("--scan-all", action="store_true", help="Scan & decode-verify all .hkx files")
    ap.add_argument("--inspect-assets", action="store_true", help="Inspect DDS icons and WAV sounds")
    ap.add_argument("--ref-data", required=True, help="Path to _ref/OStimNG/data")
    args = ap.parse_args()

    if not (args.file or args.scan_all or args.inspect_assets):
        ap.print_help()
        sys.exit(1)

    if args.file:
        cmd_inspect_file(args.file)
    if args.scan_all:
        cmd_scan_all(args.ref_data)
    if args.inspect_assets:
        cmd_inspect_assets(args.ref_data)


if __name__ == "__main__":
    main()
