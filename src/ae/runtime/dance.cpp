#include "dance.hpp"
#include "timeouts.hpp"
#include <algorithm>
#include <bit>
#include <chrono>
#include <random>

namespace ae::runtime {
bool PairPhase::advanced(std::optional<float> a,std::optional<float> b) {
    auto valid=[](std::optional<float> t) { return t && *t>=0.f && *t<=1.f; };
    if (!valid(a) || !valid(b) || std::abs(std::remainder(*a-*b,1.f))>.08f) {
        primed=false;
        return false;
    }
    const auto da=std::remainder(*a-lead,1.f), db=std::remainder(*b-guest,1.f);
    const bool moving=primed && da>0.f && db>0.f && std::abs(da-db)<=.04f;
    lead=*a; guest=*b; primed=true;
    return moving;
}
U32 Tracks::draw(U32 bound) {
    static std::minstd_rand engine(U32(std::chrono::steady_clock::now().time_since_epoch().count()));
    return std::uniform_int_distribution<U32>(0,bound-1)(engine);
}
static Tracks::Clip key(const AeStep& s) { return {s.dictionary,s.lead,s.partner}; }
bool Performance::select(Tracks& bank,const Plan& p,Id now) {
    static_assert(AE_MAX_STEPS<=64);
    const auto n=U32(p.steps.size());
    if (!native(p.req.kind) || n>AE_MAX_STEPS) return false;
    const auto& history=bank.rotation[p.req.kind-AE_POLE];
    uint64_t available{},fresh{},recent{};
    for (U32 i=0;i<n;++i) {
        const auto& clip=p.steps[i];
        if (current.dict() && key(clip)==key(current.step)) continue;
        if (!bank.exists(clip.dictionary)) continue;
        const auto bit=uint64_t{1}<<i;
        available|=bit;
        if (key(clip)==history.last) recent|=bit;
        if (hadStep) fresh|=bit&~played;
        else {
            const auto end=history.opened.begin()+history.count;
            if (std::find(history.opened.begin(),end,key(clip))==end) fresh|=bit;
        }
    }
    if (!available) return false;
    // Leave the offer in its original order. The reported index still
    // identifies both tracks and the matching pose and hand corrections.
    if (!hadStep && (available&~recent)) {
        available&=~recent;
        fresh&=~recent;
    }
    newRound=!fresh;
    auto choices=fresh?fresh:available;
    auto skip=bank.draw(U32(std::popcount(choices)));
    while (skip) { choices&=choices-1; --skip; }
    const auto step=U32(std::countr_zero(choices));
    pending={p.steps[step],step};
    if (pending.dict()!=current.dict()) bank.request(pending.dict());
    requestedAt=now;
    return true;
}
void Performance::stop(Tracks& bank,bool returning) {
    if (!current.dict()) return;
    auto finish=[&](AeActor who,U32 clip) {
        if (returning) bank.stopForReturn(who,current.dict(),clip);
        else bank.stop(who,current.dict(),clip);
    };
    finish(lead,current.step.lead);
    if (current.step.partner) finish(partner,current.step.partner);
    if (current.dict()!=pending.dict()) bank.release(current.dict());
    current={};
    confirmed=lost=false;
}
void Performance::release(Tracks& bank,bool returning) {
    stop(bank,returning);
    if (pending.dict()) bank.release(pending.dict());
    *this={};
}
U32 Performance::start(Venue& world,Tracks& bank,const Plan& p,const AePlace& place,Id now) {
    // Inspect after the final orientation write, before claiming a new track.
    // On failure the dictionary is still pending and can be released without
    // issuing stop commands for clips we never started.
    const bool pair=p.req.kind==AE_PAIR_DANCE;
    if (pair || p.req.kind==AE_FLOOR) {
        const auto a=world.inspect(p.req.player);
        if (!a || !same(a->who,p.req.player) || !a->eligible) return AE_ACTOR_LOST;
        if (!a->frozen) return AE_WORLD_BLOCKED;
        if (pair) {
            const auto b=world.inspect(p.req.guest);
            if (!b || !same(b->who,p.req.guest) || !b->eligible) return AE_ACTOR_LOST;
            if (!b->frozen || Space::danceFloor(place,*a,*b,{})) return AE_WORLD_BLOCKED;
            guestAt=b->pose;
        }
        leadAt=a->pose;
    }
    stop(bank);
    current=pending;
    pending={};
    const auto& clip=current.step;
    const auto seated=p.req.kind==AE_SEATED;
    lead=p.req.player; partner=p.req.guest;
    launchedAt=now;
    onFloor=pair;
    phases={};
    if (onFloor) {
        bank.play(partner,clip.dictionary,clip.partner,false);
        bank.play(lead,clip.dictionary,clip.lead,false);
        return AE_NONE;
    }
    if (seated) {
        height=bank.height(partner);
        male=bank.male(partner);
        guestAt=Space::guest(place,clip,height);
        world.move(partner,guestAt);
    }
    if (p.req.kind==AE_FLOOR) {
        bank.face(lead,place.anchor.yaw);
    } else {
        leadAt=Space::lead(place,clip);
        world.move(lead,leadAt);
    }
    if (seated) bank.play(partner,clip.dictionary,clip.partner,true);
    bank.play(lead,clip.dictionary,clip.lead,seated);
    return AE_NONE;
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
    if (onFloor) {
        if (mask!=3) { phases={}; return mask; }
        return phases.advanced(bank.phase(lead,s.dictionary,s.lead),
                               bank.phase(partner,s.dictionary,s.partner)) ? 3u : 0u;
    }
    if (mask==3) for (U32 i=0;i<s.handCount;++i) {
        const auto& rest=s.hands[i];
        auto point=Space::hand(place,rest,bank.wristZ(partner,rest.wrist),height,male);
        if (point) bank.target(partner,rest.arm,*point);
    }
    return mask;
}
bool Performance::missing(Id now) {
    if (!confirmed) return now-launchedAt>timeouts::firstClip;
    if (!lost) { lost=true; missingAt=now; }
    return now-missingAt>timeouts::missingClip;
}
Observation Performance::tick(Venue& world,Tracks& bank,Reservation& reservation,const Plan& p,
                              Id now,bool requestNext,bool focus) {
    const auto& place=reservation.place();
    Observation result{0,AE_NONE,place.id,lastStep,changes};
    if (requestNext) next();
    if (!focus) {
        if (p.req.kind==AE_PAIR_DANCE) advance=false;
        phases={};
        if (!unfocusedAt) unfocusedAt=now;
        return result;
    }
    // Freeze just the observed gap. A long absence need not expire a load
    // and repeatedly changing focus cannot buy another full wait.
    if (unfocusedAt) {
        const auto gap=now>=*unfocusedAt ? now-*unfocusedAt : 0;
        if (current.dict()) launchedAt+=gap;
        if (pending.dict()) requestedAt+=gap;
        if (lost) missingAt+=gap;
        unfocusedAt.reset();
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
        if (now-requestedAt>timeouts::bank) return {0,AE_TIMEOUT};
        if (!bank.loaded(pending.dict())) return result;
        if (!reservation.acquireTracks(world,p)) return {0,AE_WORLD_BLOCKED};
        result.reason=start(world,bank,p,place,now);
        return result;
    }
    if (!confirmed) {
        // A failed stream or a single playing partner consumes no step.
        auto& h=bank.rotation[p.req.kind-AE_POLE];
        h.last=key(current.step);
        if (!hadStep) {
            if (newRound || h.count==h.opened.size()) h.count=0;
            h.opened[h.count++]=h.last;
        } else if (newRound) played=0;
        played|=uint64_t{1}<<current.index;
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
