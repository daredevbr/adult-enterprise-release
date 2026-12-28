# SPDX-License-Identifier: GPL-3.0-only
# charleskleinman/OStimGTA a5c8b03f and baf15f5f, tools/convert_sims4_ww.py, see LICENSE.
# Adult Enterprise 2026-12-27: bounded decoding and strict channel validation, no package IO.
# AE-OSTIM57: per-actor root yaw, compact S3CLIP channels and scaled type 21.
"""Decodificação S3CLIP e adaptação do esqueleto humano adulto ao OANM."""
from __future__ import annotations

from dataclasses import dataclass, field
import math
import struct
from typing import Any, Dict, List, Optional, Tuple

import numpy as np

from tools.ae_catalog.clips import check
from . import oanim_writer as ow
from . import ostim_retarget as rt

# Pure SO(3) basis change: Sims 4 (+X Left, +Y Up, +Z Forward) -> OStimGTA (+X Right, +Y Forward, +Z Up)
C_S4_TO_OSTIM = np.array(
    [
        [-1.0, 0.0, 0.0],
        [ 0.0, 0.0, 1.0],
        [ 0.0, 1.0, 0.0],
    ],
    dtype=np.float64,
)
Q_S4_TO_OSTIM = rt.rotmats_to_quats(C_S4_TO_OSTIM)

# Sims 4 neutral standing rest orientations for torso/neck/clavicle differ significantly from
# Skyrim's OStim1PStandingM_0.hkx (`M_SKY_BIND`):
#   - Spine0/Spine1/Spine2: Sims 4 rest spine curves +18.4° / +16.8° / -6.6° vs Skyrim
#   - Neck:                 Sims 4 rest b__Neck__ pitches +35.6° forward vs Skyrim +14.6° (+21.0° diff)
#   - L/R Clavicle:         Sims 4 rest clavicles are horizontal (±1,0,0) vs Skyrim (-0.803,-0.540,-0.252) (36.6° diff)
# Using M_S4_REST_OVERRIDES for these 6 posture slots ensures neutral standing maps to qDelta=identity
# in GTA VI (no permanently hunched shoulders or +21° forward-collapsed neck), while limbs keep
# M_SKY_BIND so world-space limb directions and hand/foot contacts remain exact.
_FWD_O = np.array([0.0, 1.0, 0.0], dtype=np.float64)
_S4_BIND_OVERRIDES: Dict[int, np.ndarray] = {
    rt.SLOT_SPINE0:     rt.two_vec_frame(np.array([0.0, +0.105, +0.994]), _FWD_O).T,
    rt.SLOT_SPINE1:     rt.two_vec_frame(np.array([0.0, +0.206, +0.979]), _FWD_O).T,
    rt.SLOT_SPINE2:     rt.two_vec_frame(np.array([0.0, -0.018, +1.000]), _FWD_O).T,
    rt.SLOT_NECK:       rt.two_vec_frame(np.array([0.0, +0.582, +0.813]), _FWD_O).T,
    rt.SLOT_L_CLAVICLE: rt.two_vec_frame(np.array([-1.0, 0.0, 0.0]), _FWD_O).T,
    rt.SLOT_R_CLAVICLE: rt.two_vec_frame(np.array([+1.0, 0.0, 0.0]), _FWD_O).T,
}
Q_SKY_BIND_INV: Dict[int, np.ndarray] = {
    sid: rt.rotmats_to_quats(_S4_BIND_OVERRIDES.get(sid, mat_t))
    for sid, mat_t in rt.M_SKY_BIND_T.items()
}


def fnv32(name: str) -> int:
    """Sims 4 FNV-1 32-bit hash (lowercase ASCII, multiply then XOR)."""
    h = 0x811C9DC5
    for b in name.lower().encode("ascii"):
        h = ((h * 0x01000193) ^ b) & 0xFFFFFFFF
    return h


# ---------------------------------------------------------------------------
# Sims 4 Adult Humanoid Skeleton Tree & Canonical 56-Slot Mapping
# ---------------------------------------------------------------------------

