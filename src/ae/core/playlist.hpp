#pragma once
#include "select.hpp"
#include <array>
#include <cstddef>
#include <cstdint>

namespace ae::playlist {
// Entries are complete user choices. A repeated choice is not a duplicate key.
// Only package and local stem survive a reload, never a catalog or actor handle.
constexpr size_t slots=8, maxItems=64, maxStages=256;
constexpr unsigned maxCycles=9;
using Series=std::vector<SceneKey>;
struct Entry {
    Series stages;
    unsigned cycles=1;
    bool operator==(const Entry&) const = default;
};
using List=std::vector<Entry>;
using Library=std::array<List,slots>;
enum class Edit { append, earlier, later, shorter, longer, erase };
bool valid(const Entry& entry);
bool edit(List& list,Edit op,size_t row=0,Entry entry={});

// The game adapter acknowledges the actual actor tracks and supplies progress
// in fractions of a clip. No system clock, roster, scene exit or consumer side
// effect belongs here. A single sample can advance at most one stage.
class Cursor {
    size_t item_{},stage_{};
    double elapsed_{};
    bool running_{}, paused_{};
public:
    bool begin(const List& list);
    bool active() const { return running_; }
    bool paused() const { return paused_; }
    size_t item() const { return item_; }
    size_t stage() const { return stage_; }
    double elapsed() const { return elapsed_; }
    void stop() { *this={}; }
    void toggle() { if (running_) paused_=!paused_; }
    const SceneKey* target(const List& list) const;
    enum class Result { waiting, change, complete, invalid };
    Result sample(const List& list,double fraction,bool confirmed);
};
}
