// Adult Enterprise, 2026-12-27. Adapted from OStimGTA 5.7.0, baf15f5
// updateAutoSpeedByExcitement (GPL-3.0-only). See NOTICE.md.
#pragma once
#include <algorithm>
#include <cmath>

namespace ae::game {
// One visit to one animation. No simulation, audio or game clock here.
struct SceneRhythm {
    static constexpr float interval=2.f;
    float entry{};
    float remaining=interval;
    bool manual{};

    void enter(float peak) {
        entry=std::clamp(peak,0.f,88.f);
        remaining=interval;
        manual=false;
    }

    void confirmed(float seconds) {
        remaining=std::max(0.f,remaining-seconds);
    }

    int next(float peak,int base,int count,int current) {
        if (manual || remaining>0.f || count<2 || !std::isfinite(peak)) return current;
        base=std::clamp(base,0,count-1);
        const int steps=count-1-base;
        if (steps==0) return current;
        if (peak<entry-2.f) entry=std::clamp(peak,0.f,88.f);
        const float progress=std::clamp((peak-entry)/(95.f-entry),0.f,1.f);
        const int desired=base+std::min(steps,int(std::floor(progress*float(steps+1))));
        if (desired==current) return current;
        // A missing rate must not provoke an expensive track lookup on every frame.
        remaining=interval;
        return current+(desired>current?1:-1);
    }
};
} // namespace ae::game
