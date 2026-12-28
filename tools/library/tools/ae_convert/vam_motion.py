# SPDX-License-Identifier: GPL-3.0-only
"""Curvas, cinemática e adaptação de VaM à pose de referência do AE.

Adaptado de charleskleinman/OStimGTA, tools/convert_vam.py, v5.6.0.3,
a5c8b03f01d16504a4c322f2b6e1aed28500a3a0. AE, 27/12/2026.
Apenas matemática e leitura limitada de BVH. Exige canais válidos, tempos
finitos, hierarquia consistente e articulações reconhecidas.
"""
from __future__ import annotations

import io
import math
import re
from dataclasses import dataclass
from typing import Any, Dict, List, Optional, Sequence, Tuple

import numpy as np

from tools.ae_catalog.clips import check
from . import oanim_writer as ow
from . import ostim_retarget as rt


def number(value: Any) -> float:
    check(type(value) in (str, int, float), "invalid_sample")
    result = float(value)
    check(math.isfinite(result) and abs(result) <= 1e6, "invalid_sample")
    return result


def frame_count(duration: float) -> int:
    check(0 < duration <= 3600 / 30, "invalid_duration")
    frames = max(1, round(duration * 30)) + 1
    check(frames <= 3600, "invalid_duration")
    return frames


def unity_euler_to_quat_lh(rx_deg: float, ry_deg: float, rz_deg: float) -> np.ndarray:
    """Unity Transform.eulerAngles (intrinsic Y * X * Z in LH) -> xyzw quaternion."""
    def axis_q(ax: Tuple[float, float, float], deg: float) -> np.ndarray:
        a = math.radians(deg) * 0.5
        s, c = math.sin(a), math.cos(a)
        return np.array([ax[0] * s, ax[1] * s, ax[2] * s, c], dtype=np.float64)

    qx = axis_q((1.0, 0.0, 0.0), rx_deg)
    qy = axis_q((0.0, 1.0, 0.0), ry_deg)
    qz = axis_q((0.0, 0.0, 1.0), rz_deg)
    return ow.normalize_quats(rt.qmul(rt.qmul(qy, qx), qz))


def unity_pos_to_ostim(pos_u: np.ndarray) -> np.ndarray:
    """Unity (+X right, +Y up, +Z forward) -> OStim (+X right, +Y forward, +Z up)."""
    arr = np.asarray(pos_u, dtype=np.float64)
    return np.stack([arr[..., 0], arr[..., 2], arr[..., 1]], axis=-1)


def unity_quat_to_ostim(q_u: np.ndarray) -> np.ndarray:
    """Unity LH xyzw quaternion -> OStim RH xyzw quaternion via Y<->Z reflection conjugation."""
    arr = np.asarray(q_u, dtype=np.float64)
    out = np.stack([-arr[..., 0], -arr[..., 2], -arr[..., 1], arr[..., 3]], axis=-1)
    return ow.normalize_quats(out)


# ---------------------------------------------------------------------------
# AcidBubbles VamTimeline Bezier Curve Evaluator (exact ComputeValue math)
# ---------------------------------------------------------------------------

_CURVE_CONSTANT = 8
_CURVE_LINEAR = 2
_CURVE_FLAT_LINEAR = 6


def eval_timeline_curve(keyframes: Sequence[Dict[str, Any]], sample_times: np.ndarray, default_val: float = 0.0) -> np.ndarray:
    """Evaluate a VamTimeline Bezier curve (`[{t, v, c, i, o}, ...]`) at `sample_times`."""
    F = len(sample_times)
    check(isinstance(keyframes, list) and len(keyframes) <= 16384, "invalid_curve")
    if not keyframes:
        return np.full(F, default_val, dtype=np.float64)

    # Parse keyframes; fill omitted 'v'/'c' from previous keyframe per AtomAnimationSerializer
    parsed: List[Tuple[float, float, int, float, float]] = []
    last_v = default_val
    last_c = 3  # SmoothLocal
    for kf in keyframes:
        check(isinstance(kf, dict), "invalid_curve")
        t = number(kf.get("t", 0))
        v = number(kf.get("v", last_v))
        c = int(kf.get("c", last_c))
        check(0 <= c <= 255, "invalid_curve")
        ci = number(kf.get("i", v))
        co = number(kf.get("o", v))
        last_v, last_c = v, c
        parsed.append((t, v, c, ci, co))

    parsed.sort(key=lambda x: x[0])

    # Deduplicate identical timestamps (keep last)
    dedup: List[Tuple[float, float, int, float, float]] = []
    for item in parsed:
        if dedup and abs(item[0] - dedup[-1][0]) < 1e-6:
            dedup[-1] = item
        else:
            dedup.append(item)

    if len(dedup) == 1:
        return np.full(F, dedup[0][1], dtype=np.float64)

    kt = np.array([x[0] for x in dedup], dtype=np.float64)
    kv = np.array([x[1] for x in dedup], dtype=np.float64)
    kc = np.array([x[2] for x in dedup], dtype=np.int32)
    ki = np.array([x[3] for x in dedup], dtype=np.float64)
    ko = np.array([x[4] for x in dedup], dtype=np.float64)

    # If control points were not stored (older files or sparse keyframes), use smooth Catmull-Rom tangents
    has_explicit_cp = any("i" in kf or "o" in kf for kf in keyframes if isinstance(kf, dict))
    if not has_explicit_cp and len(dedup) >= 3:
        for idx in range(len(dedup)):
            if kc[idx] in (_CURVE_CONSTANT, _CURVE_LINEAR, _CURVE_FLAT_LINEAR):
                continue
            prev_i = max(0, idx - 1)
            next_i = min(len(dedup) - 1, idx + 1)
            dt_total = max(kt[next_i] - kt[prev_i], 1e-5)
            slope = (kv[next_i] - kv[prev_i]) / dt_total
            if idx > 0:
                ki[idx] = kv[idx] - slope * (kt[idx] - kt[idx - 1]) / 3.0
            if idx < len(dedup) - 1:
                ko[idx] = kv[idx] + slope * (kt[idx + 1] - kt[idx]) / 3.0

    seg_idx = np.searchsorted(kt, sample_times, side="right") - 1
    seg_idx = np.clip(seg_idx, 0, len(dedup) - 2)

    t0 = kt[seg_idx]
    t1 = kt[seg_idx + 1]
    u = np.clip((sample_times - t0) / np.maximum(t1 - t0, 1e-8), 0.0, 1.0)

    w0 = kv[seg_idx]
    w1 = ko[seg_idx]
    w2 = ki[seg_idx + 1]
    w3 = kv[seg_idx + 1]
    c_cur = kc[seg_idx]

    mt = 1.0 - u
    bez = w0 * (mt ** 3) + 3.0 * w1 * (mt ** 2) * u + 3.0 * w2 * mt * (u ** 2) + w3 * (u ** 3)
    lin = w0 + (w3 - w0) * u

    out = np.where(c_cur == _CURVE_CONSTANT, w0, np.where((c_cur == _CURVE_LINEAR) | (c_cur == _CURVE_FLAT_LINEAR), lin, bez))
    # Clamp outside key range cleanly
    out = np.where(sample_times <= kt[0], kv[0], out)
    out = np.where(sample_times >= kt[-1], kv[-1], out)
    return out


