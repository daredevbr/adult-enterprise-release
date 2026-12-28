#pragma once
#include <ae/runtime.h>
#include <algorithm>
#include <array>
#include <cstdint>
#include <span>

namespace ae::runtime {
// Indexed as in Estúdio. A bit represents a group of original pieces on one
// participant. A saved set only stores which of those groups to hide.
enum class EnsembleAction { Stage, Toggle, Preset, Save, Recall, Erase };
struct EnsembleView {
    bool available{};
    uint16_t present{}, removed{};
    std::array<uint16_t,6> saved{};
    uint8_t used{};
};
// Footwear in OStimGTA 5.7.0 has two groups. Append socks in AE so bits
// 7 and 8 keep their original meanings. Only a known old mask is expanded.
enum class FootwearMode { Combined, Separate };
inline constexpr uint16_t ensembleShoes=64, ensembleSocks=512, ensembleFeet=ensembleShoes|ensembleSocks;
inline constexpr uint16_t ensembleAll=511|ensembleSocks, ensembleUpper=2|16|128, ensembleLower=32|256;
inline constexpr uint16_t expandLegacyEnsemble(uint16_t old,uint16_t present=ensembleAll) {
    const auto feet=present&ensembleFeet;
    return (old&ensembleShoes) && feet ? uint16_t((old&~ensembleShoes)|feet) : old;
}
inline constexpr std::array<uint16_t,4> ensembleStages{0,15,expandLegacyEnsemble(127),ensembleAll};
inline constexpr std::array<uint16_t,6> ensemblePresets{
    15,expandLegacyEnsemble(95),151,296,ensembleStages[2],ensembleAll};

// Only the current nine-button view merges the two groups. The actual
// receipt and all six saves retain the individual bits, even if one is hidden.
inline constexpr EnsembleView combinedEnsemble(EnsembleView view) {
    const auto feet=view.present&ensembleFeet;
    const auto combine=[feet](uint16_t mask) {
        return uint16_t((mask&~ensembleFeet) | (feet && (mask&feet)==feet ? ensembleShoes : 0));
    };
    view.present=combine(view.present);
    view.removed=combine(view.removed);
    for (auto& saved:view.saved) saved=combine(saved);
    return view;
}

// Work on a copy. The game commits a change only after reading the result.
inline constexpr bool selectEnsemble(EnsembleView& view,EnsembleAction action,int index,
                                     FootwearMode mode=FootwearMode::Separate) {
    if (!view.available || !view.present || (view.present & ~ensembleAll) ||
        (view.removed & ~view.present) || index<0 || index>=10 ||
        (index==9 && mode==FootwearMode::Combined)) return false;
    const auto i=static_cast<size_t>(index);
    const auto bit=static_cast<uint16_t>(1u<<i);
    using A=EnsembleAction;
    switch (action) {
    case A::Stage:
        if (i>=ensembleStages.size()) return false;
        view.removed=ensembleStages[i]&view.present;
        return true;
    case A::Preset:
        if (i>=ensemblePresets.size()) return false;
        view.removed=ensemblePresets[i]&view.present;
        return true;
    case A::Toggle: {
        const auto group=mode==FootwearMode::Combined && bit==ensembleShoes ? ensembleFeet : bit;
        const auto worn=uint16_t(view.present&group);
        if (!worn) return false;
        if ((view.removed&worn)==worn) view.removed&=~worn;
        else view.removed|=worn;
        return true;
    }
    case A::Save:
        if (i>=view.saved.size()) return false;
        view.saved[i]=view.removed;
        view.used=static_cast<uint8_t>(view.used|bit);
        return true;
    case A::Recall:
        if (i>=view.saved.size() || !(view.used&bit) || (view.saved[i]&~view.present)) return false;
        view.removed=view.saved[i];
        return true;
    case A::Erase:
        if (i>=view.saved.size() || !(view.used&bit)) return false;
        view.saved[i]=0;
        view.used=static_cast<uint8_t>(view.used&~bit);
        return true;
    default: return false;
    }
}

// OStim slot n is bit n-30. Do not suppress a subsequent scene strip of a
// whole region when only one of its layers was taken off in Estúdio.
inline constexpr uint32_t ensembleScriptMask(uint16_t present,uint16_t removed) {
    const auto gone=[=](uint16_t group) { return (present&group) && !(present&group&~removed); };
    const bool upper=gone(ensembleUpper),lower=gone(ensembleLower);
    return (gone(1)?3u:0u) | (gone(4)?24u:0u) | (gone(ensembleFeet)?384u:0u) |
           (upper?1u<<26:0u) | (lower && (!(present&8) || (removed&8))?7u<<22:0u) |
           (upper && lower && (!(present&8) || (removed&8))?4u:0u);
}

struct Revoked {};

// Only the game script installs a scope. A cooperative wait may hand control
// back to the consumer (cancel, change save, lose actor) before this stack resumes.
class WardrobeScope {
    using Check=bool (*)(AeActor);
    WardrobeScope* previous;
    Check check;
    AeActor actor;
    bool chain;
    bool valid() const {
        return (!chain || !previous || previous->valid()) && (!check || check(actor));
    }
    inline static WardrobeScope* active{};
public:
    explicit WardrobeScope(Check validate,AeActor who={},bool inherit=false)
        : previous(active),check(validate),actor(who),chain(inherit) {
        if (!valid()) throw Revoked{};
        active=this;
    }
    ~WardrobeScope() { active=previous; }
    WardrobeScope(const WardrobeScope&)=delete;
    static void resume() { if (active && !active->valid()) throw Revoked{}; }
};

inline bool sameOutfit(std::span<const AePiece> a,std::span<const AePiece> b) {
    const auto equals=[](const AePiece& x,const AePiece& y) {
        return x.key==y.key && x.variant==y.variant && x.category==y.category;
    };
    return a.size()==b.size() && std::is_permutation(a.begin(),a.end(),b.begin(),b.end(),equals);
}
}
