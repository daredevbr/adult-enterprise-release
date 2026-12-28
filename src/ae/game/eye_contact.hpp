// Adult Enterprise, 2026-12-23. Eye-frame convention and limits adapted from
// OStimGTA v5.0.0 (GPL-3.0-only). See NOTICE.md.
#pragma once

#include <algorithm>
#include "pose_sample.hpp"
#include <cmath>
#include <cstdint>

namespace ae::game::eyes {
struct Frame {
    float origin[3]{}, forward[3]{}, up[3]{};
    uint64_t binding{};
    uintptr_t skeleton{};
    double seconds{};
};

inline float dot(const float a[3], const float b[3]) {
    return a[0]*b[0] + a[1]*b[1] + a[2]*b[2];
}

inline bool valid(const Frame& f) {
    const auto ff = dot(f.forward, f.forward);
    const auto uu = dot(f.up, f.up);
    return f.binding && f.skeleton && std::isfinite(f.seconds) &&
        std::isfinite(dot(f.origin, f.origin)) &&
        ff > .99f && ff < 1.01f && uu > .99f && uu < 1.01f &&
        std::abs(dot(f.forward, f.up)) < .01f;
}

// One completed pose per compact slot. Never wait for the other thread. The
// animation binding changes on rebind even when the game recycles an address.
class Channel {
public:
    void publish(const Frame& frame) {
        if (std::isfinite(frame.seconds)) channel_.publish(frame);
    }
    bool read(uint64_t binding, uintptr_t skel, double now, Frame& out) const {
        Frame frame{};
        if (!channel_.read(frame)) return false;
        const double age = now - frame.seconds;
        if (binding != frame.binding || skel != frame.skeleton || !(age >= 0 && age <= .35) ||
            !valid(frame)) return false;
        out = frame;
        return true;
    }
private:
    PoseSample<Frame> channel_;
};

inline float smooth(float value) {
    const float x = std::clamp(value, 0.f, 1.f);
    return x*x*(3.f - 2.f*x);
}

struct Choice {
    uint64_t binding{};
    float pitch{}, yaw{}, cost{};

    // Both vectors are computed from the current head, including its roll.
    // At the edge of the cone or range, return progressively toward neutral.
    void consider(const Frame& self, const Frame& other, uint64_t previous, bool paired) {
        if (self.binding == other.binding || self.skeleton == other.skeleton ||
            !valid(self) || !valid(other) || std::abs(self.seconds-other.seconds) > .15) return;
        float d[3];
        for (int i=0; i<3; ++i) d[i] = other.origin[i]-self.origin[i];
        const float distance = std::sqrt(dot(d,d));
        if (!(distance >= .08f && distance < 2.60f)) return;
        const auto& u = self.up;
        const auto& f = self.forward;
        const float left[3]{u[1]*f[2] - u[2]*f[1], u[2]*f[0] - u[0]*f[2], u[0]*f[1] - u[1]*f[0]};
        const float front = dot(f,d)/distance;
        const float weight = smooth((front-.05f)/.33f)*(1.f-smooth((distance-1.8f)/.8f));
        if (!(weight > .01f)) return;
        // Prefer an authored interaction and resist small frame-to-frame ties.
        const float penalty = (paired ? .35f : 1.f) * (previous == other.binding ? .78f : 1.f);
        const float score = distance * (1.5f-std::clamp(front,0.f,1.f)) * penalty;
        if (binding && score >= cost) return;
        const float side = dot(left,d)/distance;
        const float vertical = dot(u,d)/distance;
        yaw = weight * std::clamp(std::atan2(side, front)/.77f, -.95f, .95f);
        pitch = weight * std::clamp(std::atan2(vertical, std::hypot(front, side))/.51f, -.85f, .95f);
        binding = other.binding;
        cost = score;
    }
};
} // namespace ae::game::eyes
