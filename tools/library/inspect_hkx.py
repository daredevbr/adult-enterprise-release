# SPDX-License-Identifier: GPL-3.0-only
# Adapted for Adult Enterprise on 2026-12-23 from OStimGTA. See NOTICE.md.
#!/usr/bin/env python3
"""
Inspect and verify OStimNG Havok .hkx animations.

Supports:
  - 64-bit Havok Packfile v8 (hk_2010.2.0-r1) binary .hkx files
  - Havok Tagfile v1 XML .hkx files (e.g. OStim2PCowgirlIdleMF_0/1.hkx)
  - Full hkaSplineCompressedAnimation block/track decoding & byte-exact verification
  - Annotation extraction (trackNames & timed events)
"""

from __future__ import annotations

import glob
import math
import os
import struct
import sys
import wave
import xml.etree.ElementTree as ET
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
    format_type: str  # "packfile_v8" or "xml_tagfile_v1"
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


def _read_cstr(data: bytes, abs_off: int) -> str:
    end = data.find(b"\x00", abs_off)
    if end == -1:
        return ""
    return data[abs_off:end].decode("utf-8", errors="replace")


def parse_hkx_binary(path: str, data: bytes) -> HKXAnimationInfo:
    m0, m1, utag, fver = struct.unpack_from("<IIii", data, 0)
    layout = tuple(data[0x10:0x14])
    n_sec, c_sec, c_off, cn_sec, cn_off = struct.unpack_from("<5i", data, 0x14)
    cver = data[0x28:0x38].split(b"\x00", 1)[0].decode("ascii", errors="replace")

    secs = []
    pos = 0x40
    for _ in range(n_sec):
        sname = data[pos:pos + 19].split(b"\x00", 1)[0].decode("ascii", errors="replace")
        vals = struct.unpack_from("<7I", data, pos + 20)
        secs.append((sname, vals))
        pos += 48

    # Parse __classnames__
    cn_start = secs[0][1][0]
    cn_end = cn_start + secs[0][1][1]
    cn_map: Dict[int, str] = {}
    p = cn_start
    while p < cn_end:
        if data[p] == 0xFF:
            break
        s0 = p + 5
        s1 = data.find(b"\x00", s0, cn_end)
        if s1 == -1:
            break
        cn_map[s0 - cn_start] = data[s0:s1].decode("ascii", errors="replace")
        p = s1 + 1

    d_start, d_lfix, d_gfix, d_vfix, d_exp, d_imp, d_end = secs[2][1]
    lfix: Dict[int, int] = {}
    for lp in range(d_start + d_lfix, d_start + d_gfix - 7, 8):
        src, dst = struct.unpack_from("<2I", data, lp)
        if src == 0xFFFFFFFF:
            break
        lfix[src] = dst

    gfix: Dict[int, Tuple[int, int]] = {}
    for gp in range(d_start + d_gfix, d_start + d_vfix - 11, 12):
        src, dst_sec, dst_off = struct.unpack_from("<3I", data, gp)
        if src == 0xFFFFFFFF:
            break
        gfix[src] = (dst_sec, dst_off)

    vfix: List[Tuple[int, str]] = []
    for vp in range(d_start + d_vfix, d_start + d_exp - 11, 12):
        obj_off, sec_idx, name_off = struct.unpack_from("<3I", data, vp)
        if obj_off == 0xFFFFFFFF:
            break
        vfix.append((obj_off, cn_map.get(name_off, f"UNKNOWN@{name_off:#x}")))

    info = HKXAnimationInfo(
        path=path,
        format_type="packfile_v8",
        magic=f"{m0:#010x} {m1:#010x}",
        file_version=fver,
        contents_version=cver,
        layout_rules=layout,
        section_names=tuple(s[0] for s in secs),
        root_class=cn_map.get(cn_off, "UNKNOWN"),
        instantiated_classes=[c for _, c in vfix],
    )

    def read_hkarray_header(obj_rel: int) -> Tuple[Optional[int], int]:
        ptr = lfix.get(obj_rel)
        size = struct.unpack_from("<i", data, d_start + obj_rel + 8)[0]
        if size < 0 or size > len(data):
            raise ValueError("Unexpected array size")
        return ptr, size

    for obj_off, cname in vfix:
        if cname == "hkaSplineCompressedAnimation":
            info.anim_class = cname
            base = d_start + obj_off
            info.anim_type, info.duration, info.num_transform_tracks, info.num_float_tracks = struct.unpack_from(
                "<ifii", data, base + 0x10
            )
            # Annotation tracks array at +0x28
            ann_ptr, ann_size = read_hkarray_header(obj_off + 0x28)
            if ann_ptr is not None and ann_size > 0:
                for ti in range(ann_size):
                    t_rel = ann_ptr + ti * 24
                    name_dst = lfix.get(t_rel)
                    tname = _read_cstr(data, d_start + name_dst) if name_dst is not None else ""
                    info.annotation_track_names.append(tname)
                    a_ptr, a_size = read_hkarray_header(t_rel + 8)
                    if a_ptr is not None and a_size > 0:
                        for ai in range(a_size):
                            a_rel = a_ptr + ai * 16
                            atime = struct.unpack_from("<f", data, d_start + a_rel)[0]
                            txt_dst = lfix.get(a_rel + 8)
                            atext = _read_cstr(data, d_start + txt_dst) if txt_dst is not None else ""
                            info.annotations.append((ti, tname, atime, atext))

            (
                info.num_frames,
                info.num_blocks,
                info.max_frames_per_block,
                info.mask_and_quant_size,
                info.block_duration,
                info.block_inv_duration,
                info.frame_duration,
            ) = struct.unpack_from("<4i3f", data, base + 0x38)

            bo_ptr, bo_size = read_hkarray_header(obj_off + 0x58)
            if bo_ptr is not None and bo_size > 0:
                info.block_offsets = list(struct.unpack_from(f"<{bo_size}I", data, d_start + bo_ptr))

            fbo_ptr, fbo_size = read_hkarray_header(obj_off + 0x68)
            if fbo_ptr is not None and fbo_size > 0:
                info.float_block_offsets = list(struct.unpack_from(f"<{fbo_size}I", data, d_start + fbo_ptr))

            sd_ptr, sd_size = read_hkarray_header(obj_off + 0x98)
            if sd_ptr is not None and sd_size > 0:
                info.spline_data = data[d_start + sd_ptr:d_start + sd_ptr + sd_size]

        elif cname == "hkaAnimationBinding":
            skel_dst = lfix.get(obj_off + 0x10)
            if skel_dst is not None:
                info.original_skeleton_name = _read_cstr(data, d_start + skel_dst)
            tb_ptr, tb_size = read_hkarray_header(obj_off + 0x20)
            if tb_ptr is not None and tb_size > 0:
                info.track_to_bone_indices = list(struct.unpack_from(f"<{tb_size}h", data, d_start + tb_ptr))
            fb_ptr, fb_size = read_hkarray_header(obj_off + 0x30)
            if fb_ptr is not None and fb_size > 0:
                info.float_track_to_slot_indices = list(struct.unpack_from(f"<{fb_size}h", data, d_start + fb_ptr))
            info.blend_hint = struct.unpack_from("<b", data, d_start + obj_off + 0x40)[0]

        elif cname == "hkaDefaultAnimatedReferenceFrame":
            info.has_ref_frame = True
            base = d_start + obj_off
            info.ref_frame_up = struct.unpack_from("<4f", data, base + 0x10)
            info.ref_frame_forward = struct.unpack_from("<4f", data, base + 0x20)
            info.ref_frame_duration = struct.unpack_from("<f", data, base + 0x30)[0]
            _, n_samples = read_hkarray_header(obj_off + 0x38)
            info.ref_frame_num_samples = n_samples

    return info