def eval_timeline_controller_world(
    ctrl_map: Dict[str, Dict[str, Any]],
    root_pos_default: np.ndarray,
    root_rot_default: np.ndarray,
    sample_times: np.ndarray,
) -> Tuple[Dict[str, np.ndarray], Dict[str, np.ndarray]]:
    """Evaluate all controllers in a VamTimeline clip into OStimGTA world-space (pos, quat)."""
    F = len(sample_times)

    def _eval_local(ct: Dict[str, Any]) -> Tuple[np.ndarray, np.ndarray]:
        px = eval_timeline_curve(ct.get("X") or [], sample_times, 0.0)
        py = eval_timeline_curve(ct.get("Y") or [], sample_times, 0.0)
        pz = eval_timeline_curve(ct.get("Z") or [], sample_times, 0.0)
        rx = eval_timeline_curve(ct.get("RotX") or [], sample_times, 0.0)
        ry = eval_timeline_curve(ct.get("RotY") or [], sample_times, 0.0)
        rz = eval_timeline_curve(ct.get("RotZ") or [], sample_times, 0.0)
        rw = eval_timeline_curve(ct.get("RotW") or [], sample_times, 1.0)
        pos_u = np.stack([px, py, pz], axis=-1)
        q_u = ow.normalize_quats(np.stack([rx, ry, rz, rw], axis=-1))
        return pos_u, q_u

    # Root atom `control` transform in Unity world space
    if "control" in ctrl_map:
        root_p_u, root_q_u = _eval_local(ctrl_map["control"])
    else:
        root_p_u = np.broadcast_to(root_pos_default, (F, 3)).copy()
        root_q_u = np.broadcast_to(root_rot_default, (F, 4)).copy()

    wpos_u: Dict[str, np.ndarray] = {"control": root_p_u}
    wrot_u: Dict[str, np.ndarray] = {"control": root_q_u}

    # O arquivo pode listar o filho antes do pai. A cadeia fica limitada
    # aos 64 controles do próprio participante, sem referências externas.
    visiting = set()

    def resolve(name):
        if name in wpos_u:
            return
        check(name in ctrl_map and name not in visiting, "invalid_parent")
        visiting.add(name)
        item = ctrl_map[name]
        parent = (item.get("Parent") or {}).get("Rigidbody", "control")
        if parent != "control" and parent not in ctrl_map:
            parent += "Control"
        resolve(parent)
        lp, lq = _eval_local(item)
        wpos_u[name] = wpos_u[parent] + rt.qrot(wrot_u[parent], lp)
        wrot_u[name] = ow.normalize_quats(rt.qmul(wrot_u[parent], lq))
        visiting.remove(name)

    for name in ctrl_map:
        resolve(name)

    # Convert Unity LH -> OStimGTA RH (+X Right, +Y Forward, +Z Up)
    wpos_o = {k: unity_pos_to_ostim(v) for k, v in wpos_u.items()}
    wrot_o = {k: unity_quat_to_ostim(v) for k, v in wrot_u.items()}
    return wpos_o, wrot_o


# ---------------------------------------------------------------------------
# Unified VaM Joint-Chain & Sparse-IK Solver -> Canonical 52-Slot OStimGTA
# ---------------------------------------------------------------------------

