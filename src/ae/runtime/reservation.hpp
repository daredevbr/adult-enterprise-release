#pragma once
#include "space.hpp"

namespace ae::runtime {
// All observations belong to the current generation. Only the port converts handles to game entities.
struct Venue {
    virtual std::optional<Body> inspect(AeActor)=0;
    virtual std::optional<Body> gestureGuest(AeActor,AeActor guest) { return inspect(guest); }
    virtual bool nearby(const AeRequest&,std::vector<Body>&)=0;
    virtual void freeze(AeActor,bool)=0;
    virtual void move(AeActor,AePose)=0;
    virtual void visible(AeActor,bool)=0;
    virtual void separate(AeActor,AeActor)=0;
    virtual void shade(U32 alpha)=0;
    virtual ~Venue()=default;
};

class Reservation {
    struct Visitor { AeActor who; bool hidden{}; };
    AeActor player{},guest{};
    AePose origin{},clientOrigin{};
    AePlace destination{};
    std::vector<Visitor> visitors;
    std::vector<U32> rejected;
    Id checkAt{},readyAt{};
    Id missingUntil{},missingCensus{};
    bool moved{},frozen{},settled{},seated{},held{},relocated{};
    Obstacle obstacle{};
    void reveal(Venue&,const Visitor&);
    void clearVisitors(Venue&);
    void position(Venue&);
    bool nearSeat(Venue&) const;
    bool protect(Venue&,const PlaceUse&);
    U32 reserve(Venue&,const Plan&,const PlaceUse&,Id);
public:
    U32 start(Venue&,const Plan&,Id now);
    U32 maintain(Venue&,const Plan&,Id now);
    bool acquireTracks(Venue&,const Plan&);
    bool freeSurface(Venue&,const Plan&,AePoint);
    bool hold(Venue&);
    void unfreeze(Venue&);
    void release(Venue&,bool returnActors);
    void discard() noexcept { *this={}; }
    bool ready() const { return settled; }
    bool retained() const { return held; }
    Obstacle lastObstacle() const { return obstacle; }
    bool waitingForCensus() const { return missingUntil!=0; }
    const AePlace& place() const { return destination; }
};
}