S4_BONE_PARENTS: Dict[str, Optional[str]] = {
    "b__ROOT__": None,
    "b__ROOT_bind__": "b__ROOT__",
    "b__Pelvis__": "b__ROOT_bind__",
    "b__Spine0__": "b__ROOT_bind__",
    "b__Spine1__": "b__Spine0__",
    "b__Spine2__": "b__Spine1__",
    "b__Neck__": "b__Spine2__",
    "b__Head__": "b__Neck__",
    "b__L_Clavicle__": "b__Spine2__",
    "b__L_UpperArm__": "b__L_Clavicle__",
    "b__L_Forearm__": "b__L_UpperArm__",
    "b__L_Hand__": "b__L_Forearm__",
    "b__R_Clavicle__": "b__Spine2__",
    "b__R_UpperArm__": "b__R_Clavicle__",
    "b__R_Forearm__": "b__R_UpperArm__",
    "b__R_Hand__": "b__R_Forearm__",
    "b__L_Thigh__": "b__Pelvis__",
    "b__L_Calf__": "b__L_Thigh__",
    "b__L_Foot__": "b__L_Calf__",
    "b__L_Toe__": "b__L_Foot__",
    "b__R_Thigh__": "b__Pelvis__",
    "b__R_Calf__": "b__R_Thigh__",
    "b__R_Foot__": "b__R_Calf__",
    "b__R_Toe__": "b__R_Foot__",
    # Breasts & Butt (slots 52..55)
    "b__CAS_L_Breast__": "b__Spine2__",
    "b__CAS_R_Breast__": "b__Spine2__",
    "b__L_Butt__": "b__Pelvis__",
    "b__R_Butt__": "b__Pelvis__",
}

for _side in ("L", "R"):
    for _fg in ("Thumb", "Index", "Mid", "Ring", "Pinky"):
        S4_BONE_PARENTS[f"b__{_side}_{_fg}0__"] = f"b__{_side}_Hand__"
        S4_BONE_PARENTS[f"b__{_side}_{_fg}1__"] = f"b__{_side}_{_fg}0__"
        S4_BONE_PARENTS[f"b__{_side}_{_fg}2__"] = f"b__{_side}_{_fg}1__"

# Canonical 56-slot mapping: (slot_id, s4_bone_name)
S4_SLOT_BONES: List[Tuple[int, str]] = [
    (0, "b__Pelvis__"),
    (1, "b__Spine0__"),
    (2, "b__Spine1__"),
    (3, "b__Spine2__"),
    (4, "b__Neck__"),
    (5, "b__Head__"),
    (6, "b__L_Clavicle__"),
    (7, "b__L_UpperArm__"),
    (8, "b__L_Forearm__"),
    (9, "b__L_Hand__"),
    (10, "b__R_Clavicle__"),
    (11, "b__R_UpperArm__"),
    (12, "b__R_Forearm__"),
    (13, "b__R_Hand__"),
    (14, "b__L_Thigh__"),
    (15, "b__L_Calf__"),
    (16, "b__L_Foot__"),
    (17, "b__L_Toe__"),
    (18, "b__R_Thigh__"),
    (19, "b__R_Calf__"),
    (20, "b__R_Foot__"),
    (21, "b__R_Toe__"),
]
# 22..36 Left fingers, 37..51 Right fingers
_slot_cursor = 22
for _side in ("L", "R"):
    for _fg in ("Thumb", "Index", "Mid", "Ring", "Pinky"):
        for _ji in range(3):
            S4_SLOT_BONES.append((_slot_cursor, f"b__{_side}_{_fg}{_ji}__"))
            _slot_cursor += 1
# 52..55 XPMSSE extras
S4_SLOT_BONES.extend([
    (52, "b__CAS_L_Breast__"),
    (53, "b__CAS_R_Breast__"),
    (54, "b__L_Butt__"),
    (55, "b__R_Butt__"),
])

S4_HASH_TO_BONE: Dict[int, str] = {fnv32(b): b for b in S4_BONE_PARENTS}


def _build_s4_topo_order() -> List[str]:
    order: List[str] = []
    visited: set[str] = set()

    def visit(b: str) -> None:
        if b in visited:
            return
        par = S4_BONE_PARENTS[b]
        if par is not None:
            visit(par)
        visited.add(b)
        order.append(b)

    for b in S4_BONE_PARENTS:
        visit(b)
    return order


S4_TOPO_ORDER: List[str] = _build_s4_topo_order()

# ---------------------------------------------------------------------------
# Sims 4 ClipResource (0x6B20C4F3) + S3CLIP (`_pilC3S_`) Decoder
# ---------------------------------------------------------------------------