def solve_vam_controllers_to_ostim(
    wpos_o: Dict[str, np.ndarray],
    wrot_o: Dict[str, np.ndarray],
    num_frames: int,
) -> Dict[str, Any]:
    """Calcula 52 rotações, estimando articulações ausentes por cinemática inversa."""
    F = num_frames

    def _has(k: str) -> bool:
        return k in wpos_o

    def _q_axis(cname: str, axis: Tuple[float, float, float]) -> np.ndarray:
        v = np.broadcast_to(np.asarray(axis, dtype=np.float64), (F, 3))
        return rt.qrot(wrot_o[cname], v)

    # 1. Core pelvis & head anchor positions
    if _has("lThighControl") and _has("rThighControl"):
        p_pelvis = 0.5 * (wpos_o["lThighControl"] + wpos_o["rThighControl"])
    elif _has("pelvisControl"):
        p_pelvis = wpos_o["pelvisControl"].copy()
    elif _has("hipControl"):
        p_pelvis = wpos_o["hipControl"].copy()
    else:
        raise ValueError("missing_pelvis")

    if _has("headControl"):
        p_head = wpos_o["headControl"].copy()
        head_up = _q_axis("headControl", (0.0, 0.0, 1.0))
        head_fwd = _q_axis("headControl", (0.0, 1.0, 0.0))
    else:
        p_head = p_pelvis + np.array([0.0, 0.0, 0.62])[None, :]
        head_up = np.broadcast_to(np.array([0.0, 0.0, 1.0]), (F, 3)).copy()
        head_fwd = np.broadcast_to(np.array([0.0, 1.0, 0.0]), (F, 3)).copy()

    # 2. Spine chain positions (pelvis -> spine0 -> spine1 -> spine2 -> neck -> head)
    if _has("abdomenControl") and _has("chestControl") and _has("neckControl"):
        p_sp0 = wpos_o["abdomenControl"].copy()
        p_sp1 = wpos_o["abdomen2Control"].copy() if _has("abdomen2Control") else 0.5 * (p_sp0 + wpos_o["chestControl"])
        p_sp2 = wpos_o["chestControl"].copy()
        p_neck = wpos_o["neckControl"].copy()
    else:
        # Sparse-IK mode: interpolate smooth spine from pelvis to head
        hip_q = wrot_o["hipControl"] if _has("hipControl") else (wrot_o["pelvisControl"] if _has("pelvisControl") else None)
        p_neck = p_head - head_up * 0.105
        p_sp0 = p_pelvis + (p_neck - p_pelvis) * 0.14
        p_sp1 = p_pelvis + (p_neck - p_pelvis) * 0.38
        p_sp2 = p_pelvis + (p_neck - p_pelvis) * 0.64
        if hip_q is not None:
            # Small natural back/front arch continuity
            hip_up = rt.qrot(hip_q, np.broadcast_to(np.array([0.0, 0.0, 1.0]), (F, 3)))
            p_sp0 = p_pelvis + hip_up * 0.10

    # 3. Torso Right & Forward vectors (geometrically immune to off/stale VaM rotations!)
    torso_up = rt.unit_vec(p_sp2 - p_pelvis, (0.0, 0.0, 1.0))
    if _has("lThighControl") and _has("rThighControl"):
        hip_right = rt.unit_vec(wpos_o["rThighControl"] - wpos_o["lThighControl"], (1.0, 0.0, 0.0))
        pelvis_fwd = rt.unit_vec(np.cross(torso_up, hip_right), (0.0, 1.0, 0.0))
    elif _has("pelvisControl"):
        hip_right = _q_axis("pelvisControl", (1.0, 0.0, 0.0))
        pelvis_fwd = _q_axis("pelvisControl", (0.0, 1.0, 0.0))
    elif _has("hipControl"):
        hip_right = _q_axis("hipControl", (1.0, 0.0, 0.0))
        pelvis_fwd = _q_axis("hipControl", (0.0, 1.0, 0.0))
    else:
        hip_right = np.broadcast_to(np.array([1.0, 0.0, 0.0]), (F, 3)).copy()
        pelvis_fwd = np.broadcast_to(np.array([0.0, 1.0, 0.0]), (F, 3)).copy()

    if _has("lArmControl") and _has("rArmControl"):
        chest_right = rt.unit_vec(wpos_o["rArmControl"] - wpos_o["lArmControl"], (1.0, 0.0, 0.0))
        chest_fwd = rt.unit_vec(np.cross(rt.unit_vec(p_neck - p_sp2, torso_up), chest_right), pelvis_fwd)
    else:
        # Sparse-IK: blend hip forward & head forward for upper chest
        chest_fwd = rt.unit_vec(0.6 * pelvis_fwd + 0.4 * head_fwd, pelvis_fwd)
        chest_right = rt.unit_vec(np.cross(chest_fwd, torso_up), hip_right)

    # 4. Legs (L & R): full controllers or analytical 2-bone IK with knee pole
    def _solve_leg(side: str) -> Tuple[np.ndarray, np.ndarray, np.ndarray, np.ndarray, np.ndarray, np.ndarray]:
        sign = -1.0 if side == "l" else 1.0
        k_th, k_kn, k_ft, k_to = f"{side}ThighControl", f"{side}KneeControl", f"{side}FootControl", f"{side}ToeControl"
        p_th = wpos_o[k_th].copy() if _has(k_th) else (p_pelvis + hip_right * (sign * 0.095))
        if _has(k_ft):
            p_ft = wpos_o[k_ft].copy()
            ft_fwd = _q_axis(k_ft, (0.0, 1.0, 0.0))
            ft_up = _q_axis(k_ft, (0.0, 0.0, 1.0))
        else:
            p_ft = p_th - np.array([0.0, 0.0, 0.88])[None, :]
            ft_fwd = pelvis_fwd.copy()
            ft_up = np.broadcast_to(np.array([0.0, 0.0, 1.0]), (F, 3)).copy()

        if _has(k_kn) and _has(k_th):
            p_kn = wpos_o[k_kn].copy()
        else:
            # Analytical 2-bone IK using kneeControl as pole target if present!
            if _has(k_kn):
                pole = wpos_o[k_kn] - 0.5 * (p_th + p_ft)
            else:
                pole = pelvis_fwd + hip_right * (sign * 0.15)
            p_kn = rt.analytical_two_bone_ik(p_th, p_ft, 0.44, 0.42, pole)

        if _has(k_to):
            p_to = wpos_o[k_to].copy()
        else:
            # In VaM, l/rFootControl's local +Y already aligns with ankle->toe (~0.135m)
            p_to = p_ft + ft_fwd * 0.135
        return p_th, p_kn, p_ft, p_to, ft_fwd, ft_up

    p_l_th, p_l_kn, p_l_ft, p_l_to, l_ft_fwd, l_ft_up = _solve_leg("l")
    p_r_th, p_r_kn, p_r_ft, p_r_to, r_ft_fwd, r_ft_up = _solve_leg("r")

    # 5. Arms (L & R): full controllers or analytical 2-bone IK from chest shoulder to hand
    def _solve_arm(side: str) -> Tuple[np.ndarray, np.ndarray, np.ndarray, np.ndarray, np.ndarray, np.ndarray]:
        sign = -1.0 if side == "l" else 1.0
        k_sh, k_ar, k_el, k_ha = f"{side}ShoulderControl", f"{side}ArmControl", f"{side}ElbowControl", f"{side}HandControl"
        p_sh = wpos_o[k_sh].copy() if _has(k_sh) else (p_neck - torso_up * 0.06 + chest_right * (sign * 0.04))
        p_ar = wpos_o[k_ar].copy() if _has(k_ar) else (p_neck - torso_up * 0.07 + chest_right * (sign * 0.165))
        if _has(k_ha):
            p_ha = wpos_o[k_ha].copy()
            # In VaM Unity->OStim: L hand points along -X, R hand points along +X;
            # +Y is palm spread (Pinky->Index), -Z is inward palm normal!
            ha_dir = _q_axis(k_ha, (-1.0 if side == "l" else 1.0, 0.0, 0.0))
            ha_palm_in = _q_axis(k_ha, (0.0, 0.0, -1.0))
        else:
            p_ha = p_ar - torso_up * 0.54 + chest_right * (sign * 0.08)
            ha_dir = -torso_up
            ha_palm_in = -sign * chest_right

        if _has(k_el) and _has(k_ar):
            p_el = wpos_o[k_el].copy()
        else:
            pole = (-chest_fwd * 0.75) + (chest_right * (sign * 0.55)) - (torso_up * 0.30)
            p_el = rt.analytical_two_bone_ik(p_ar, p_ha, 0.29, 0.25, pole)
        return p_sh, p_ar, p_el, p_ha, ha_dir, ha_palm_in

    p_l_sh, p_l_ar, p_l_el, p_l_ha, l_ha_dir, l_ha_in = _solve_arm("l")
    p_r_sh, p_r_ar, p_r_el, p_r_ha, r_ha_dir, r_ha_in = _solve_arm("r")

    # 6. Build exact anatomical OStim frame M_pose (F, 3, 3) for every slot 0..51
    M_pose: Dict[int, np.ndarray] = {}

    # Torso & Head
    M_pose[rt.SLOT_PELVIS] = rt.two_vec_frame(-torso_up, pelvis_fwd)
    M_pose[rt.SLOT_SPINE0] = rt.two_vec_frame(p_sp1 - p_sp0, pelvis_fwd)
    M_pose[rt.SLOT_SPINE1] = rt.two_vec_frame(p_sp2 - p_sp1, 0.5 * (pelvis_fwd + chest_fwd))
    M_pose[rt.SLOT_SPINE2] = rt.two_vec_frame(p_neck - p_sp2, chest_fwd)
    M_pose[rt.SLOT_NECK] = rt.two_vec_frame(p_head - p_neck, 0.5 * (chest_fwd + head_fwd))
    M_pose[rt.SLOT_HEAD] = rt.two_vec_frame(head_up, head_fwd)

    # Arms (matching M_SKY_BIND exact two-vec conventions!)
    def _arm_frames(
        s_cl: int, s_ua: int, s_fa: int, s_ha: int,
        p_sh: np.ndarray, p_ar: np.ndarray, p_el: np.ndarray, p_ha: np.ndarray,
        ha_dir: np.ndarray, ha_in: np.ndarray, side: str,
    ) -> None:
        v_ua = rt.unit_vec(p_el - p_ar, -torso_up)
        v_fa = rt.unit_vec(p_ha - p_el, v_ua)
        # Elbow bends forward -> +v_fa perp to v_ua is ALWAYS anterior upperarm for all 0 < bend < 180 deg!
        # Smooth blend into chest_fwd when arm is nearly straight (< ~14 deg) to prevent snapping.
        bend_ua = v_fa - np.sum(v_fa * v_ua, axis=-1, keepdims=True) * v_ua
        bend_sin = np.linalg.norm(bend_ua, axis=-1, keepdims=True)
        w_bend = np.clip((bend_sin - 0.08) / 0.16, 0.0, 1.0)
        ua_fb = rt.unit_vec(chest_fwd - np.sum(chest_fwd * v_ua, axis=-1, keepdims=True) * v_ua, chest_fwd)
        ua_dir = rt.unit_vec(bend_ua, ua_fb)
        ua_sec = rt.unit_vec(w_bend * ua_dir + (1.0 - w_bend) * ua_fb, ua_dir)

        # Forearm zero-twist hinge plane is (-v_ua) perp to v_fa; use palm_spread (Pinky -> Index)
        # when well-conditioned, falling back smoothly to the elbow hinge plane if collinear with v_fa.
        hinge_fa = rt.unit_vec((-v_ua) - np.sum((-v_ua) * v_fa, axis=-1, keepdims=True) * v_fa, chest_fwd)
        if side == "l":
            palm_spread = rt.unit_vec(np.cross(ha_in, ha_dir), hinge_fa)
        else:
            palm_spread = rt.unit_vec(np.cross(ha_dir, ha_in), hinge_fa)
        ps_perp = palm_spread - np.sum(palm_spread * v_fa, axis=-1, keepdims=True) * v_fa
        ps_ok = np.linalg.norm(ps_perp, axis=-1, keepdims=True) > 0.20
        fa_sec = np.where(ps_ok, rt.unit_vec(ps_perp, hinge_fa), hinge_fa)

        M_pose[s_cl] = rt.two_vec_frame(p_ar - p_sh, chest_fwd)
        M_pose[s_ua] = rt.two_vec_frame(v_ua, ua_sec)
        M_pose[s_fa] = rt.two_vec_frame(v_fa, fa_sec)
        M_pose[s_ha] = rt.two_vec_frame(ha_dir, ha_in)

    _arm_frames(rt.SLOT_L_CLAVICLE, rt.SLOT_L_UPPERARM, rt.SLOT_L_FOREARM, rt.SLOT_L_HAND,
                p_l_sh, p_l_ar, p_l_el, p_l_ha, l_ha_dir, l_ha_in, "l")
    _arm_frames(rt.SLOT_R_CLAVICLE, rt.SLOT_R_UPPERARM, rt.SLOT_R_FOREARM, rt.SLOT_R_HAND,
                p_r_sh, p_r_ar, p_r_el, p_r_ha, r_ha_dir, r_ha_in, "r")

    # Legs
    def _leg_frames(
        s_th: int, s_ca: int, s_ft: int, s_to: int,
        p_th: np.ndarray, p_kn: np.ndarray, p_ft: np.ndarray, p_to: np.ndarray,
        ft_fwd: np.ndarray, ft_up: np.ndarray,
    ) -> None:
        v_th = rt.unit_vec(p_kn - p_th, -torso_up)
        v_ca = rt.unit_vec(p_ft - p_kn, v_th)
        # Knee bends backward -> exact zero-twist hinge plane for ALL bend angles 0 < theta < 180 deg:
        #   - Anterior thigh (perp to v_th) = (-v_ca) projected perp to v_th
        #   - Anterior shin  (perp to v_ca) = (+v_th) projected perp to v_ca
        # (Using knee_fwd for calf flips 180 deg whenever knee bend > 90 deg!)
        knee_bend_th = (-v_ca) - np.sum((-v_ca) * v_th, axis=-1, keepdims=True) * v_th
        knee_bend_ca = (+v_th) - np.sum((+v_th) * v_ca, axis=-1, keepdims=True) * v_ca
        bend_sin = np.linalg.norm(knee_bend_th, axis=-1, keepdims=True)
        w_bend = np.clip((bend_sin - 0.08) / 0.16, 0.0, 1.0)

        th_fb = rt.unit_vec(pelvis_fwd - np.sum(pelvis_fwd * v_th, axis=-1, keepdims=True) * v_th, pelvis_fwd)
        ca_fb = rt.unit_vec(ft_fwd - np.sum(ft_fwd * v_ca, axis=-1, keepdims=True) * v_ca, pelvis_fwd)
        th_dir = rt.unit_vec(knee_bend_th, th_fb)
        ca_dir = rt.unit_vec(knee_bend_ca, ca_fb)
        thigh_fwd = rt.unit_vec(w_bend * th_dir + (1.0 - w_bend) * th_fb, th_dir)
        calf_fwd = rt.unit_vec(w_bend * ca_dir + (1.0 - w_bend) * ca_fb, ca_dir)

        M_pose[s_th] = rt.two_vec_frame(v_th, thigh_fwd)
        M_pose[s_ca] = rt.two_vec_frame(v_ca, calf_fwd)
        M_pose[s_ft] = rt.two_vec_frame(p_to - p_ft, ft_up)
        M_pose[s_to] = rt.two_vec_frame(ft_fwd, ft_up)

    _leg_frames(rt.SLOT_L_THIGH, rt.SLOT_L_CALF, rt.SLOT_L_FOOT, rt.SLOT_L_TOE0,
                p_l_th, p_l_kn, p_l_ft, p_l_to, l_ft_fwd, l_ft_up)
    _leg_frames(rt.SLOT_R_THIGH, rt.SLOT_R_CALF, rt.SLOT_R_FOOT, rt.SLOT_R_TOE0,
                p_r_th, p_r_kn, p_r_ft, p_r_to, r_ft_fwd, r_ft_up)

    # 7. Compute exact world delta quaternions R_delta = M_pose @ M_SKY_BIND^T
    slot_ids = list(range(52))
    q_deltas = np.empty((F, 52, 4), dtype=np.float64)
    for sid in range(22):
        R_d = np.einsum("fij,jk->fik", M_pose[sid], rt.M_SKY_BIND_T[sid])
        q_deltas[:, sid, :] = ow.enforce_hemisphere_continuity(rt.rotmats_to_quats(R_d))

    # Fingers (22..36 follow L_HAND naturally; 37..51 follow R_HAND naturally)
    for sid in range(22, 37):
        q_deltas[:, sid, :] = q_deltas[:, rt.SLOT_L_HAND, :]
    for sid in range(37, 52):
        q_deltas[:, sid, :] = q_deltas[:, rt.SLOT_R_HAND, :]

    support_list = [p_l_ft, p_r_ft, p_l_kn, p_r_kn, p_l_ha, p_r_ha, p_pelvis]
    if _has("lToeControl"):
        support_list.append(p_l_to)
    if _has("rToeControl"):
        support_list.append(p_r_to)
    support_pts = np.stack(support_list, axis=1)

    return {
        "pelvis_pos": p_pelvis,
        "support_pts": support_pts,
        "q_deltas": q_deltas,
        "slot_ids": slot_ids,
    }


