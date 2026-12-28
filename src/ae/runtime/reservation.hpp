#pragma once
#include "space.hpp"

namespace ae::runtime {
// All observations belong to the current generation. Only the port converts handles to game entities.
struct Venue {
    virtual std::optional<Body> inspect(AeActor)=0;
    virtual std::optional<Body> gestureGuest(AeActor,AeActor guest) { return inspect(guest); }
    virtual bool nearby(const AeRequest&,std::vector<Body>&)=0;
    virtual void freeze(AeActor,bool)=0;
    virtual std::optional<U32> scriptThread() { return {}; }
    virtual bool dancePair(AeActor,AeActor) { return false; }
    virtual bool clearFloor(const AePlace&,AePoint,AePoint) { return false; }
    virtual bool turn(AeActor,float) { return false; }
    virtual void move(AeActor,AePose)=0;
    virtual void visible(AeActor,bool)=0;
    virtual void separate(AeActor,AeActor)=0;
    virtual void shade(U32 alpha)=0;
    virtual ~Venue()=default;
};

// Technical summary only. Masks use bit 0 for the player and bit 1 for the
// guest, never an entity, location, save or ticket identifier.
struct ReturnReadback {
    U32 attempts{}, unlocks{}, free{}, body{}, local{}, room{};
    bool started{}, guestFirst{}, clip{}, threadMismatch{};
};

class Reservation {
    struct Visitor { AeActor who; bool hidden{}; };
    AeActor player{},guest{};
    AePose origin{},clientOrigin{};
    AePlace destination{};
    std::vector<Visitor> visitors;
    std::vector<U32> rejected;
    Id checkAt{},readyAt{};
    Id movedAt{};
    std::optional<AePoint> beforePlayer,beforeGuest;
    Id missingUntil{},missingCensus{};
    bool moved{},frozen{},settled{},seated{},held{},relocated{};
    bool onFloor{},turned{};
    bool trialSeat{};
    // A held audition has a real destination after the player ends the dance.
    // Keep the two original poses until both bodies are observed there.
    struct ReturnTrip {
        std::optional<U32> thread;
        Id started{},retryAt{},observed{},readUntil{};
        U32 attempts{},unlockAttempts{},freeMask{};
        Restoration candidate{},confirmed{};
        bool active{},unlocked{},guestFirst{};
        ReturnReadback last;
    } trip;
    U32 playerRoom{},guestRoom{};
    Obstacle obstacle{};
    void reveal(Venue&,const Visitor&);
    void clearVisitors(Venue&);
    void position(Venue&);
    bool nearSeat(Venue&) const;
    void sendBack(Venue&,bool guestOnly=false);
    bool atOrigin(Venue&,bool unlocked) const;
    Restoration inspectReturn(Venue&);
    bool checkUnlock(Venue&,Id now);
    bool protect(Venue&,const PlaceUse&);
    U32 reserve(Venue&,const Plan&,const PlaceUse&,Id,AePoint,AePoint);
    U32 checkFloor(Venue&,const Plan&,bool checkGeometry);
public:
    U32 start(Venue&,const Plan&,Id now);
    U32 maintain(Venue&,const Plan&,Id now);
    bool acquireTracks(Venue&,const Plan&);
    bool freeSurface(Venue&,const Plan&,AePoint);
    bool hold(Venue&);
    bool awaitingReturn(Venue&,Id now,bool clipActive);
    void unfreeze(Venue&);
    Restoration finish(Venue&,bool returnActors,ReturnReadback* record=nullptr);
    bool release(Venue& world,bool returnActors) {
        return finish(world,returnActors)==Restoration::Complete;
    }
    void discard() noexcept { *this={}; }
    bool ready() const { return settled; }
    bool retained() const { return held; }
    Obstacle lastObstacle() const { return obstacle; }
    bool waitingForCensus() const { return missingUntil!=0; }
    const AePlace& place() const { return destination; }
};
}