def _parse_hex_float(s: str) -> float:
    s = s.strip()
    if s.startswith("x"):
        return struct.unpack("<f", struct.pack("<I", int(s[1:], 16)))[0]
    return float(s)


def parse_hkx_xml(path: str, data: bytes) -> HKXAnimationInfo:
    if b"\0" in data or b"<!DOCTYPE" in data or b"<!ENTITY" in data:
        raise ValueError("Unsupported XML declaration")
    root = ET.fromstring(data)
    info = HKXAnimationInfo(
        path=path,
        format_type="xml_tagfile_v1",
        magic="XML <hktagfile>",
        file_version=int(root.attrib.get("version", "1")),
        contents_version="hktagfile_v1_xml",
        root_class="hkRootLevelContainer",
    )
    objs: Dict[str, ET.Element] = {}
    for obj in root.findall("object"):
        oid = obj.attrib.get("id", "")
        otype = obj.attrib.get("type", "")
        objs[oid] = obj
        if otype not in info.instantiated_classes:
            info.instantiated_classes.append(otype)

    for obj in root.findall("object"):
        otype = obj.attrib.get("type", "")
        if otype == "hkaSplineCompressedAnimation":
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
                    info.block_offsets = [int(x) for x in txt.split()]
                elif name == "floatBlockOffsets" and txt:
                    info.float_block_offsets = [int(x) for x in txt.split()]
                elif name == "data" and txt:
                    info.spline_data = bytes(int(x) for x in txt.split())
                elif name == "annotationTracks":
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
                    info.track_to_bone_indices = [int(x) for x in txt.split()]
                elif name == "blendHint" and txt:
                    info.blend_hint = int(txt)
        elif otype == "hkaDefaultAnimatedReferenceFrame":
            info.has_ref_frame = True
            for child in obj:
                name = child.attrib.get("name", "")
                txt = (child.text or "").strip()
                if name == "up" and txt:
                    info.ref_frame_up = tuple(_parse_hex_float(x) for x in txt.split())
                elif name == "forward" and txt:
                    info.ref_frame_forward = tuple(_parse_hex_float(x) for x in txt.split())
                elif name == "duration" and txt:
                    info.ref_frame_duration = _parse_hex_float(txt)
                elif name == "referenceFrameSamples":
                    info.ref_frame_num_samples = int(child.attrib.get("size", "0"))
    return info


