#pragma once
#include <ae/pair_dance.h>
#include "gesture_exit.hpp"
#include <array>
#include <span>
#include <vector>

namespace ae::runtime {
using Id = uint64_t;
using U32 = uint32_t;
inline bool sameRef(AeActor a, AeActor b) { return a.a==b.a && a.b==b.b; }
inline bool same(AeActor a, AeActor b) { return sameRef(a,b) && a.model==b.model; }
inline bool present(AeActor a) { return (a.a || a.b) && a.model; }
inline bool paired(U32 kind) { return kind != AE_POLE && kind != AE_FLOOR; }
inline bool gesture(U32 kind) { return kind==AE_HUG || kind==AE_KISS; }
inline bool native(U32 kind) {
    return kind==AE_POLE || kind==AE_FLOOR || kind==AE_SEATED || kind==AE_PAIR_DANCE;
}
inline bool terminal(U32 stage) { return stage==AE_FINISHED || stage==AE_INTERRUPTED; }

struct Closet {
    std::vector<Id> donors;
    std::vector<U32> items;
    bool includes(U32 item) const;
};
struct Plan {
    AeRequest req{};  // all three pointers cleared after copying
    std::vector<AePlace> places;
    std::vector<AeStep> steps;
    std::vector<AeActor> occupants;
    U32 language{};
    Closet closet;
    Id census{};  // Each accepted occupants() call, including identical or empty lists.
    U32 mission{}; // Zero for all standard clients, including 0.5 and earlier 0.6 previews.
};
struct Environment {
    Id generation{}, now{};
    U32 capabilities{};
    bool manual{}, conflict{}, focused{};
    bool gameTime{};
    U32 gameMs{};
    bool paused{};
};
struct Observation {
    U32 mask{}, reason{}, place{}, step{}, changes{};
    bool climax{}, ended{}, voluntary{}, photoPaused{};
};

// A released appointment is not equivalent to a verified return. This
// internal result never grants the consumer a new ticket or a payment.
enum class Restoration { Failed, Complete, GuestUnverified, WaitingForSeat };

// One short summary of a trial exit. No handles, saved data, positions or
// content identifiers. Gaps are latched before hold, at release and in transit.
struct TrialExit {
    Id started{};
    U32 gaps{}, reads{};
    bool held{}, requested{};
};

// No game types cross this boundary. The provider owns a cooperative script fiber.
struct Port {
    virtual Environment sample() = 0;
    virtual bool valid(AeActor actor, bool player) = 0;
    virtual bool storyPair(AeActor,AeActor) { return false; }
    virtual bool missionPair(AeActor,AeActor) { return false; }
    virtual bool mayAwaitPair(AeActor,AeActor) { return false; }
    virtual void reportExit(const TrialExit&,Id,U32,U32,Restoration) noexcept {}
    virtual std::vector<AeStep> pairSteps(AeActor,AeActor) { return {}; }
    virtual Observation tick(const Plan&, const AeStatus&, bool begin, bool next, bool focus) = 0;
    virtual void suspendExtra(bool /*resuming*/) {}
    virtual ExitAck fade(const Plan&,const AeStatus&,ExitStep,bool) { return ExitAck::Lost; }
    virtual bool released(const Environment&) { return true; }
    virtual bool awaitingReturn(const Plan&,const AeStatus&,Id) { return false; }
    virtual Restoration restore(const Plan&, bool hold, bool returnActors) = 0;
    virtual void discard() noexcept = 0; // only internal references, no writes to the new world
    virtual int read(AeActor, const Closet&, AePiece*, U32) = 0;
    virtual int prepare(AePiece&, const Closet&) = 0;
    virtual int apply(AeActor, const AeOutfit&) = 0;
    virtual bool dancing(AeActor) = 0;
    virtual ~Port() = default;
};

// The host validates other script fibers, including consumers scheduled before
// the provider. Without a host check the in-process test port is thread-local.
using ScriptCheck=bool(*)() noexcept;
void bind(Port* host,ScriptCheck check=nullptr) noexcept;
void detach() noexcept;
void tick() noexcept;
bool owns() noexcept;
// Reuse the scene connection and generation, without disclosing another client's ticket.
int clientFrame(Id handle,Environment& env,bool& busy) noexcept;
bool advancing() noexcept;
bool allowReturn() noexcept;
void interrupt(U32 reason) noexcept;
}

extern "C" __declspec(dllexport) int32_t AdultEnterpriseGetApi(uint32_t major, uint32_t bytes, AeRuntime* out);
