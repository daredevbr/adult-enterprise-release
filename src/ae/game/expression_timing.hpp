// Adult Enterprise, 2026-12-23. Adapted from OStimGTA v5.0.0 (GPL-3.0-only).
// These values drive presentation only. They do not adjust the AE meter,
// the clip clock, game input, activeMs or the lifetime of a reservation.
#pragma once
#include <algorithm>
#include <cmath>

namespace ae::game {
struct ExpressionTiming {
    static constexpr float recoverySeconds = 7.5f;
    float stamina{1.f};
    float peak{-1.f};
    float recoveryLeft{};

    void start() {
        peak = 0.f;
        recoveryLeft = 0.f;
    }
    void progress(float elapsed, float remaining, float duration) {
        stamina = std::max(.15f, stamina - .065f * elapsed);
        peak = std::clamp(1.f - remaining / duration, 0.f, 1.f);
        if (remaining <= 0.f) {
            peak = -1.f;
            recoveryLeft = recoverySeconds;
        }
    }
    void breathe(float elapsed, float speed, bool active, bool idle) {
        const bool cooling = recoveryLeft > 0;
        recoveryLeft = std::max(0.f, recoveryLeft - elapsed);
        const float rate = cooling ? .048f :
            active && speed >= 1.15f ? -(.011f + .014f*std::min(speed-1.f,1.5f)) :
            idle ? .040f : .016f;
        stamina = std::clamp(stamina + elapsed*rate, .15f, 1.f);
    }
    float recovery() const {
        return recoveryLeft > 0 ? 1.f - recoveryLeft/recoverySeconds : -1.f;
    }
};
} // namespace ae::game