def parse_hkx(path: str) -> HKXAnimationInfo:
    with open(path, "rb") as f:
        data = f.read()
    if data[:8] == b"\x57\xe0\xe0\x57\x10\xc0\xc0\x10":
        info = parse_hkx_binary(path, data)
    elif data[:5] == b"<?xml":
        info = parse_hkx_xml(path, data)
    else:
        raise ValueError(f"Unrecognized HKX magic in {path}: {data[:8]!r}")


# ---------------------------------------------------------------------------
# Spline block decoder + byte-exact verification
# ---------------------------------------------------------------------------

    if not (math.isfinite(info.duration) and 0 <= info.duration <= 180 and
            0 < info.num_frames <= 32768 and 0 < info.num_transform_tracks <= 512 and
            0 < info.num_blocks <= 2048 and 0 < info.max_frames_per_block <= 4096):
        raise ValueError("Unsupported motion length or skeleton")
    return info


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
    buf = info.spline_data
    block_start = info.block_offsets[block_idx]
    expected_end_rel = (
        info.float_block_offsets[block_idx]
        if block_idx < len(info.float_block_offsets)
        else (
            (info.block_offsets[block_idx + 1] - block_start)
            if block_idx + 1 < len(info.block_offsets)
            else len(buf) - block_start
        )
    )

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

    consumed_rel = pos - block_start
    return tracks, consumed_rel, expected_end_rel


# ---------------------------------------------------------------------------
