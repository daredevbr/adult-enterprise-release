#pragma once
#include "reservation.hpp"

namespace ae::runtime {
// A bank request belongs to this performance until release. Tracks are never
// identified by ped alone, including while the next dictionary is loading.
struct Tracks {
    virtual bool exists(U32 dict)=0;
    virtual void request(U32 dict)=0;
    virtual bool loaded(U32 dict)=0;
    virtual void release(U32 dict)=0;
    virtual void play(AeActor,U32 dict,U32 clip,bool seated)=0;
    virtual bool playing(AeActor,U32 dict,U32 clip)=0;
    virtual void stop(AeActor,U32 dict,U32 clip)=0;
    virtual float height(AeActor)=0;
    virtual bool male(AeActor)=0;
    virtual float wristZ(AeActor,U32 bone)=0;
    virtual void target(AeActor,U32 arm,AePoint)=0;
    virtual void face(AeActor,float yaw)=0;
    virtual ~Tracks()=default;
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
    U32 changes{},lastStep{};
    bool confirmed{},lost{},advance{},male{},hadStep{};
    bool select(Tracks&,const Plan&,Id);
    void stop(Tracks&);
    void start(Venue&,Tracks&,const Plan&,const AePlace&,Id);
    U32 observe(Venue&,Tracks&,const AePlace&);
    bool missing(Id now);
public:
    Observation tick(Venue&,Tracks&,Reservation&,const Plan&,Id now,bool next,bool focus);
    bool streaming() const { return pending.dict()!=0; }
    bool launched() const { return current.dict()!=0; }
    void next() { if (confirmed && !pending.dict()) advance=true; }
    void release(Tracks&);
};
}
