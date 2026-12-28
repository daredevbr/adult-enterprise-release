#pragma once
#include "reservation.hpp"
#include <array>

namespace ae::runtime {
// A bank request belongs to this performance until release. Tracks are never
// identified by ped alone, including while the next dictionary is loading.
struct Tracks {
    // Independent opening draws survive the release of a reservation. Only
    // clip keys live here, never actors, a ticket or a copy of the request.
    struct Clip {
        U32 dictionary{},lead{},partner{};
        bool operator==(const Clip&) const = default;
    };
    struct Rotation {
        Clip last{};
        std::array<Clip,AE_MAX_STEPS> opened{};
        U32 count{};
    };
    std::array<Rotation,AE_PAIR_DANCE-AE_POLE+1> rotation{};
    virtual U32 draw(U32 bound);
    virtual bool exists(U32 dict)=0;
    virtual void request(U32 dict)=0;
    virtual bool loaded(U32 dict)=0;
    virtual void release(U32 dict)=0;
    virtual void play(AeActor,U32 dict,U32 clip,bool seated)=0;
    virtual bool playing(AeActor,U32 dict,U32 clip)=0;
    virtual std::optional<float> phase(AeActor,U32,U32) { return {}; }
    virtual void stop(AeActor,U32 dict,U32 clip)=0;
    virtual void stopForReturn(AeActor who,U32 dict,U32 clip) { stop(who,dict,clip); }
    virtual float height(AeActor)=0;
    virtual bool male(AeActor)=0;
    virtual float wristZ(AeActor,U32 bone)=0;
    virtual void target(AeActor,U32 arm,AePoint)=0;
    virtual void face(AeActor,float yaw)=0;
    virtual ~Tracks()=default;
};

// Stop is asynchronous. Observe only the two clips that this ticket owned.
inline bool awaitingBoothReturn(Reservation& seat,Venue& world,Tracks& tracks,
                                const Plan& plan,const AeStatus& s,Id now) {
    bool playing=false;
    if (s.step<plan.steps.size()) {
        const auto& clip=plan.steps[s.step];
        const bool lead=tracks.playing(plan.req.player,clip.dictionary,clip.lead);
        const bool guest=tracks.playing(plan.req.guest,clip.dictionary,clip.partner);
        playing=lead || guest;
    }
    return seat.awaitingReturn(world,now,playing);
}

// Compare normalized progress across the loop boundary. A pair of play flags
// alone does not show that either track advanced.
struct PairPhase {
    float lead{},guest{};
    bool primed{};
    bool advanced(std::optional<float>,std::optional<float>);
};

class Performance {
    struct Bank {
        AeStep step{};
        U32 index{};
        U32 dict() const { return step.dictionary; }
    };
    Bank current{},pending{};
    AeActor lead{},partner{};
    AePose leadAt{},guestAt{};
    float height{};
    Id requestedAt{},launchedAt{},missingAt{};
    std::optional<Id> unfocusedAt;
    U32 changes{},lastStep{};
    std::uint64_t played{};
    bool newRound{};
    bool confirmed{},lost{},advance{},male{},hadStep{};
    bool onFloor{};
    PairPhase phases;
    bool select(Tracks&,const Plan&,Id);
    void stop(Tracks&,bool returning=false);
    U32 start(Venue&,Tracks&,const Plan&,const AePlace&,Id);
    U32 observe(Venue&,Tracks&,const AePlace&);
    bool missing(Id now);
public:
    Observation tick(Venue&,Tracks&,Reservation&,const Plan&,Id now,bool next,bool focus);
    bool streaming() const { return pending.dict()!=0; }
    bool launched() const { return current.dict()!=0; }
    void next() { if (confirmed && !pending.dict()) advance=true; }
    void release(Tracks&,bool returning=false);
};
}