@dataclass
class S4Clip:
    duration: float
    initial_offset_q: np.ndarray  # (4,) xyzw
    initial_offset_t: np.ndarray  # (3,)
    # bone_name -> (times (K,), values (K, 3) or (K, 4))
    pos_tracks: Dict[str, Tuple[np.ndarray, np.ndarray]] = field(default_factory=dict)
    rot_tracks: Dict[str, Tuple[np.ndarray, np.ndarray]] = field(default_factory=dict)


_DT_S3_10BIT = np.dtype([("t", "<u2"), ("f", "<u2"), ("p", "<u4")])
_DT_S3_12BIT = np.dtype([("t", "<u2"), ("f", "<u2"), ("u", "<u2", (4,))])
# O espaço de alinhamento, quando existe, entra no passo entre quadros.
_DT_S3_VECTOR = {
    kind: np.dtype([("t", "<u2"), ("f", "<u2"), ("values", "<u2" if kind <= 4 else "u1", (count,))])
    for count in range(1, 5) for kind in (count, count + 4)
}
_SIGN_BITS: Dict[int, np.ndarray] = {
    k: np.array([1 << i for i in range(k)], dtype=np.uint16)[None, :]
    for k in (1, 2, 3, 4)
}
_CONST_TIME_0 = np.array([0.0], dtype=np.float64)
_CONST_ZERO = {n: np.zeros((1, n), dtype=np.float64) for n in (1, 2, 3, 4)}
_CONST_ONE = {n: np.ones((1, n), dtype=np.float64) for n in (1, 2, 3, 4)}
_CONST_QID = np.array([[0.0, 0.0, 0.0, 1.0]], dtype=np.float64)


