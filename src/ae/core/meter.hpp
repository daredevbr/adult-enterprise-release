#pragma once
#include <algorithm>
#include <cmath>

namespace ae::core {
// Value object owned by a scene, copied to the UI snapshot. It never owns
// playback time, the consumer's activeMs or the post-climax timer.
class MeterRate {
    int index_=2;
    bool paused_{};
public:
    bool adjust(int direction) noexcept {
        if (direction==0) { paused_=!paused_; return true; }
        if (direction!=-1 && direction!=1) return false;
        const int next=std::clamp(index_+direction,0,4);
        if (index_==next) return false;
        index_=next;
        return true;
    }
    bool paused() const noexcept { return paused_; }
    float multiplier() const noexcept {
        constexpr float values[]{.25f,.5f,1.f,1.5f,2.f};
        return values[index_];
    }
    const char* label(bool comma) const noexcept {
        constexpr const char* plain[]{"0.25×","0.5×","1.0×","1.5×","2.0×"};
        constexpr const char* local[]{"0,25×","0,5×","1,0×","1,5×","2,0×"};
        return comma?local[index_]:plain[index_];
    }
    float advance(float current,float maximum,float delta) const noexcept {
        if (paused_ || !std::isfinite(delta) || !std::isfinite(maximum)) return current;
        if (delta<=0) return std::max(0.f,current+delta);
        // A lower cap on the next action must not discard a saved balance.
        const float cap=std::min(100.f,maximum);
        return current<cap?std::min(cap,current+delta*multiplier()):current;
    }
};
}
