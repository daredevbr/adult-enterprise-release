// SPDX-License-Identifier: GPL-3.0-only
// Adult Enterprise, 2026-12-27. Mouth shaping adapted from
// charleskleinman/OStimGTA baf15f5f src/facial_engine.h. See NOTICE.md.
// Included inside ostim::face_driver. The hook only sees one bounded value.

inline VocalKind asVocalKind(ae::game::VoiceKind kind) {
    using K = ae::game::VoiceKind;
    switch (kind) {
    case K::kiss: return VocalKind::Kiss;
    case K::laugh: return VocalKind::Laugh;
    case K::climax: return VocalKind::Climax;
    case K::none: return VocalKind::None;
    default: return VocalKind::Moan;
    }
}

inline void applyAudioLipSync(FacePose& pose,
                              FaceMood mood,
                              bool isFemale,
                              float lipAmp,
                              float lipFunnel,
                              float lipSpeech,
                              VocalKind kind,
                              bool muffled,
                              float strength) {
    if (mood == FaceMood::OralFemaleGiver || mood == FaceMood::OralMaleGiver) return;
    const float str = std::clamp(strength, 0.0f, 2.0f);
    if (str <= 0.01f) return;

    const float kissAtten = (mood == FaceMood::Kiss || kind == VocalKind::Kiss) ? 0.25f : 1.0f;
    const float amp       = std::clamp(lipAmp * str * kissAtten, 0.0f, 1.25f);
    const float openVow   = std::clamp(1.0f - lipFunnel, 0.0f, 1.0f);  // "ah" / gasp
    const float roundVow  = std::clamp(lipFunnel, 0.0f, 1.0f);         // "oo" / "oh" / muffled
    const float sp        = std::clamp(lipSpeech, 0.0f, 1.0f);
    const float moanW     = 1.0f - sp;

    if (muffled) {
        // Muffled moans: constrained jaw, strong lip rounding/seal
        const float mJaw = -std::clamp(0.05f + 0.14f * amp, 0.0f, 0.24f);
        pose.jaw_y          = std::min(pose.jaw_y * 0.55f + mJaw * 0.45f, mJaw);
        pose.lip_funnel     = std::clamp(std::max(pose.lip_funnel, 0.16f + 0.34f * amp), 0.0f, 0.72f);
        pose.lip_pucker     = std::clamp(std::max(pose.lip_pucker, 0.10f + 0.20f * amp), 0.0f, 0.55f);
        pose.lip_seal       = std::clamp(std::max(pose.lip_seal, 0.22f * (1.0f - 0.5f * amp)), 0.0f, 0.65f);
        pose.upper_lip_part = std::clamp(pose.upper_lip_part * 0.6f + 0.10f * amp, 0.0f, 0.35f);
        pose.lower_lip_part = std::clamp(pose.lower_lip_part * 0.6f + 0.09f * amp, 0.0f, 0.32f);
        return;
    }

    // Release lip-bite & lip-seal cleanly while actively vocalizing
    const float releaseMask = std::clamp(1.0f - amp * 1.35f, 0.0f, 1.0f);
    pose.lip_bite *= releaseMask;
    if (mood != FaceMood::Kiss) {
        pose.lip_seal *= releaseMask;
    }

    // --- 1) Moan kinematics (non-verbal vocalization: sustained open jaw across short breaths, passive lips) ---
    const bool  isClimax     = (kind == VocalKind::Climax || mood == FaceMood::Climax);
    const float moanFloor    = isClimax ? 0.24f : 0.14f;
    const float moanSpan     = isClimax ? 0.30f : 0.22f;
    // Wide smooth ramp (0..0.36) so the final jaw relaxation glides closed without a sharp drop-off knee
    const float moanPresence = smoothstep01(amp / 0.36f);
    const float moanTarget   = -std::clamp(moanFloor * moanPresence + amp * moanSpan, 0.0f, 0.62f);
    // Dominate mood's sinusoidal beat while moaning so the jaw stays steadily open instead of pumping up/down
    const float moanJawW     = 0.80f * moanPresence;
    const float moanJaw      = std::clamp(std::min(pose.jaw_y * (1.0f - moanJawW) + moanTarget * moanJawW, moanTarget * 0.85f), -0.68f, 0.0f);
    const float moanUpLip    = std::clamp(std::max(pose.upper_lip_part, 0.10f * moanPresence + amp * 0.22f), 0.0f, 0.52f);
    const float moanLoLip    = std::clamp(std::max(pose.lower_lip_part, 0.09f * moanPresence + amp * 0.19f), 0.0f, 0.48f);
    const float moanFunnel  = std::clamp(pose.lip_funnel * 0.65f + amp * (0.11f + 0.09f * roundVow), 0.0f, 0.48f);
    const float moanPucker  = std::clamp(pose.lip_pucker * 0.80f + amp * 0.03f * roundVow, 0.0f, 0.30f);
    const float moanShapeA  = std::clamp(pose.mouth_shape_a * 0.65f + amp * 0.09f, 0.0f, 0.38f);
    const float moanShapeB  = std::clamp(pose.mouth_shape_b * 0.65f + amp * 0.07f, 0.0f, 0.34f);
    const float moanStrL    = pose.mouth_stretch_l;
    const float moanStrR    = pose.mouth_stretch_r;

    // --- 2) Speech kinematics (speech: crisp syllable cycling + vowel articulation) ---
    const float maxSpJaw    = (kind == VocalKind::Climax || mood == FaceMood::Climax) ? 0.56f : 0.42f;
    const float vowelGain   = 0.70f + 0.30f * openVow;
    const float spTarget    = -std::clamp(amp * maxSpJaw * vowelGain, 0.0f, 0.66f);
    const float spBlendW    = (mood == FaceMood::Climax) ? 0.58f : 0.74f;
    const float spJaw       = std::clamp(pose.jaw_y * (1.0f - spBlendW) + spTarget * spBlendW, -0.72f, 0.0f);
    const float spPartDrive = amp * (0.34f + 0.20f * openVow);
    const float spUpLip     = std::clamp(pose.upper_lip_part * 0.45f + spPartDrive, 0.0f, 0.65f);
    const float spLoLip     = std::clamp(pose.lower_lip_part * 0.45f + spPartDrive * 0.92f, 0.0f, 0.60f);
    const float spFunnel    = std::clamp(pose.lip_funnel * 0.45f + amp * (0.14f + 0.38f * roundVow), 0.0f, 0.72f);
    const float spPucker    = std::clamp(pose.lip_pucker * 0.55f + amp * 0.22f * roundVow, 0.0f, 0.50f);
    const float spShapeA    = std::clamp(pose.mouth_shape_a * 0.45f + amp * (0.14f + 0.24f * openVow), 0.0f, 0.55f);
    const float spShapeB    = std::clamp(pose.mouth_shape_b * 0.45f + amp * (0.10f + 0.20f * roundVow), 0.0f, 0.48f);
    const float spStrL      = std::clamp(pose.mouth_stretch_l + amp * 0.09f * openVow, 0.0f, 0.65f);
    const float spStrR      = std::clamp(pose.mouth_stretch_r + amp * 0.09f * openVow, 0.0f, 0.65f);

    // Blend smoothly between Moan and Speech models
    auto mix = [sp](float m, float s) { return m + (s - m) * sp; };
    pose.jaw_y           = mix(moanJaw,    spJaw);
    pose.upper_lip_part  = mix(moanUpLip,  spUpLip);
    pose.lower_lip_part  = mix(moanLoLip,  spLoLip);
    pose.lip_funnel      = mix(moanFunnel, spFunnel);
    pose.lip_pucker      = mix(moanPucker, spPucker);
    pose.mouth_shape_a   = mix(moanShapeA, spShapeA);
    pose.mouth_shape_b   = mix(moanShapeB, spShapeB);
    pose.mouth_stretch_l = mix(moanStrL,   spStrL);
    pose.mouth_stretch_r = mix(moanStrR,   spStrR);

    // --- 3) Upper-face limbic coupling during moans (eyelids, brows, cheeks swell with the moan) ---
    if (moanW > 0.05f && mood != FaceMood::Kiss && kind != VocalKind::Kiss) {
        const float mDrive = std::clamp(amp * moanW, 0.0f, 1.0f);
        pose.eye_lid      = std::clamp(pose.eye_lid - 0.14f * mDrive, -1.0f, 0.0f);
        pose.eye_squint   = std::clamp(pose.eye_squint + 0.10f * mDrive, 0.0f, 0.85f);
        pose.brow_inner   = std::clamp(pose.brow_inner + (isFemale ? 0.10f : -0.05f) * mDrive, -1.0f, 0.85f);
        pose.cheek_lift   = std::clamp(pose.cheek_lift + 0.07f * mDrive, 0.0f, 0.70f);
        pose.nose_tension = std::clamp(pose.nose_tension + 0.05f * mDrive, 0.0f, 0.55f);
    }
}

inline void articulate(FacePose& pose, FaceMood mood, bool female,
                       const ae::game::VoicePose& voice, const ExprLayer& expr) {
    const auto base = pose;
    applyAudioLipSync(pose, mood, female, voice.amp, voice.funnel, voice.speech,
                      asVocalKind(voice.kind), voice.kind==ae::game::VoiceKind::muffled,
                      voice.strength);
    // Preserve authored expression ownership and do not open a closed blink.
    if (expr.wLid > 0.f) {
        pose.eye_lid = base.eye_lid;
        pose.eye_squint = base.eye_squint;
    }
    if (expr.wBrow > 0.f) pose.brow_inner = base.brow_inner;
    // Ease back into the underlying expression at the tail. A silent sample
    // must not introduce a jaw offset, even for a muffled clip.
    if (voice.amp < .08f) pose = FacePose::lerp(base, pose, smoothstep01(voice.amp/.08f));
}
