#include "dance.hpp"

namespace ae::runtime {
bool Performance::select(Tracks& bank,const Plan& p,Id now) {
    const auto n=U32(p.steps.size());
    for (U32 i=0;i<n;++i) {
        const U32 step=current.dict()?(current.index+1+i)%n:i;
        if (current.dict() && step==current.index) break;
        const auto& clip=p.steps[step];
        if (!bank.exists(clip.dictionary)) continue;
        pending={clip,step};
        if (pending.dict()!=current.dict()) bank.request(pending.dict());
        requestedAt=now;
        return true;
    }
    return false;
}
void Performance::stop(Tracks& bank) {
    if (!current.dict()) return;
    bank.stop(lead,current.dict(),current.step.lead);
    if (current.step.partner) bank.stop(partner,current.dict(),current.step.partner);
    if (current.dict()!=pending.dict()) bank.release(current.dict());
    current={};
    confirmed=lost=false;
}
void Performance::release(Tracks& bank) {
    stop(bank);
    if (pending.dict()) bank.release(pending.dict());
    *this={};
}
void Performance::start(Venue& world,Tracks& bank,const Plan& p,const AePlace& place,Id now) {
    stop(bank);
    current=pending;
    pending={};
    const auto& clip=current.step;
    const auto seated=p.req.kind==AE_SEATED;
    lead=p.req.player; partner=p.req.guest;
    if (seated) {
        height=bank.height(partner);
        male=bank.male(partner);
        guestAt=Space::guest(place,clip,height);
        world.move(partner,guestAt);
    }
    if (p.req.kind==AE_FLOOR) {
        leadAt=world.inspect(lead).value().pose;
        bank.face(lead,place.anchor.yaw);
    } else {
        leadAt=Space::lead(place,clip);
        world.move(lead,leadAt);
    }
    if (seated) bank.play(partner,clip.dictionary,clip.partner,true);
    bank.play(lead,clip.dictionary,clip.lead,seated);
    launchedAt=now;
}
U32 Performance::observe(Venue& world,Tracks& bank,const AePlace& place) {
    const auto& s=current.step;
    auto at=[&](AeActor actor,AePose root,U32 clip) {
        const auto b=world.inspect(actor);
        return b && b->eligible && b->frozen && nearPoint(b->pose.at,root.at,.55f,.36f) &&
               bank.playing(actor,s.dictionary,clip);
    };
    U32 mask=at(lead,leadAt,s.lead)?1u:0u;
    if (s.partner && at(partner,guestAt,s.partner)) mask|=2;
    if (mask==3) for (U32 i=0;i<s.handCount;++i) {
        const auto& rest=s.hands[i];
        auto point=Space::hand(place,rest,bank.wristZ(partner,rest.wrist),height,male);
        if (point) bank.target(partner,rest.arm,*point);
    }
    return mask;
}
bool Performance::missing(Id now) {
    if (!confirmed) return now-launchedAt>2000;
    if (!lost) { lost=true; missingAt=now; }
    return now-missingAt>350;
}
Observation Performance::tick(Venue& world,Tracks& bank,Reservation& reservation,const Plan& p,
                              Id now,bool requestNext,bool focus) {
    const auto& place=reservation.place();
    Observation result{0,AE_NONE,place.id,lastStep,changes};
    if (requestNext) next();
    if (!focus) {
        if (current.dict()) {
            if (confirmed) lost=false;
            else launchedAt=now;
        }
        if (pending.dict()) requestedAt=now;
        return result;
    }
    const bool first=!current.dict();
    if (!pending.dict() && (first || advance)) {
        advance=false;
        if (!select(bank,p,now) && first) return {0,AE_NO_MATCH};
    }
    const auto both=paired(p.req.kind)?3u:1u;
    const auto mask=first?0:observe(world,bank,place);
    if (!first && mask!=both) {
        if (missing(now)) result.reason=AE_CLIP_MISSING;
        if (!pending.dict()) result.mask=mask;
        return result;
    }
    lost=false;
    if (pending.dict()) {
        // Keep both old tasks while streaming. The switch has a single launch
        // frame and a separate observation frame, even for a resident bank.
        if (first && p.req.kind==AE_SEATED) world.shade(255);
        if (now-requestedAt>6500) return {0,AE_TIMEOUT};
        if (!bank.loaded(pending.dict())) return result;
        if (!reservation.acquireTracks(world,p)) return {0,AE_WORLD_BLOCKED};
        start(world,bank,p,place,now);
        return result;
    }
    if (!confirmed) {
        if (hadStep) ++changes;
        hadStep=true;
        lastStep=current.index;
        confirmed=true;
    }
    if (p.req.kind==AE_SEATED && !changes && now-launchedAt<300)
        world.shade(U32((300-(now-launchedAt))*255/300));
    return {mask,AE_NONE,place.id,lastStep,changes};
}
}