@dataclass
class BVHJoint:
    name: str
    parent: int
    offset: np.ndarray
    channels: List[str]
    chan_start: int
    end_site: Optional[np.ndarray] = None


def parse_bvh(text: str) -> Tuple[List[BVHJoint], float, np.ndarray]:
    """Confira a dimensão da matriz e os canais antes da cinemática."""
    marker = re.search(r"(?im)^[ \t]*MOTION[ \t]*\r?$", text)
    check(marker and marker.start() <= 128 << 10, "invalid_bvh")
    tokens = iter(re.findall(r"[{}]|[^\s{}]+", text[:marker.start()]))
    joints = []
    columns = 0

    def take(expected=None):
        item = next(tokens, None)
        check(item and (not expected or item.upper() == expected), "invalid_bvh")
        return item

    def offset():
        take("{")
        take("OFFSET")
        return np.array([number(take()) for _ in range(3)])

    def joint(parent, depth):
        nonlocal columns
        check(depth <= 64 and len(joints) < 192, "invalid_bvh")
        name = take()
        vector = offset()
        take("CHANNELS")
        count = int(take())
        check(count in (3, 6), "invalid_channels")
        channels = [take().lower() for _ in range(count)]
        check(set(channels[-3:]) == {"xrotation", "yrotation", "zrotation"}, "invalid_channels")
        if count == 6:
            check(set(channels[:3]) == {"xposition", "yposition", "zposition"}, "invalid_channels")
        idx = len(joints)
        entry = BVHJoint(name, parent, vector, channels, columns)
        joints.append(entry)
        columns += count
        token = take().upper()
        while token == "JOINT":
            joint(idx, depth + 1)
            token = take().upper()
        if token == "END":
            take("SITE")
            entry.end_site = offset()
            take("}")
            token = take()
        check(token == "}", "invalid_bvh")

    take("HIERARCHY")
    take("ROOT")
    joint(-1, 0)
    check(next(tokens, None) is None, "invalid_bvh")
    rows = (line.strip() for line in io.StringIO(text[marker.end():]) if line.strip())
    count = re.fullmatch(r"(?i)frames:\s*(\d+)", next(rows, ""))
    step = re.fullmatch(r"(?i)frame\s+time:\s*(\S+)", next(rows, ""))
    check(count and step, "invalid_bvh")
    size = int(count[1])
    dt = number(step[1])
    check(2 <= size <= 14400 and size * columns <= 2_000_000, "invalid_bvh")
    frame_count((size - 1) * dt)
    frames = np.empty((size, columns), dtype=np.float64)
    for i in range(size):
        fields = next(rows, "").split(None, columns)
        check(len(fields) == columns, "invalid_bvh")
        frames[i] = [number(v) for v in fields]
    check(next(rows, None) is None, "invalid_bvh")
    return joints, dt, frames


