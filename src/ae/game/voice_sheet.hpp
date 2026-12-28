// A renderable snapshot of the voice panel. No native handle or audio buffer.
#pragma once
#include <string>
#include <cstdint>
#include <vector>

namespace ae::game {
struct VoiceLabel {
    bool valid{};
    std::string pack;
    int volume{-1};
};
struct VoiceSheet {
    std::vector<VoiceLabel> cast;
    bool enabled{true};
    int strength{100};
    uint64_t revision{};
};
}