def _decode_s3clip_channel(
    buf: bytes,
    s3_off: int,
    data_off: int,
    offset_v: float,
    scale_v: float,
    num_frames: int,
    ctype: int,
    palette: np.ndarray,
    tick_length: float,
    *,
    span: Optional[int] = None,
) -> Optional[Tuple[np.ndarray, np.ndarray]]:
    """Decode one S3CLIP channel into (times_sec, values_array)."""
    # Constant channel types (width = 0)
    if ctype in (9, 10, 11, 12):  # F1..F4_Zero
        return _CONST_TIME_0, _CONST_ZERO[ctype - 8]
    if ctype in (13, 14, 15, 16):  # F1..F4_One
        return _CONST_TIME_0, _CONST_ONE[ctype - 12]
    if ctype == 17:  # F4_QuaternionIdentity
        return _CONST_TIME_0, _CONST_QID

    if num_frames <= 0:
        return None

    pos = s3_off + data_off
    if span is None:
        span = len(buf) - pos
    check(0 <= pos < len(buf) and 0 < span <= len(buf) - pos, "invalid_channels")

    if ctype in _DT_S3_VECTOR:
        dtype = _DT_S3_VECTOR[ctype]
        # Só reconhecer quadros compactos se preencherem o canal inteiro.
        stride = dtype.itemsize
        if num_frames * stride != span:
            stride = (stride + 3) & ~3
        check(num_frames * stride <= span, "invalid_channels")
        raw_arr = np.ndarray((num_frames,), dtype=dtype, buffer=buf, offset=pos, strides=(stride,))
        times = raw_arr["t"].astype(np.float64) * tick_length
        values = raw_arr["values"]
        if ctype <= 4:
            check(np.all(values < len(palette)), "invalid_palette")
            u = palette[values].astype(np.float64)
        else:
            u = values.astype(np.float64) * (1.0 / 255.0)
        fl = raw_arr["f"][:, None]
        u = np.where((fl & _SIGN_BITS[u.shape[1]]) != 0, -u, u) * scale_v + offset_v
        return times, u

    if ctype not in (18, 19, 20, 21):
        return None
    width = _DT_S3_12BIT.itemsize if ctype == 20 else _DT_S3_10BIT.itemsize
    check(num_frames * width <= span, "invalid_channels")

    # 10-bit packed F3_HighPrecisionNormalized (ctype=18)
    if ctype == 18:
        raw_arr = np.frombuffer(buf, dtype=_DT_S3_10BIT, count=num_frames, offset=pos)
        times = raw_arr["t"].astype(np.float64) * tick_length
        fl = raw_arr["f"]
        pk = raw_arr["p"]
        inv1023 = 1.0 / 1023.0
        u0 = (pk & 0x3FF).astype(np.float64) * inv1023
        u1 = ((pk >> 10) & 0x3FF).astype(np.float64) * inv1023
        u2 = ((pk >> 20) & 0x3FF).astype(np.float64) * inv1023
        u0 = np.where((fl & 1) != 0, -u0, u0) * scale_v + offset_v
        u1 = np.where((fl & 2) != 0, -u1, u1) * scale_v + offset_v
        u2 = np.where((fl & 4) != 0, -u2, u2) * scale_v + offset_v
        return times, np.stack([u0, u1, u2], axis=-1)

    # 10-bit packed quaternions: ctype=19 (F4_HighPrecisionNormalized_Quaternion) & ctype=21 (F3_HighPrecisionNormalized_Quaternion)
    if ctype in (19, 21):
        raw_arr = np.frombuffer(buf, dtype=_DT_S3_10BIT, count=num_frames, offset=pos)
        times = raw_arr["t"].astype(np.float64) * tick_length
        fl = raw_arr["f"]
        pk = raw_arr["p"]
        inv1023 = 1.0 / 1023.0
        u0 = (pk & 0x3FF).astype(np.float64) * inv1023
        u1 = ((pk >> 10) & 0x3FF).astype(np.float64) * inv1023
        u2 = ((pk >> 20) & 0x3FF).astype(np.float64) * inv1023
        u0 = np.where((fl & 1) != 0, -u0, u0)
        u1 = np.where((fl & 2) != 0, -u1, u1)
        u2 = np.where((fl & 4) != 0, -u2, u2)
        # No tipo 21, escala nula ou a transformação identidade mantêm os valores assinados.
        if ctype == 19 or (abs(scale_v) > 1e-6 and (abs(scale_v - 1.) > 1e-6 or abs(offset_v) > 1e-6)):
            u0 = u0 * scale_v + offset_v
            u1 = u1 * scale_v + offset_v
            u2 = u2 * scale_v + offset_v
        w = np.sqrt(np.maximum(0.0, 1.0 - (u0 * u0 + u1 * u1 + u2 * u2)))
        w = np.where((fl & 8) != 0, -w, w)
        return times, ow.normalize_quats(np.stack([u0, u1, u2, w], axis=-1))

    # 12-bit stored in 4x u16: ctype=20 (F4_SuperHighPrecision_Quaternion)
    if ctype == 20:
        raw_arr = np.frombuffer(buf, dtype=_DT_S3_12BIT, count=num_frames, offset=pos)
        times = raw_arr["t"].astype(np.float64) * tick_length
        fl = raw_arr["f"][:, None]
        u = raw_arr["u"].astype(np.float64) * (1.0 / 4095.0)
        u = np.where((fl & _SIGN_BITS[4]) != 0, -u, u) * scale_v + offset_v
        return times, ow.normalize_quats(u)

    return None


def clip_name(payload: bytes) -> str:
    start = payload.find(b"_pilC3S_")
    check(40 <= start <= len(payload) - 48, "invalid_clip")
    offset, = struct.unpack_from("<I", payload, start + 40)
    check(offset >= 48, "invalid_clip")
    name = start + offset
    end = payload.find(b"\0", name, name + 513)
    check(name < end, "invalid_clip")
    return payload[name:end].decode("utf-8")


def _channel_spans(payload, s3, headers, channels, palette_offset, palette_size, name, source):
    """Limitar cada leitura pela próxima região física, inclusive de ossos não utilizados."""
    size = len(payload) - s3
    strings = {name, source} if source else {name}
    starts = [channels, *strings]
    if palette_size:
        starts.append(palette_offset)
    starts.extend(offset for offset, _, _, _, n, kind, _ in headers if n and not 9 <= kind <= 17)
    check(all(48 <= start < size for start in starts) and len(starts) == len(set(starts)),
          "invalid_channels")
    starts.sort()
    starts.append(size)
    spans = {a: b - a for a, b in zip(starts, starts[1:])}
    check(spans[channels] >= 20 * len(headers), "invalid_channels")
    check(not palette_size or spans[palette_offset] >= 4 * palette_size, "invalid_palette")
    for offset in strings:
        start = s3 + offset
        check(payload.find(b"\0", start, start + spans[offset]) >= start, "invalid_clip")
    return spans


