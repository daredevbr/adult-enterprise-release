#include "playlist.hpp"
#include <algorithm>
#include <cmath>
#include <utility>

namespace ae::playlist {
bool valid(const Entry& entry) {
    if (!entry.cycles || entry.cycles>maxCycles || entry.stages.empty() ||
        entry.stages.size()>maxStages) return false;
    std::set<SceneKey> visited;
    for (const auto& step:entry.stages)
        if (step.pack.empty() || step.name.empty() || !visited.insert(step).second) return false;
    return true;
}

bool edit(List& list,Edit op,size_t row,Entry entry) {
    if (op==Edit::append) {
        if (list.size()>=maxItems || !valid(entry)) return false;
        list.push_back(std::move(entry));
        return true;
    }
    if (row>=list.size()) return false;
    switch (op) {
    case Edit::earlier:
        if (!row) return false;
        std::swap(list[row],list[row-1]);
        return true;
    case Edit::later:
        if (row+1>=list.size()) return false;
        std::swap(list[row],list[row+1]);
        return true;
    case Edit::shorter:
        if (list[row].cycles<=1) return false;
        --list[row].cycles;
        return true;
    case Edit::longer:
        if (list[row].cycles>=maxCycles) return false;
        ++list[row].cycles;
        return true;
    case Edit::erase:
        list.erase(list.begin()+static_cast<ptrdiff_t>(row));
        return true;
    default: return false;
    }
}

bool Cursor::begin(const List& list) {
    if (running_ || list.empty() || list.size()>maxItems ||
        !std::all_of(list.begin(),list.end(),valid)) return false;
    *this={};
    running_=true;
    return true;
}
const SceneKey* Cursor::target(const List& list) const {
    if (!running_ || item_>=list.size() || stage_>=list[item_].stages.size()) return nullptr;
    return &list[item_].stages[stage_];
}
Cursor::Result Cursor::sample(const List& list,double fraction,bool confirmed) {
    if (!target(list) || !std::isfinite(fraction) || fraction<0.) {
        stop();
        return Result::invalid;
    }
    if (!confirmed || paused_) return Result::waiting;
    elapsed_+=fraction;
    if (elapsed_+1e-9<list[item_].cycles) return Result::waiting;
    elapsed_=0.;
    if (++stage_==list[item_].stages.size()) {
        stage_=0;
        if (++item_==list.size()) {
            stop();
            return Result::complete;
        }
    }
    return Result::change;
}
}