_BVH_NAME_PATTERNS: Dict[str, Tuple[str, ...]] = {
    "pelvis": ("hip", "hips", "pelvis", "mixamorig:hips"),
    "spine0": ("abdomen", "spine", "spine0", "spine1", "lowerback", "mixamorig:spine"),
    "spine1": ("abdomen2", "abdomenupper", "spine1", "spine2", "mixamorig:spine1"),
    "spine2": ("chest", "chestupper", "spine2", "spine3", "thorax", "mixamorig:spine2"),
    "neck": ("neck", "necklower", "neck1", "mixamorig:neck"),
    "head": ("head", "mixamorig:head"),
    "l_clav": ("lcollar", "l_clavicle", "leftshoulder", "leftcollar", "mixamorig:leftshoulder"),
    "l_arm": ("lshldr", "lshldrbend", "l_upperarm", "leftarm", "leftupperarm", "mixamorig:leftarm"),
    "l_elbow": ("lforearm", "lforearmbend", "l_forearm", "leftforearm", "leftlowerarm", "mixamorig:leftforearm"),
    "l_hand": ("lhand", "l_hand", "lefthand", "mixamorig:lefthand"),
    "r_clav": ("rcollar", "r_clavicle", "rightshoulder", "rightcollar", "mixamorig:rightshoulder"),
    "r_arm": ("rshldr", "rshldrbend", "r_upperarm", "rightarm", "rightupperarm", "mixamorig:rightarm"),
    "r_elbow": ("rforearm", "rforearmbend", "r_forearm", "rightforearm", "rightlowerarm", "mixamorig:rightforearm"),
    "r_hand": ("rhand", "r_hand", "righthand", "mixamorig:righthand"),
    "l_thigh": ("lthigh", "lthighbend", "l_thigh", "leftupleg", "leftthigh", "mixamorig:leftupleg"),
    "l_knee": ("lshin", "l_calf", "leftleg", "leftcalf", "leftshin", "mixamorig:leftleg"),
    "l_foot": ("lfoot", "l_foot", "leftfoot", "mixamorig:leftfoot"),
    "l_toe": ("ltoe", "l_toe", "lefttoebase", "lefttoe", "mixamorig:lefttoebase"),
    "r_thigh": ("rthigh", "rthighbend", "r_thigh", "rightupleg", "rightthigh", "mixamorig:rightupleg"),
    "r_knee": ("rshin", "r_calf", "rightleg", "rightcalf", "rightshin", "mixamorig:rightleg"),
    "r_foot": ("rfoot", "r_foot", "rightfoot", "mixamorig:rightfoot"),
    "r_toe": ("rtoe", "r_toe", "righttoebase", "righttoe", "mixamorig:righttoebase"),
}


