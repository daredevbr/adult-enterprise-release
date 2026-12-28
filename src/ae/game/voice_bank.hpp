// SPDX-License-Identifier: GPL-3.0-only
// Adult Enterprise, 2026-12-27. WAV validation, selection and fallback
// adapted from charleskleinman/OStimGTA 5.7.0 baf15f5f, src/audio_engine.h.
// AE accepts only a flat, declared voice tree. See NOTICE.md for attribution.
#pragma once
#include "voice_signal.hpp"
#include <list>
#include <map>
#include <span>
#include <string>
#include <utility>

namespace ae::game::voice {
inline std::string lower(std::string_view value) {
    std::string out(value);
    for (char& c : out) if (c >= 'A' && c <= 'Z') c = static_cast<char>(c - 'A' + 'a');
    return out;
}

inline bool allowedPack(std::string_view name) {
    if (name.empty() || name.size() > 48 ||
        name.find_first_not_of("ABCDEFGHIJKLMNOPQRSTUVWXYZabcdefghijklmnopqrstuvwxyz0123456789_-")
        != std::string_view::npos) return false;
    const auto key = lower(name);
    if (key == "default" || key == "random" || key == "con" || key == "aux" ||
        key == "prn" || key == "nul") return false;
    return !(key.size() == 4 && (key.starts_with("com") || key.starts_with("lpt")) &&
             key[3] >= '0' && key[3] <= '9');
}

struct Wave {
    uint32_t rate{};
    uint16_t channels{};
    std::vector<uint8_t> pcm;
    LipSyncClip lip;
    // Nonempty only for an indexed voice in a custom pack.
    std::wstring source;
    uint32_t bytes{};
    uint64_t modified{};
    bool invalid{};

    float durationMs() const {
        return static_cast<float>(pcm.size()) * 500.f / static_cast<float>(rate * channels);
    }
};

// Loose actor/effects files from previous editions can be longer or have a
// higher sample rate. They keep playing, but do not get partial lip envelopes.
inline bool decode(std::span<const uint8_t> raw, bool custom, bool vocal, Wave& out) {
    if (raw.size() < 44 || raw.size() > 32u * 1024u * 1024u ||
        std::memcmp(raw.data(), "RIFF", 4) || std::memcmp(raw.data()+8, "WAVE", 4)) return false;
    const auto read16 = [&](size_t at) {
        uint16_t n{};
        std::memcpy(&n,raw.data()+at,2);
        return n;
    };
    const auto read32 = [&](size_t at) {
        uint32_t n{};
        std::memcpy(&n,raw.data()+at,4);
        return n;
    };
    if (read32(4) != raw.size()-8) return false;
    Wave result{};
    std::span<const uint8_t> bytes;
    for (size_t pos=12; pos<raw.size();) {
        if (raw.size()-pos<8) return false;
        const auto* id = raw.data()+pos;
        const size_t size = read32(pos+4);
        pos += 8;
        const size_t padded = size + (size & 1u);
        if (padded > raw.size()-pos) return false;
        if (!std::memcmp(id,"fmt ",4)) {
            if (result.rate || size<16) return false;
            const auto tag = read16(pos);
            if (tag == 0xfffe && !custom && size>=40) {
                // KSDATAFORMAT_SUBTYPE_PCM
                constexpr uint8_t pcmGuid[16]{1,0,0,0,0,0,0x10,0,0x80,0,0,0xaa,0,0x38,0x9b,0x71};
                if (std::memcmp(raw.data()+pos+24,pcmGuid,16)) return false;
            } else if (tag != 1) return false;
            result.channels = read16(pos+2);
            result.rate = read32(pos+4);
            if ((result.channels!=1 && result.channels!=2) ||
                result.rate<8000u || result.rate>(custom ? 48000u : 192000u) ||
                read16(pos+14)!=16) return false;
            const auto align = read16(pos+12);
            const auto avg = read32(pos+8);
            if (((custom || align) && align!=result.channels*2u) ||
                ((custom || avg) && avg!=result.rate*result.channels*2u)) return false;
        } else if (!std::memcmp(id,"data",4)) {
            if (!size || !bytes.empty()) return false;
            bytes = raw.subspan(pos,size);
        }
        pos += padded;
    }
    if (!result.rate || bytes.empty() || bytes.size()%(result.channels*2u)) return false;
    const auto frames = bytes.size()/(result.channels*2u);
    if (custom && frames > result.rate * LipSyncClip::kMaxFrames / 50u) return false;
    if (vocal) result.lip = buildLipSyncEnvelopeFromInt16(
        bytes.data(), bytes.size(), result.channels, result.rate);
    result.pcm.assign(bytes.begin(),bytes.end());
    out = std::move(result);
    return true;
}

struct Pool {
    std::vector<Wave> clips;
    size_t last{SIZE_MAX};
    bool usable() const {
        return std::any_of(clips.begin(),clips.end(),[](const Wave& c){ return !c.invalid; });
    }
    Wave* choose(uint32_t random) {
        if (clips.empty()) return nullptr;
        size_t index = random % clips.size();
        if (index==last && clips.size()>1) index = (index+1+(random/clips.size())%(clips.size()-1)) % clips.size();
        for (size_t tried=0; tried<clips.size(); ++tried) {
            if (!clips[index].invalid && index!=last) {
                last=index;
                return &clips[index];
            }
            index=(index+1)%clips.size();
        }
        return last<clips.size() && !clips[last].invalid ? &clips[last] : nullptr;
    }
};

struct Pack {
    std::string display;
    std::map<std::string, Pool, std::less<>> categories;

