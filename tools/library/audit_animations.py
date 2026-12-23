# SPDX-License-Identifier: GPL-3.0-only
# Adapted for Adult Enterprise on 2026-12-23 from OStimGTA. See NOTICE.md.
"""The subset of runtime contact math needed to bake lookup tables."""
import math
import os
import struct
import numpy as np

SLOT_PELVIS     = 0

SLOT_SPINE0     = 1

SLOT_SPINE1     = 2

SLOT_SPINE2     = 3

SLOT_NECK       = 4

SLOT_HEAD       = 5

SLOT_L_CLAVICLE = 6

SLOT_L_UPPERARM = 7

SLOT_L_FOREARM  = 8

SLOT_L_HAND     = 9

SLOT_R_CLAVICLE = 10

SLOT_R_UPPERARM = 11

SLOT_R_FOREARM  = 12

SLOT_R_HAND     = 13

SLOT_L_THIGH    = 14

SLOT_L_CALF     = 15

SLOT_L_FOOT     = 16

SLOT_L_TOE0     = 17

SLOT_R_THIGH    = 18

SLOT_R_CALF     = 19

SLOT_R_FOOT     = 20

SLOT_R_TOE0     = 21

CJOINT_L_PALM   = 22

CJOINT_R_PALM   = 23

CJOINT_HEAD_TOP = 24

K_CONTACT_JOINTS = 25

K_SKY_REST_OFF = np.array([
    [ 0.000000,  0.000000,  0.000000],  # 0:  PELVIS
    [-0.000045, -0.074837, +0.054192],  # 1:  SPINE0
    [-0.000099, -0.026777, +0.122080],  # 2:  SPINE1
    [-0.000146, -0.012198, +0.140387],  # 3:  SPINE2
    [-0.000359, +0.030540, +0.313366],  # 4:  NECK
    [-0.000199, +0.026671, +0.102187],  # 5:  HEAD
    [-0.024400, +0.110375, +0.268554],  # 6:  L_CLAVICLE
    [-0.161111, -0.108310, -0.050631],  # 7:  L_UPPERARM
    [-0.066933, -0.038404, -0.316941],  # 8:  L_FOREARM
    [-0.051836, +0.104524, -0.197326],  # 9:  L_HAND
    [+0.024979, +0.110375, +0.268554],  # 10: R_CLAVICLE
    [+0.161111, -0.108310, -0.050631],  # 11: R_UPPERARM
    [+0.066933, -0.038404, -0.316941],  # 12: R_FOREARM
    [+0.051836, +0.104524, -0.197326],  # 13: R_HAND
    [-0.094500, +0.000056, +0.000392],  # 14: L_THIGH
    [-0.024726, +0.045234, -0.505884],  # 15: L_CALF
    [-0.039613, -0.076753, -0.389828],  # 16: L_FOOT
    [-0.009709, +0.125146, -0.086256],  # 17: L_TOE0
    [+0.094500, +0.000056, +0.000392],  # 18: R_THIGH
    [+0.024726, +0.045234, -0.505884],  # 19: R_CALF
    [+0.039613, -0.076753, -0.389828],  # 20: R_FOOT
    [+0.009709, +0.125146, -0.086256],  # 21: R_TOE0
    [-0.013988, +0.017136, -0.112784],  # 22: L_PALM
    [+0.013988, +0.017136, -0.112784],  # 23: R_PALM
    [ 0.000000,  0.000000, +0.140000],  # 24: HEAD_TOP
], dtype=np.float64)

K_SKY_PARENT = [
    -1,  0,  1,  2,  3,  4,
     3,  6,  7,  8,
     3, 10, 11, 12,
     0, 14, 15, 16,
     0, 18, 19, 20,
     9, 13,  5,
]

ID_Q = np.array([0., 0., 0., 1.], dtype=np.float64)

def qnorm(q):
    n = math.sqrt(float(q[0]*q[0] + q[1]*q[1] + q[2]*q[2] + q[3]*q[3]))
    if n < 1e-12:
        return ID_Q.copy()
    return q / n

def load_oanim(path):
    if not os.path.isfile(path):
        return None
    try:
        with open(path, "rb") as f:
            raw_hdr = f.read(48)
            if len(raw_hdr) < 48:
                return None
            hdr = struct.unpack("<4sIIffIHHf4I", raw_hdr)
            if hdr[0] != b"OANM":
                return None
            if hdr[1] not in (1, 2):
                return None
            nFrames, nBones, skyH = hdr[5], hdr[6], hdr[8]
            if nFrames <= 0 or nBones <= 0 or nBones > 128:
                return None
            slots = struct.unpack(f"<{nBones}I", f.read(nBones * 4))
            rpos = np.zeros((nFrames, 3), dtype=np.float64)
            rrot = np.zeros((nFrames, 4), dtype=np.float64)
            qdelta = np.zeros((nFrames, 22, 4), dtype=np.float64)
            qdelta[:, :, 3] = 1.0
            has_slot = np.zeros(22, dtype=bool)
            slot_indices = []
            for bi, s in enumerate(slots):
                if s < 22:
                    has_slot[s] = True
                    slot_indices.append((bi, s))
            # v2 adds spine0Off[3] (Spine0 minus Pelvis, char space, meters) before the bone quats
            spine0_off = np.zeros((nFrames, 3), dtype=np.float64) if hdr[1] >= 2 else None
            q_off = 28 if spine0_off is None else 40
            stride = q_off + nBones * 8
            buf = f.read(nFrames * stride)
            if len(buf) < nFrames * stride:
                return None
            for fi in range(nFrames):
                off = fi * stride
                rpos[fi] = struct.unpack_from("<3f", buf, off)
                rrot[fi] = qnorm(np.array(struct.unpack_from("<4f", buf, off + 12), dtype=np.float64))
                if spine0_off is not None:
                    spine0_off[fi] = struct.unpack_from("<3f", buf, off + 28)
                for bi, s in slot_indices:
                    qx, qy, qz, qw = struct.unpack_from("<4h", buf, off + q_off + bi * 8)
                    qdelta[fi, s] = qnorm(np.array([qx, qy, qz, qw], dtype=np.float64) / 32767.0)
        if not (np.all(np.isfinite(rpos)) and np.all(np.isfinite(rrot)) and np.all(np.isfinite(qdelta))):
            return None
        if spine0_off is not None and not np.all(np.isfinite(spine0_off)):
            return None
        return {
            "nFrames": nFrames, "dur": hdr[3], "fps": hdr[4], "skyH": skyH,
            "rpos": rpos, "rrot": rrot, "qdelta": qdelta, "has_slot": has_slot,
            "version": hdr[1], "spine0_off": spine0_off,
        }
    except (ValueError, OSError, struct.error, OverflowError):
        return None
