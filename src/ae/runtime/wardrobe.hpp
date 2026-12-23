#pragma once
#include <ae/runtime.h>
#include <algorithm>
#include <span>

namespace ae::runtime {
struct Revoked {};

// Only the game script installs a scope. A cooperative wait may hand control
// back to the consumer (cancel, change save, lose actor) before this stack resumes.
class WardrobeScope {
    using Check=bool (*)(AeActor);
    WardrobeScope* previous;
    Check check;
    AeActor actor;
    inline static WardrobeScope* active{};
public:
    explicit WardrobeScope(Check validate,AeActor who={}) : previous(active),check(validate),actor(who) {
        if (check && !check(actor)) throw Revoked{};
        active=this;
    }
    ~WardrobeScope() { active=previous; }
    WardrobeScope(const WardrobeScope&)=delete;
    static void resume() { if (active && active->check && !active->check(active->actor)) throw Revoked{}; }
};

inline bool sameOutfit(std::span<const AePiece> a,std::span<const AePiece> b) {
    const auto equals=[](const AePiece& x,const AePiece& y) {
        return x.key==y.key && x.variant==y.variant && x.category==y.category;
    };
    return a.size()==b.size() && std::is_permutation(a.begin(),a.end(),b.begin(),b.end(),equals);
}
}