def decode(payload: bytes) -> S4Clip:
    """Só decodificar recursos referenciados. Validar canais antes de reamostrar."""
    s3 = payload.find(b"_pilC3S_")
    check(40 <= s3 <= len(payload) - 48, "invalid_clip")
    _, _, duration = struct.unpack_from("<IIf", payload)
    iq = np.array(struct.unpack_from("<4f", payload, 12))
    it = np.array(struct.unpack_from("<3f", payload, 28))
    check(np.isfinite(iq).all() and np.isfinite(it).all(), "invalid_sample")
    iq = ow.normalize_quats(iq)
    (_, _, _, tick, ticks, _, count, palette_size, channels, palette_offset,
     name, source) = struct.unpack_from("<8sIIfHH6I", payload, s3)
    check(0 < tick <= 1 and 0 < duration and math.isfinite(duration)
          and 1 <= round(duration * 30) < 3600, "invalid_duration")
    check(0 < ticks and 0 < count <= 1024 and 48 <= channels <= len(payload) - s3 - 20 * count,
          "invalid_channels")
    check(palette_size <= 65536 and (not palette_size or
          48 <= palette_offset <= len(payload) - s3 - 4 * palette_size), "invalid_palette")
    headers = [struct.unpack_from("<IIffHBB", payload, s3 + channels + i * 20) for i in range(count)]
    spans = _channel_spans(payload, s3, headers, channels, palette_offset, palette_size, name, source)
    palette = np.frombuffer(payload, dtype="<f4", count=palette_size,
                            offset=s3 + palette_offset if palette_size else 0)
    check(np.isfinite(palette).all(), "invalid_palette")
    clip = S4Clip(duration, iq, it)
    keys = 0
    for offset, target, bias, scale, n, kind, sub in headers:
        bone = S4_HASH_TO_BONE.get(target)
        if not bone or sub not in (1, 2):
            continue
        keys += n
        check(keys <= 500000 and math.isfinite(bias) and math.isfinite(scale), "invalid_channels")
        tracks = clip.pos_tracks if sub == 1 else clip.rot_tracks
        check(bone not in tracks, "duplicate_channel")
        values = _decode_s3clip_channel(payload, s3, offset, bias, scale, n, kind, palette, tick,
                                        span=spans.get(offset))
        check(values is not None, "unsupported_channel")
        times, samples = values
        check(samples.shape[1] == sub + 2 and np.isfinite(samples).all()
              and times[-1] <= tick * ticks and (np.diff(times) > 0).all(), "invalid_sample")
        tracks[bone] = times, samples if sub == 1 else ow.normalize_quats(samples)
    check(clip.rot_tracks, "no_rotations")
    return clip