def _match_bvh_joints(joints: List[BVHJoint]) -> Dict[str, int]:
    norm_to_idx: Dict[str, int] = {}
    for idx, j in enumerate(joints):
        k = re.sub(r"[^a-z0-9:]+", "", j.name.lower())
        check(k and k not in norm_to_idx, "ambiguous_joint")
        norm_to_idx[k] = idx
        if ":" in k:
            alias = k.split(":")[-1]
            check(alias not in norm_to_idx, "ambiguous_joint")
            norm_to_idx[alias] = idx
    found: Dict[str, int] = {}
    used_indices: set[int] = set()
    for role, cands in _BVH_NAME_PATTERNS.items():
        for c in cands:
            c_norm = re.sub(r"[^a-z0-9:]+", "", c.lower())
            if c_norm in norm_to_idx and norm_to_idx[c_norm] not in used_indices:
                found[role] = norm_to_idx[c_norm]
                used_indices.add(norm_to_idx[c_norm])
                break
    return found


def convert_bvh_to_ostim_eval(text: str) -> Tuple[Dict[str, Any], float]:
    """Evaluate a BVH motion clip into OStimGTA 52-slot deltas + duration."""
    joints, frame_time, frames = parse_bvh(text)
    F_src = frames.shape[0]
    dur = (F_src - 1) * frame_time
    F = frame_count(dur)
    src_t = np.arange(F_src, dtype=np.float64) * frame_time
    dst_t = np.linspace(0.0, dur, F, dtype=np.float64)

    # Resample raw channels linearly to target FPS (or SLERP rotations via FK below)
    J = len(joints)
    wpos_bvh = np.zeros((F_src, J, 3), dtype=np.float64)
    wrot_bvh = np.zeros((F_src, J, 3, 3), dtype=np.float64)

    for ji, jt in enumerate(joints):
        cs = jt.chan_start
        lpos = np.broadcast_to(jt.offset, (F_src, 3)).copy()
        rot_order = ""
        rot_angles = []
        for ci, ch in enumerate(jt.channels):
            chl = ch.lower()
            col = frames[:, cs + ci]
            if chl == "xposition":
                lpos[:, 0] = col
            elif chl == "yposition":
                lpos[:, 1] = col
            elif chl == "zposition":
                lpos[:, 2] = col
            elif chl == "xrotation":
                rot_order += "X"
                rot_angles.append(col)
            elif chl == "yrotation":
                rot_order += "Y"
                rot_angles.append(col)
            elif chl == "zrotation":
                rot_order += "Z"
                rot_angles.append(col)

        if rot_order:
            ang_arr = np.stack(rot_angles, axis=-1)
            lrot = rt.euler_to_rotmats(rot_order, ang_arr, degrees=True)
        else:
            lrot = np.broadcast_to(np.eye(3, dtype=np.float64), (F_src, 3, 3)).copy()

        if jt.parent < 0:
            wpos_bvh[:, ji, :] = lpos
            wrot_bvh[:, ji, :, :] = lrot
        else:
            p = jt.parent
            wpos_bvh[:, ji, :] = wpos_bvh[:, p, :] + np.einsum("fij,fj->fi", wrot_bvh[:, p], lpos)
            wrot_bvh[:, ji, :, :] = np.einsum("fij,fjk->fik", wrot_bvh[:, p], lrot)

    jmap = _match_bvh_joints(joints)
    check("pelvis" in jmap and "head" in jmap, "unsupported_skeleton")

    # Auto-detect scale (cm vs inches vs meters) from skeleton height at frame 0
    z_span = float(np.max(wpos_bvh[0, :, 1]) - np.min(wpos_bvh[0, :, 1]))
    if z_span > 50.0:
        scale = 0.01  # centimeters -> meters
    elif z_span > 15.0:
        scale = 0.0254  # inches -> meters (CMU BVH)
    else:
        scale = 1.0  # already meters

    # BVH RH (+X left or right, +Y up, +Z forward) -> OStim RH (+X right, +Y forward, +Z up)
    # Detect whether Left thigh is at +X or -X in BVH frame 0
    c_bvh = np.array([[-1.0, 0.0, 0.0], [0.0, 0.0, 1.0], [0.0, 1.0, 0.0]], dtype=np.float64)
    if "l_thigh" in jmap and "r_thigh" in jmap:
        dx = float(wpos_bvh[0, jmap["r_thigh"], 0] - wpos_bvh[0, jmap["l_thigh"], 0])
        if dx > 0:
            # Right is +X in BVH -> rotate +90 around X? No: (+X right, +Y up, +Z back) -> (+X right, +Y fwd, +Z up)
            c_bvh = np.array([[1.0, 0.0, 0.0], [0.0, 0.0, -1.0], [0.0, 1.0, 0.0]], dtype=np.float64)

    # Map BVH roles to VaM-style controller positions/rotations in OStim space and resample
    role_to_ctrl = {
        "pelvis": "pelvisControl",
        "spine0": "abdomenControl",
        "spine1": "abdomen2Control",
        "spine2": "chestControl",
        "neck": "neckControl",
        "head": "headControl",
        "l_clav": "lShoulderControl",
        "l_arm": "lArmControl",
        "l_elbow": "lElbowControl",
        "l_hand": "lHandControl",
        "r_clav": "rShoulderControl",
        "r_arm": "rArmControl",
        "r_elbow": "rElbowControl",
        "r_hand": "rHandControl",
        "l_thigh": "lThighControl",
        "l_knee": "lKneeControl",
        "l_foot": "lFootControl",
        "l_toe": "lToeControl",
        "r_thigh": "rThighControl",
        "r_knee": "rKneeControl",
        "r_foot": "rFootControl",
        "r_toe": "rToeControl",
    }

    # Compute bind-pose (zero-rotation) positions in OStim space so BVH end-effector local axes
    # (hands/feet/head) map cleanly to VaM controller conventions regardless of T-pose vs A/I-pose!
    bind_pos_bvh = np.zeros((J, 3), dtype=np.float64)
    children_of: Dict[int, List[int]] = {}
    for ji, jt in enumerate(joints):
        if jt.parent < 0:
            bind_pos_bvh[ji] = jt.offset
        else:
            bind_pos_bvh[ji] = bind_pos_bvh[jt.parent] + jt.offset
            children_of.setdefault(jt.parent, []).append(ji)
    bind_pos_o = (bind_pos_bvh * scale) @ c_bvh.T

    def _bvh_end_bind_mat(role: str, ji: int) -> np.ndarray:
        """Return 3x3 right-multiply alignment R_align so R_o @ R_align matches VaM controller axes."""
        if role in ("l_hand", "r_hand"):
            # Bind finger direction from end_site, child joint, or parent forearm vector
            jt = joints[ji]
            d_bvh = None
            if jt.end_site is not None and np.linalg.norm(jt.end_site) > 1e-5:
                d_bvh = jt.end_site
            elif children_of.get(ji):
                d_bvh = np.mean([joints[ch].offset for ch in children_of[ji]], axis=0)
            if d_bvh is not None and np.linalg.norm(d_bvh) > 1e-5:
                d_o = rt.unit_vec((d_bvh * scale) @ c_bvh.T)
            else:
                elb_role = "l_elbow" if role == "l_hand" else "r_elbow"
                if elb_role in jmap:
                    d_o = rt.unit_vec(bind_pos_o[ji] - bind_pos_o[jmap[elb_role]], (0.0, 0.0, -1.0))
                else:
                    d_o = np.array([-1.0 if role == "l_hand" else 1.0, 0.0, 0.0], dtype=np.float64)
            # Inward palm normal in bind pose: toward centerline (+X for L, -X for R) if arms hang down,
            # else -Z (palms down) for T-pose arms pointing sideways along +-X.
            if abs(float(d_o[2])) > 0.65:
                n_in = np.array([1.0 if role == "l_hand" else -1.0, 0.0, 0.0], dtype=np.float64)
            else:
                n_in = np.array([0.0, 0.0, -1.0], dtype=np.float64)
            # Orthonormalize: VaM lHand has (-X = fingers, -Z = palm_in, +Y = palm_spread)
            #                 VaM rHand has (+X = fingers, -Z = palm_in, +Y = palm_spread)
            if role == "l_hand":
                x_ax = -d_o
                y_ax = rt.unit_vec(np.cross(n_in, d_o), (0.0, 1.0, 0.0))
                z_ax = rt.unit_vec(np.cross(x_ax, y_ax), -n_in)
            else:
                x_ax = d_o
                y_ax = rt.unit_vec(np.cross(d_o, n_in), (0.0, 1.0, 0.0))
                z_ax = rt.unit_vec(np.cross(x_ax, y_ax), -n_in)
            return np.stack([x_ax, y_ax, z_ax], axis=-1)
        if role in ("l_foot", "r_foot"):
            toe_role = "l_toe" if role == "l_foot" else "r_toe"
            if toe_role in jmap:
                f_fwd = rt.unit_vec(bind_pos_o[jmap[toe_role]] - bind_pos_o[ji], (0.0, 1.0, 0.0))
            else:
                f_fwd = np.array([0.0, 1.0, 0.0], dtype=np.float64)
            f_up_hint = np.array([0.0, 0.0, 1.0], dtype=np.float64)
            x_ax = rt.unit_vec(np.cross(f_fwd, f_up_hint), (1.0, 0.0, 0.0))
            z_ax = rt.unit_vec(np.cross(x_ax, f_fwd), (0.0, 0.0, 1.0))
            return np.stack([x_ax, f_fwd, z_ax], axis=-1)
        return np.eye(3, dtype=np.float64)

    wpos_o: Dict[str, np.ndarray] = {}
    wrot_o: Dict[str, np.ndarray] = {}
    for role, cname in role_to_ctrl.items():
        if role not in jmap:
            continue
        ji = jmap[role]
        p_o = (wpos_bvh[:, ji, :] * scale) @ c_bvh.T
        R_o = np.einsum("ij,fjk,lk->fil", c_bvh, wrot_bvh[:, ji], c_bvh)
        R_align = _bvh_end_bind_mat(role, ji)
        R_o = np.einsum("fij,jk->fik", R_o, R_align)
        q_o = rt.rotmats_to_quats(R_o)
        wpos_o[cname] = rt.resample_vec3_track(src_t, p_o, dst_t)
        wrot_o[cname] = rt.resample_quat_track(src_t, q_o, dst_t)

    ev = solve_vam_controllers_to_ostim(wpos_o, wrot_o, F)
    return ev, dur
