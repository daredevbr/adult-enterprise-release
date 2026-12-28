// SPDX-License-Identifier: GPL-3.0-only
// Adult Enterprise, 2026-12-27. Voice identity, routing and script-thread sampling.
// Adapted envelope timing and fades from charleskleinman/OStimGTA 5.7.0,
// baf15f5f, src/{audio,facial}_engine.h. See NOTICE.md for attribution.
#pragma once
#include <algorithm>
#include <array>
#include <cmath>
#include <cstdint>
#include <string_view>
#include <type_traits>
#include <vector>

namespace ae::game {

// Only presentation. A contact, slot number or spatial match cannot become an
// owner. The visit serial distinguishes manual scenes (no external ticket).
struct VoiceOwner {
    uint64_t a{}, b{}, model{}, generation{}, ticket{}, scene{};
    constexpr bool valid() const { return (a || b) && model && generation && scene; }
    constexpr bool operator==(const VoiceOwner&) const = default;
};

struct VoiceRequest {
    VoiceOwner owner{};
    bool female{};
    float excitement{};        // 0..100
    float volume{-1.f};        // -1 inherits, 0 mutes
    std::string_view pack{};   // borrowed only during dispatch
    bool sync{true};
    float strength{1.f};
};

enum class VoiceKind : uint8_t { none, moan, muffled, intense, climax, kiss, laugh };

struct VoicePose {
    VoiceOwner owner{};
    uint64_t sampledAt{};
    VoiceKind kind{};
    float amp{}, funnel{}, speech{}, strength{};
    bool active() const { return owner.valid() && kind != VoiceKind::none && strength > 0.f; }
    // A stalled script must not leave the last vowel on the render thread.
    bool current(uint64_t now) const {
        return active() && now >= sampledAt && now - sampledAt <= 150;
    }
};
static_assert(std::is_trivially_copyable_v<VoicePose>);

namespace voice {
inline float level(float value) {
    return std::isfinite(value) ? std::clamp(value, 0.f, 1.f) : 0.f;
}

inline float gain(const VoiceRequest& v, float master, float female, float male) {
    const float scale = v.owner.valid() && v.volume >= 0.f ? v.volume : v.female ? female : male;
    return level(master) * level(scale);
}

inline VoiceKind identify(std::string_view name, VoiceRequest& request) {
    if (name == "kiss") return VoiceKind::kiss;
    if (name == "laugh") return VoiceKind::laugh;
    // Legacy callbacks and built-in category keys carry the profile suffix.
    if (name.ends_with("_m") || name.ends_with("_f")) {
        request.female = name.ends_with("_f");
        name.remove_suffix(2);
    }
    if (name == "moan")
        return std::isfinite(request.excitement) && request.excitement >= 70.f
            ? VoiceKind::intense : VoiceKind::moan;
    if (name == "moan_muffled") return VoiceKind::muffled;
    if (name == "moan_intense") return VoiceKind::intense;
    if (name == "climax") return VoiceKind::climax;
    return VoiceKind::none;
}

struct LipSyncFrame {
    uint8_t amp{}, funnel{};
};
struct LipSyncClip {
    static constexpr int kFrameMs = 20;
    static constexpr size_t kMaxFrames = 512;
    uint8_t speechiness{};
    std::vector<LipSyncFrame> frames;
};

inline float ease(float t) {
    t = level(t);
    return t * t * (3.f - 2.f * t);
}

inline float release(float t) {
    return (1.f - ease(t)) * (1.f - .35f * level(t));
}

// Script-thread only. Clip storage belongs to the immutable loaded bank.
// Clear these records before the bank on reload. No pointer reaches a hook,
// an XAudio callback or the process-persistent audio context.
struct Track {
    VoiceOwner owner{};
    VoiceKind kind{};
    const LipSyncClip* envelope{};
    VoicePose carry{};
    uint64_t start{}, fadeStart{};
    float duration{}, pitch{1.f}, strength{}, volume{};
    bool fading{};
    bool female{};
    float overrideGain{-1.f};

    float fade(uint64_t now) const {
        if (!fading || now <= fadeStart) return 1.f;
        const float left = level(1.f - static_cast<float>(now - fadeStart) / 180.f);
        return left * left;
    }

    VoicePose sample(uint64_t now) const {
        if (!envelope || envelope->frames.empty() || fading || now < start || volume<=.001f) return {};
        constexpr float byte = 1.f / 255.f;
        const float elapsed = static_cast<float>(now - start);
        const float speech = envelope->speechiness * byte;
        const float tail = std::lerp(1150.f, 120.f, speech);
        if (elapsed >= duration + tail) return {};
        const auto& frames = envelope->frames;
        const float frame = std::min(static_cast<float>(frames.size() - 1),
                                     elapsed * pitch / LipSyncClip::kFrameMs);
        const auto i = static_cast<size_t>(frame);
        const auto& a = frames[i];
        const auto& b = frames[std::min(i + 1, frames.size() - 1)];
        const float t = frame - static_cast<float>(i);
        VoicePose pose{owner, now, kind, std::lerp(a.amp * byte, b.amp * byte, t),
                       std::lerp(a.funnel * byte, b.funnel * byte, t), speech, strength};
        pose.amp *= ease(elapsed / std::lerp(80.f, 30.f, speech));
        pose.amp *= release((elapsed - duration) / tail);
        if (carry.active()) {
            const float old = carry.amp * release(elapsed / std::lerp(1150.f, 260.f, carry.speech));
            const float ratio = .5f * std::min(old, pose.amp) / std::max(.0001f, std::max(old, pose.amp));
            const float weight = old > pose.amp ? 1.f - ratio : ratio;
            pose.amp = std::max(old, pose.amp);
            pose.funnel = std::lerp(pose.funnel, carry.funnel, weight);
            pose.speech = std::lerp(pose.speech, carry.speech, weight);
        }
        return pose;
    }
};

template<size_t Count>
struct Playback {
    std::array<Track, Count> tracks{};

    VoicePose sample(const VoiceOwner& owner, uint64_t now) const {
        if (owner.valid()) {
            for (const auto& t : tracks)
                if (t.owner == owner && !t.fading) return t.sample(now);
        }
        return {};
    }

    // Commit only once XAudio has actually accepted AND started the buffer.
    void started(size_t index, const VoiceRequest& v, VoiceKind kind, const LipSyncClip& clip,
                 float durationMs, float pitch, float volume, uint64_t now, VoicePose held={}) {
        if (index >= Count) return;
        const auto previous = held.owner == v.owner && held.current(now) ? held : sample(v.owner, now);
        tracks[index] = {};
        if (!v.owner.valid() || kind == VoiceKind::none || volume <= 0.f) return;
        for (auto& old : tracks) {
            if (old.owner == v.owner && !old.fading) {
                old.fading = true;
                old.fadeStart = now;
            }
        }
        const float strength = std::isfinite(v.strength) ? std::clamp(v.strength, 0.f, 2.f) : 1.f;
        const auto* lip = v.sync && strength > 0.f && !clip.frames.empty() ? &clip : nullptr;
        tracks[index] = {v.owner, kind, lip, previous, now, 0, durationMs,
                         pitch, strength, volume, false, v.female,
                         v.volume>=0.f ? level(v.volume) : -1.f};
    }
};
} // namespace voice
} // namespace ae::game