def evaluate_s4_clip_to_ostim(
    clip: S4Clip,
    sample_times: np.ndarray,
    *,
    facing_deg: float = 0.,
) -> Dict[str, Any]:
    """Evaluate a Sims 4 S4Clip at uniform `sample_times` into OStimGTA character space.

    Returns dict with:
      pelvis_pos:     (F, 3) anatomical hip midpoint in OStim meters (+X Right, +Y Fwd, +Z Up)
      support_pts:    (F, 6, 3) feet/toes/knees in OStim meters (for group floor alignment)
      q_deltas:       (F, num_bones, 4) canonical Skyrim bind-relative world deltas
      slot_ids:       List[int] (52 or 56 slots)
    """
    F = len(sample_times)

    # 1. Resample all available bone local tracks onto uniform sample_times
    lpos: Dict[str, np.ndarray] = {}
    lrot: Dict[str, np.ndarray] = {}
    for b in S4_TOPO_ORDER:
        if b in clip.pos_tracks:
            kt, kv = clip.pos_tracks[b]
            lpos[b] = rt.resample_vec3_track(kt, kv, sample_times)
        else:
            lpos[b] = np.zeros((F, 3), dtype=np.float64)
        if b in clip.rot_tracks:
            kt, kq = clip.rot_tracks[b]
            lrot[b] = rt.resample_quat_track(kt, kq, sample_times)
        else:
            q_id = np.zeros((F, 4), dtype=np.float64)
            q_id[:, 3] = 1.0
            lrot[b] = q_id

    # Apply ClipResource initial offset to b__ROOT__ if present
    if np.linalg.norm(clip.initial_offset_t) > 1e-6:
        lpos["b__ROOT__"] = lpos["b__ROOT__"] + clip.initial_offset_t[None, :]
    if abs(float(clip.initial_offset_q[3])) < 0.999999:
        lrot["b__ROOT__"] = rt.qmul(
            np.broadcast_to(clip.initial_offset_q, (F, 4)),
            lrot["b__ROOT__"],
        )

    # O giro é em torno do +Y de Sims, já com a transformação inicial do clipe.
    # O catálogo recebe a trilha pronta, sem um segundo giro no ator.
    yaw = math.remainder(facing_deg, 360.)
    if yaw:
        half = math.radians(yaw) * .5
        rotation = np.broadcast_to([0., math.sin(half), 0., math.cos(half)], (F, 4))
        lrot["b__ROOT__"] = rt.qmul(rotation, lrot["b__ROOT__"])
        lpos["b__ROOT__"] = rt.qrot(rotation, lpos["b__ROOT__"])

    # 2. Vectorized FK in Sims 4 space (unit * unit stays unit; final q_d is normalized below)
    wpos_s4: Dict[str, np.ndarray] = {}
    wrot_s4: Dict[str, np.ndarray] = {}
    for b in S4_TOPO_ORDER:
        par = S4_BONE_PARENTS[b]
        if par is None:
            wpos_s4[b] = lpos[b]
            wrot_s4[b] = lrot[b]
        else:
            wpos_s4[b] = wpos_s4[par] + rt.qrot(wrot_s4[par], lpos[b])
            wrot_s4[b] = rt.qmul(wrot_s4[par], lrot[b])

    # 3. Convert positions & orientations to OStimGTA space (+X Right, +Y Forward, +Z Up)
    wpos_o = {b: p @ C_S4_TO_OSTIM.T for b, p in wpos_s4.items()}

    # Use anatomical hip-joint midpoint as pelvis rootPos (matches Skyrim PELVIS within ~1 cm!)
    if "b__L_Thigh__" in clip.pos_tracks and "b__R_Thigh__" in clip.pos_tracks:
        pelvis_pos = 0.5 * (wpos_o["b__L_Thigh__"] + wpos_o["b__R_Thigh__"])
    else:
        pelvis_pos = wpos_o["b__Pelvis__"].copy()

    # Lowest anatomical support points for floor alignment
    support_bones = [
        b for b in ("b__L_Toe__", "b__R_Toe__", "b__L_Foot__", "b__R_Foot__", "b__L_Calf__", "b__R_Calf__", "b__Pelvis__")
        if b in wpos_o
    ]
    support_pts = np.stack([wpos_o[b] for b in support_bones], axis=1)  # (F, K, 3)

    # Include slots 52..55 only when breast & butt bones are actually animated in the clip
    has_extras = all(
        b in clip.rot_tracks for b in ("b__CAS_L_Breast__", "b__CAS_R_Breast__", "b__L_Butt__", "b__R_Butt__")
    )
    active_slots = S4_SLOT_BONES if has_extras else S4_SLOT_BONES[:52]
    slot_ids = [sid for sid, _ in active_slots]

    # 4. Exact canonical Skyrim bind-pose delta per slot via pure SO(3) quaternion multiply:
    #    R_delta = C_S4_TO_OSTIM @ R_world_s4(t) @ M_SKY_BIND[slot]^T
    #    <=> q_delta = Q_S4_TO_OSTIM * wrot_s4 * Q_SKY_BIND_INV[slot]
    wrot_stack = np.stack([wrot_s4[bname] for _sid, bname in active_slots], axis=1)  # (F, B, 4)
    q_bind_inv_stack = np.stack([Q_SKY_BIND_INV[sid] for sid, _bname in active_slots], axis=0)  # (B, 4)
    q_o = rt.qmul(Q_S4_TO_OSTIM[None, None, :], wrot_stack)
    q_deltas = ow.enforce_hemisphere_continuity(
        ow.normalize_quats(rt.qmul(q_o, q_bind_inv_stack[None, :, :]))
    )

    return {
        "pelvis_pos": pelvis_pos,
        "support_pts": support_pts,
        "q_deltas": q_deltas,
        "slot_ids": slot_ids,
    }
