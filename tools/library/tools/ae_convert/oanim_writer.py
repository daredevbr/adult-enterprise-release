# SPDX-License-Identifier: GPL-3.0-only
# charleskleinman/OStimGTA a5c8b03f, tools/oanim_writer.py, see LICENSE.
# Adult Enterprise 2026-12-27: exclusive creation, no event synthesis, validated by ae_catalog.
"""Binary .oanim v2 writer for AE.

Binary layout (little-endian, matches `src/oanim.h` verbatim):
  1. OAnimHeader (48 bytes): `<4sIIffIHHf4I`
       magic ("OANM"), version (2), flags, duration, fps, numFrames,
       numBones (52 or 56), numAnnotations, skyPelvisHeight, reserved[4] = 0
  2. Bone slot table: `<{numBones}I` (uint32 slot IDs, slot[0] == 0 PELVIS)
  3. Packed frames (`numFrames` records, each `40 + 8*numBones` bytes):
       rootPos[3] (float32, meters, +X right, +Y forward, +Z up)
       rootRotDelta[4] (float32, xyzw unit quaternion, hemisphere continuous)
       spine0Off[3] (float32, meters, pelvis -> spine0 in character space)
       qDelta[numBones, 4] (int16, xyzw unit quaternion * 32767)
  4. Annotations (`numAnnotations` records, sorted by time ascending):
       time (float32), textLen (uint16), utf8[textLen]
"""

from __future__ import annotations

import struct
from typing import Dict

import numpy as np

OANIM_MAGIC = b"OANM"
OANIM_VERSION = 2
OANIM_FLAG_HAS_ROOT_POS = 1 << 0
OANIM_FLAG_LOOPING = 1 << 1
OANIM_TARGET_FPS = 30.0

_FRAME_DTYPES: Dict[int, np.dtype] = {
    nb: np.dtype(
        [
            ("rootPos", "<f4", (3,)),
            ("rootRotDelta", "<f4", (4,)),
            ("spine0Off", "<f4", (3,)),
            ("qDelta", "<i2", (nb, 4)),
        ]
    )
    for nb in (52, 56)
}


def normalize_quats(q: np.ndarray) -> np.ndarray:
    """Normalize xyzw quaternion array along the last axis; zero quats become identity."""
    q = np.asarray(q, dtype=np.float64)
    n2 = np.sum(q * q, axis=-1, keepdims=True)
    zero_mask = n2 <= 1e-24
    safe_n = np.sqrt(np.where(zero_mask, 1.0, n2))
    out = q / safe_n
    if zero_mask.any():
        out = out.copy()
        out[zero_mask[..., 0]] = (0.0, 0.0, 0.0, 1.0)
    return out


def enforce_hemisphere_continuity(q: np.ndarray) -> np.ndarray:
    """Flip consecutive frames along axis 0 so dot(q[t-1], q[t]) >= 0.

    Supports both (F, 4) and (F, ..., 4) arrays in a single vectorized pass.
    """
    out = np.array(q, dtype=np.float64, copy=True)
    if out.shape[0] <= 1:
        return out
    dots = np.sum(out[:-1] * out[1:], axis=-1)
    flips = (np.cumsum(dots < 0.0, axis=0) & 1).astype(bool)
    if flips.any():
        out[1:][flips] *= -1.0
    return out


def quantize_quats_i16(q: np.ndarray) -> np.ndarray:
    """Quantize unit xyzw quaternions (F, B, 4) to int16 with per-bone hemisphere continuity."""
    q_arr = np.asarray(q, dtype=np.float64)
    if q_arr.ndim != 3 or q_arr.shape[2] != 4:
        raise ValueError(f"Expected q_deltas shape (F, B, 4), got {q_arr.shape}")
    qb = enforce_hemisphere_continuity(normalize_quats(q_arr))
    return np.clip(np.rint(qb * 32767.0), -32767, 32767).astype(np.int16)


def write_oanim_v2(path, root_pos, root_rot_delta, spine0_off, q_deltas, slot_ids,
                   duration, is_looping, sky_pelvis_height_m):
    """Only emit measured transforms. Never synthesize playback events."""
    bones = len(slot_ids)
    frames = len(root_pos)
    if bones not in _FRAME_DTYPES or list(slot_ids) != list(range(bones)):
        raise ValueError("invalid_slots")
    if (root_pos.shape != (frames, 3) or root_rot_delta.shape != (frames, 4)
            or spine0_off.shape != (frames, 3) or q_deltas.shape != (frames, bones, 4)
            or not all(np.isfinite(x).all() for x in
                       (root_pos, root_rot_delta, spine0_off, q_deltas))):
        raise ValueError("invalid_sample")
    flags = OANIM_FLAG_HAS_ROOT_POS | (OANIM_FLAG_LOOPING if is_looping else 0)
    samples = np.empty(frames, dtype=_FRAME_DTYPES[bones])
    samples["rootPos"] = root_pos
    samples["rootRotDelta"] = enforce_hemisphere_continuity(normalize_quats(root_rot_delta))
    samples["spine0Off"] = spine0_off
    samples["qDelta"] = quantize_quats_i16(q_deltas)
    with path.open("xb") as stream:
        stream.write(struct.pack("<4sIIffIHHf4I", OANIM_MAGIC, OANIM_VERSION, flags,
                                 duration, OANIM_TARGET_FPS, frames, bones, 0,
                                 sky_pelvis_height_m, 0, 0, 0, 0))
        stream.write(struct.pack(f"<{bones}I", *slot_ids))
        stream.write(samples.tobytes())