    bool supports(bool female) const {
        for (const auto& [cat,pool] : categories)
            if (pool.usable() && (cat=="kiss" || cat=="laugh" ||
                cat.ends_with(female ? "_f" : "_m"))) return true;
        return false;
    }

    Pool* find(std::string_view cat) {
        auto it = categories.find(cat);
        if (it==categories.end() || !it->second.usable()) return nullptr;
        return &it->second;
    }

    Pool* resolve(VoiceKind kind, bool female, float& pitch) {
        if (kind==VoiceKind::kiss) return find("kiss");
        if (kind==VoiceKind::laugh) return find("laugh");
        if (kind==VoiceKind::climax) return find(female ? "climax_f" : "climax_m");
        if (kind==VoiceKind::none) return nullptr;
        if (kind==VoiceKind::muffled) {
            if (auto* pool = find(female ? "moan_muffled_f" : "moan_muffled_m")) return pool;
        } else if (kind==VoiceKind::intense) {
            if (auto* pool = find(female ? "moan_intense_f" : "moan_intense_m")) return pool;
        }
        auto* base = find(female ? "moan_f" : "moan_m");
        if (base && kind==VoiceKind::muffled) pitch *= .88f;
        return base;
    }
};

struct Bank {
    Pack builtin;
    std::map<std::string, Pack, std::less<>> packs;
    size_t total{};

    std::vector<std::string> list(bool female) const {
        std::vector<std::string> names{"default"};
        for (const auto& [key,pack] : packs)
            if (pack.supports(female)) names.push_back(pack.display);
        if (names.size()>1) names.emplace_back("random");
        return names;
    }

    Pool* resolve(VoiceKind kind, bool female, std::string_view selected,
                  uint32_t random, float& pitch) {
        const auto key = lower(selected);
        if (key=="random") {
            // Reservoir sampling picks only playable categories, including
            // the built-in if it exists. No frame-time allocation of a list.
            Pool* chosen{};
            size_t n{};
            const float original=pitch;
            const auto consider = [&](Pack& pack) {
                float ratio=original;
                if (auto* p=pack.resolve(kind,female,ratio)) {
                    random=1664525u*random+1013904223u;
                    ++n;
                    if (random % n == 0) { chosen=p; pitch=ratio; }
                }
            };
            consider(builtin);
            for (auto& [name,pack] : packs) consider(pack);
            return chosen;
        }
        const auto pack=packs.find(key);
        if (pack!=packs.end())
            if (auto* pool=pack->second.resolve(kind,female,pitch)) return pool;
        return builtin.resolve(kind,female,pitch);
    }
};

// Custom PCM is copied into the legacy process buffer before playback. The
// compact lip data is retained in its stable pool slot even after PCM eviction.
// No path or mutable cache entry is borrowed by an XAudio callback.
struct Cache {
    static constexpr size_t capacity = 32u*1024u*1024u;
    size_t bytes{};
    std::list<Wave*> recent;

    template<class Read>
    bool prepare(Wave& clip, Read&& read) {
        if (clip.invalid) return false;
        if (clip.source.empty()) return !clip.pcm.empty();
        if (!clip.pcm.empty()) {
            auto it=std::find(recent.begin(),recent.end(),&clip);
            if (it!=recent.end()) recent.splice(recent.begin(),recent,it);
            return true;
        }
        Wave loaded{};
        if (!read(clip,loaded) || loaded.pcm.empty() || loaded.pcm.size()>capacity) {
            clip.invalid=true;
            return false;
        }
        while (bytes+loaded.pcm.size()>capacity && !recent.empty()) {
            auto* victim=recent.back();
            recent.pop_back();
            bytes-=victim->pcm.size();
            std::vector<uint8_t>().swap(victim->pcm);
        }
        if (clip.rate==0) clip.lip=std::move(loaded.lip);
        clip.rate=loaded.rate;
        clip.channels=loaded.channels;
        clip.pcm=std::move(loaded.pcm);
        recent.push_front(&clip);
        bytes+=clip.pcm.size();
        return true;
    }
};
} // namespace ae::game::voice
