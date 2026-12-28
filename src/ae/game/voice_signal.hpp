// SPDX-License-Identifier: GPL-3.0-only
// Adult Enterprise, 2026-12-27. Adapted from charleskleinman/OStimGTA
// 5.7.0 baf15f5f, src/audio_engine.h. See NOTICE.md for attribution.
// AE bounds the PCM input, gates quiet clips and preserves 50 Hz at odd rates.
#pragma once
#include "voice.hpp"
#include <cstring>

namespace ae::game::voice {
inline LipSyncClip buildLipSyncEnvelopeFromMono(const std::vector<float>& mono, uint32_t sampleRate) {
    LipSyncClip out{};
    if (mono.empty() || sampleRate < 8000u || sampleRate > 192000u) return out;

    // Derive each boundary from the original rate (e.g. 11025 Hz) to
    // avoid accumulating a fraction of a sample every 20 ms.
    const size_t numFrames = std::min<size_t>((mono.size() * 50u + sampleRate - 1u) / sampleRate,
                                                LipSyncClip::kMaxFrames);

    // Sample-rate-invariant 1-pole filters for spectral tilt:
    //   HPF > 2800 Hz captures unvoiced consonants/sibilants; LPF < 700 Hz captures voiced F0+F1 vowels.
    constexpr float kTwoPi = 6.28318530717958647692f;
    const float dt   = 1.0f / static_cast<float>(sampleRate);
    const float rcHi = 1.0f / (kTwoPi * 2800.0f);
    const float aHi  = rcHi / (rcHi + dt);
    const float rcLo = 1.0f / (kTwoPi * 700.0f);
    const float aLo  = dt / (rcLo + dt);

    std::vector<float> rms(numFrames, 0.0f);
    std::vector<float> funRaw(numFrames, 0.5f);
    std::vector<float> tilt(numFrames, 0.0f);
    float maxRms = 0.0f;
    float hp     = 0.0f;
    float lp     = 0.0f;
    float prevX  = mono[0];

    for (size_t f = 0; f < numFrames; ++f) {
        const size_t start = f * sampleRate / 50u;
        const size_t end   = std::min<size_t>((f + 1u) * sampleRate / 50u, mono.size());
        const size_t n     = end - start;
        if (n == 0) continue;

        double sumSq = 0.0;
        double sumHi = 0.0;
        double sumLo = 0.0;
        size_t zc    = 0;
        float  prev  = mono[start];
        for (size_t i = start; i < end; ++i) {
            const float s = mono[i];
            hp    = aHi * (hp + s - prevX);
            lp    = lp + aLo * (s - lp);
            prevX = s;
            sumSq += static_cast<double>(s) * static_cast<double>(s);
            sumHi += static_cast<double>(hp) * static_cast<double>(hp);
            sumLo += static_cast<double>(lp) * static_cast<double>(lp);
            if ((s >= 0.0f && prev < 0.0f) || (s < 0.0f && prev >= 0.0f)) {
                ++zc;
            }
            prev = s;
        }
        const float r = static_cast<float>(std::sqrt(sumSq / static_cast<double>(n)));
        const float h = static_cast<float>(std::sqrt(sumHi / static_cast<double>(n)));
        const float l = static_cast<float>(std::sqrt(sumLo / static_cast<double>(n)));
        rms[f]  = r;
        tilt[f] = h / std::max(h + l, 1e-6f);
        if (r > maxRms) maxRms = r;

        // Effective zero-crossing frequency: lower (<450 Hz) -> rounded "oo"/"mm" funnel;
        // higher (>1100 Hz) -> wide open "ah" / breathy gasp.
        const float zcrHz = (static_cast<float>(zc) / static_cast<float>(n)) * static_cast<float>(sampleRate) * 0.5f;
        const float open01 = std::clamp((zcrHz - 260.0f) / 1150.0f, 0.0f, 1.0f);
        funRaw[f] = 1.0f - open01;
    }

    if (maxRms <= 0.010f) return out;
    const float gate  = std::max(0.010f, maxRms * 0.08f);
    const float denom = std::max(1e-4f, maxRms - gate);

    std::vector<float> norm(numFrames, 0.0f);
    for (size_t f = 0; f < numFrames; ++f) {
        if (rms[f] > gate) {
            const float lin = std::clamp((rms[f] - gate) / denom, 0.0f, 1.0f);
            norm[f] = std::pow(lin, 0.72f);
        }
    }

    // Crisp 3-tap syllable envelope (speech)
    std::vector<float> ampSpeech(numFrames, 0.0f);
    for (size_t f = 0; f < numFrames; ++f) {
        const float aPrev = (f > 0) ? norm[f - 1] : norm[f];
        const float aNext = (f + 1 < numFrames) ? norm[f + 1] : norm[f];
        ampSpeech[f] = std::clamp(0.25f * aPrev + 0.50f * norm[f] + 0.25f * aNext, 0.0f, 1.0f);
    }

    // Acoustic speech-vs-moan classification:
    //   Moans/gasps/climax: sustained vocalic swells, steady spectral tilt (low tSpan & |dT|), slow modulation.
    //   Speech:  rapid vowel<->consonant alternation (high tSpan & |dT|), 3-8 Hz syllable dips.
    std::vector<float> activeTilts;
    activeTilts.reserve(numFrames);
    double sumDt = 0.0;
    size_t cntDt = 0;
    double sumFastMod = 0.0;
    size_t cntActive = 0;

    for (size_t f = 0; f < numFrames; ++f) {
        if (ampSpeech[f] > 0.10f) {
            activeTilts.push_back(tilt[f]);
            ++cntActive;
            const size_t lo = (f > 6) ? (f - 6) : 0;
            const size_t hi = std::min(numFrames, f + 7);
            float avg = 0.0f;
            for (size_t k = lo; k < hi; ++k) avg += ampSpeech[k];
            avg /= static_cast<float>(hi - lo);
            sumFastMod += std::fabs(ampSpeech[f] - avg);
        }
        if (f > 0 && ampSpeech[f] > 0.12f && ampSpeech[f - 1] > 0.12f) {
            sumDt += std::fabs(tilt[f] - tilt[f - 1]);
            ++cntDt;
        }
    }

    float tSpan = 0.0f;
    if (activeTilts.size() >= 5u) {
        std::sort(activeTilts.begin(), activeTilts.end());
        const size_t i95 = std::min(activeTilts.size() - 1u, (activeTilts.size() * 95u) / 100u);
        const size_t i10 = (activeTilts.size() * 10u) / 100u;
        tSpan = activeTilts[i95] - activeTilts[i10];
    }
    const float meanDt  = (cntDt > 0) ? static_cast<float>(sumDt / static_cast<double>(cntDt)) : 0.0f;
    const float fastMod = (cntActive > 0) ? static_cast<float>(sumFastMod / static_cast<double>(cntActive)) : 0.0f;

    // Sharp consonant/syllable valley closures per active second
    size_t closures = 0;
    size_t lastC    = 0;
    for (size_t f = 2; f + 2 < numFrames; ++f) {
        if (closures > 0 && f < lastC + 4u) continue;
        float leftPk = 0.0f, rightPk = 0.0f;
        const size_t lStart = (f > 4u) ? (f - 4u) : 0u;
        for (size_t k = lStart; k < f; ++k) leftPk = std::max(leftPk, ampSpeech[k]);
        const size_t rEnd = std::min(numFrames, f + 5u);
        for (size_t k = f + 1u; k < rEnd; ++k) rightPk = std::max(rightPk, ampSpeech[k]);
        const float minPk = std::min(leftPk, rightPk);
        if (minPk > 0.35f && ampSpeech[f] < minPk - 0.22f) {
            ++closures;
            lastC = f;
        }
    }
    const float activeDurSec = std::max(static_cast<float>(cntActive) * 0.02f, 0.25f);
    const float closureRate  = static_cast<float>(closures) / activeDurSec;

    const float sTspan = std::clamp((tSpan - 0.34f) / 0.30f, 0.0f, 1.0f);
    const float sDt    = std::clamp((meanDt - 0.038f) / 0.024f, 0.0f, 1.0f);
    const float sMod   = std::clamp((fastMod - 0.125f) / 0.065f, 0.0f, 1.0f);
    const float sCr    = std::clamp((closureRate - 1.2f) / 2.0f, 0.0f, 1.0f);
    const float speech01 = std::clamp(0.40f * sTspan + 0.30f * sDt + 0.15f * sMod + 0.15f * sCr, 0.0f, 1.0f);
    out.speechiness = static_cast<uint8_t>(std::lround(speech01 * 255.0f));

    // Slow sustained moan envelope with peak-hold (~480ms):
    //   When moaning, the mouth opens smoothly (~90ms) and STAYS open across short breaths (<480ms)
    //   instead of partially closing and reopening (which creates a "talking" effect).
    //   Only after a genuine pause (>480ms) does it gently relax (~800ms).
    std::vector<float> ampMoanRaw(numFrames, 0.0f);
    float env = 0.0f;
    int   holdLeft = 0;
    constexpr int kMoanHoldFrames = 24;  // 480 ms peak-hold across short breaths
    for (size_t f = 0; f < numFrames; ++f) {
        const float target = norm[f];
        if (target >= env) {
            env += 0.22f * (target - env);
            if (target > 0.18f) holdLeft = kMoanHoldFrames;
        } else if (holdLeft > 0) {
            // Short breath / micro-dip: keep mouth open with only tiny natural breath float (<8% over 200ms)
            --holdLeft;
            env += 0.008f * (target - env);
        } else {
            // Genuine pause / end of vocalization: gentle slow melt
            env += 0.025f * (target - env);
        }
        ampMoanRaw[f] = env;
    }
    std::vector<float> ampMoan(numFrames, 0.0f);
    for (size_t f = 0; f < numFrames; ++f) {
        auto at = [&](int idx) {
            return ampMoanRaw[static_cast<size_t>(std::clamp(idx, 0, static_cast<int>(numFrames) - 1))];
        };
        const int fi = static_cast<int>(f);
        ampMoan[f] = std::clamp(
            0.12f * at(fi - 2) + 0.22f * at(fi - 1) + 0.32f * at(fi) + 0.22f * at(fi + 1) + 0.12f * at(fi + 2),
            0.0f, 1.0f);
    }

    // Smooth vowel rounding:
    //   Speech: 5-tap smooth tracks crisp vowel shifts (oo vs ah).
    //   Moan:   15-tap (~300ms) heavy low-pass prevents rapid lip-shape flapping during sustained moans.
    out.frames.resize(numFrames);
    for (size_t f = 0; f < numFrames; ++f) {
        const float aFinal = std::clamp(ampMoan[f] + (ampSpeech[f] - ampMoan[f]) * speech01, 0.0f, 1.0f);

        // Speech funnel (5-tap)
        const size_t sLo = (f > 2u) ? (f - 2u) : 0u;
        const size_t sHi = std::min(numFrames, f + 3u);
        float fSpeech = 0.0f;
        for (size_t k = sLo; k < sHi; ++k) fSpeech += funRaw[k];
        fSpeech /= static_cast<float>(sHi - sLo);

        // Moan funnel (15-tap, gently centered toward soft relaxed rounding)
        const size_t mLo = (f > 7u) ? (f - 7u) : 0u;
        const size_t mHi = std::min(numFrames, f + 8u);
        float fMoan = 0.0f;
        for (size_t k = mLo; k < mHi; ++k) fMoan += funRaw[k];
        fMoan /= static_cast<float>(mHi - mLo);
        fMoan = 0.35f + 0.35f * fMoan;

        const float fFinal = std::clamp(fMoan + (fSpeech - fMoan) * speech01, 0.0f, 1.0f);

        out.frames[f].amp    = static_cast<uint8_t>(std::lround(aFinal * 255.0f));
        out.frames[f].funnel = static_cast<uint8_t>(std::lround(fFinal * 255.0f));
    }
    return out;
}

inline LipSyncClip buildLipSyncEnvelopeFromInt16(const uint8_t* pcmBytes,
                                                 size_t byteCount,
                                                 uint16_t channels,
                                                 uint32_t sampleRate) {
    if (!pcmBytes || byteCount < 2u || channels == 0u || channels > 2u) return {};
    const size_t frameBytes = static_cast<size_t>(channels) * 2u;
    if (sampleRate < 8000u || sampleRate > 192000u || byteCount % frameBytes) return {};
    const size_t numSamples = byteCount / frameBytes;
    if (numSamples > LipSyncClip::kMaxFrames * sampleRate / 50u) return {};
    if (numSamples == 0) return {};

    std::vector<float> mono(numSamples);
    constexpr float kInv32768 = 1.0f / 32768.0f;
    if (channels == 1u) {
        for (size_t i = 0; i < numSamples; ++i) {
            int16_t s = 0;
            std::memcpy(&s, pcmBytes + i * 2u, 2u);
            mono[i] = static_cast<float>(s) * kInv32768;
        }
    } else {
        for (size_t i = 0; i < numSamples; ++i) {
            int16_t l = 0, r = 0;
            std::memcpy(&l, pcmBytes + i * 4u, 2u);
            std::memcpy(&r, pcmBytes + i * 4u + 2u, 2u);
            mono[i] = 0.5f * (static_cast<float>(l) + static_cast<float>(r)) * kInv32768;
        }
    }
    return buildLipSyncEnvelopeFromMono(mono, sampleRate);
}
} // namespace ae::game::voice
