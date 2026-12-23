#include "reservation.hpp"
#include <algorithm>

namespace ae::runtime {
void Reservation::reveal(Venue& world,const Visitor& person) {
    if (person.hidden && world.inspect(person.who)) world.visible(person.who,true);
}
void Reservation::clearVisitors(Venue& world) {
    for (auto& v:visitors) reveal(world,v);
    visitors.clear();
}
void Reservation::position(Venue& world) {
    world.move(guest,Space::stand(destination,seated,false));
    world.move(player,Space::stand(destination,seated,true));
}
bool Reservation::nearSeat(Venue& world) const {
    auto near=[&](AeActor actor) {
        auto b=world.inspect(actor);
        return b && b->eligible && nearPoint(b->pose.at,destination.anchor.at,5,2);
    };
    return near(player) && near(guest);
}
bool Reservation::protect(Venue& world,const PlaceUse& use) {
    auto included=[&](AeActor who) {
        return std::any_of(use.yield.begin(),use.yield.end(),[&](auto a){return same(a,who);});
    };
    std::erase_if(visitors,[&](Visitor& v) {
        if (included(v.who)) return false;
        reveal(world,v);
        return true;
    });
    for (auto actor:use.yield) {
        auto info=world.inspect(actor);
        if (!info || !info->eligible) {
            obstacle=info ? Obstacle::Unsafe : Obstacle::Gone;
            return false;
        }
        auto visitor=std::find_if(visitors.begin(),visitors.end(),[&](auto& v){return same(v.who,actor);});
        if (visitor==visitors.end()) {
            if (!seated && !info->visible) { obstacle=Obstacle::Occupied; return false; }
            visitors.push_back({actor,false});
            visitor=std::prev(visitors.end());
        }
        world.separate(player,actor);
        if (present(guest)) world.separate(guest,actor);
        if (info->visible) {
            world.visible(actor,false);
            visitor->hidden=true;
        }
    }
    return true;
}
U32 Reservation::reserve(Venue& world,const Plan& p,const PlaceUse& choice,Id now) {
    if (!choice.id) { obstacle=choice.obstacle; return AE_OCCUPIED; }
    const auto dest=std::find_if(p.places.begin(),p.places.end(),[&](auto& x){return x.id==choice.id;});
    if (dest==p.places.end()) return AE_NO_MATCH;
    clearVisitors(world);
    destination=*dest;
    seated=p.req.kind==AE_SEATED;
    if (p.req.kind==AE_EXTRA || seated) {
        world.shade(255);
        if (!frozen) {
            world.freeze(player,true);
            world.freeze(guest,true);
            frozen=true;
        }
        moved=true;
        position(world);
        readyAt=now+(relocated?900:1400);
        checkAt=now+160;
        settled=false;
    } else settled=true;
    return AE_NONE;
}
U32 Reservation::start(Venue& world,const Plan& p,Id now) {
    const auto& r=p.req;
    auto a=world.inspect(r.player);
    auto b=gesture(r.kind)?world.gestureGuest(r.player,r.guest):
           paired(r.kind)?world.inspect(r.guest):std::optional<Body>{};
    if (!a || !a->eligible || (paired(r.kind) && (!b || !b->eligible))) return AE_ACTOR_LOST;
    const auto reuse=held && r.reuseTicket && same(r.player,player) && same(r.guest,guest);
    if (r.reuseTicket && (!reuse || !nearSeat(world))) return AE_ACTOR_LOST;
    if (!reuse && (a->frozen || (b && b->frozen))) return AE_WORLD_BLOCKED;
    held=false;
    rejected.clear();
    relocated=false;
    missingUntil=0;
    obstacle=Obstacle::Clear;
    if (!reuse) {
        player=r.player; guest=r.guest;
        origin=a->pose;
        if (b) clientOrigin=b->pose;
    }
    if (gesture(r.kind)) {
        clearVisitors(world);
        unfreeze(world);
        settled=true;
        return AE_NONE;
    }
    std::vector<Body> crowd;
    if (r.kind!=AE_FLOOR && !world.nearby(r,crowd)) return AE_WORLD_BLOCKED;
    auto best=Space::choose(p,a->pose.at,crowd,reuse?destination.id:0);
    if (reuse && r.kind==AE_SEATED) {
        // A repeat cannot silently switch to another seat, even if it looks more convenient.
        auto match=std::find_if(p.places.begin(),p.places.end(),[&](const auto& place) {
            return place.id==destination.id && distance2(place.anchor.at,destination.anchor.at)<.01f;
        });
        if (match==p.places.end()) return AE_NO_MATCH;
        best=Space::use(p,*match,a->pose.at,crowd);
    }
    auto reason=reserve(world,p,best,now);
    if (reason) return reason;
    if (r.kind==AE_POLE && !protect(world,best)) return AE_OCCUPIED;
    return AE_NONE;
}
U32 Reservation::maintain(Venue& world,const Plan& p,Id now) {
    const auto& r=p.req;
    if (gesture(r.kind)) return AE_NONE;
    auto a=world.inspect(player);
    if (!a || !a->eligible) return AE_ACTOR_LOST;
    if (r.kind==AE_FLOOR) return nearPoint(a->pose.at,destination.anchor.at,5) ? AE_NONE : AE_ACTOR_LOST;
    if (moved && paired(r.kind)) {
        if (!nearSeat(world)) return AE_ACTOR_LOST;
        if (seated) world.separate(player,guest);
    }
    if (!settled) {
        world.shade(255);
        if (now<checkAt && (now<readyAt || missingUntil)) return AE_NONE;
        checkAt=now+160;
    }
    std::vector<Body> crowd;
    if (!world.nearby(r,crowd)) return AE_WORLD_BLOCKED;
    auto current=Space::use(p,destination,a->pose.at,crowd,true);
    obstacle=current.obstacle;
    if (!settled) {
        // Streaming after a move can reveal a visitor just after the consumer
        // took its last census. Wait for one refresh, at most two checks.
        // While waiting no visitor is hidden and no track is launched.
        if (seated && obstacle==Obstacle::Unlisted) {
            if (!missingUntil) {
                missingUntil=now+320;
                missingCensus=p.census;
            }
            if (p.census==missingCensus && now<missingUntil) return AE_NONE;
        }
        missingUntil=0;
        if (!current.id || (seated && !relocated && !r.reuseTicket && !current.yield.empty())) {
            if (!current.id && seated && r.reuseTicket) return AE_OCCUPIED;
            if (!current.id) rejected.push_back(destination.id);
            auto best=Space::choose(p,a->pose.at,crowd,destination.id,rejected);
            if (!best.id) return AE_OCCUPIED;
            if (best.id!=destination.id) {
                // An authorized seat left for a quieter one is still a valid
                // fallback if the second seat reveals a protected occupant.
                if (current.id) obstacle=Obstacle::Quieter;
                relocated=true;
                return reserve(world,p,best,now);
            }
        }
        if (now<readyAt) return AE_NONE;
        if (!seated) {
            auto b=world.inspect(guest);
            if (!b || !Space::arrived(destination,*a,*b)) return AE_WORLD_BLOCKED;
        }
        settled=true;
    }
    if (!current.id) return AE_OCCUPIED;
    if (!protect(world,current)) return AE_OCCUPIED;
    return AE_NONE;
}
bool Reservation::acquireTracks(Venue& world,const Plan& p) {
    if (!settled || !native(p.req.kind) || held) return false;
    if (seated) return frozen && nearSeat(world);
    auto a=world.inspect(player);
    if (!a || !a->eligible) return false;
    if (frozen) return a->frozen;
    if (a->frozen || !Space::use(p,destination,a->pose.at,{},true).id) return false;
    origin=a->pose;
    frozen=moved=true;
    world.freeze(player,true);
    return true;
}
bool Reservation::freeSurface(Venue& world,const Plan& p,AePoint point) {
    if (!settled || !moved || seated || p.req.kind!=AE_EXTRA ||
        !same(p.req.player,player) || !same(p.req.guest,guest)) return false;
    // Adjacent alcoves may share a key. Posed roots have a different lower
    // limit from standing visitors. The target surface uses the reference Z.
    for (auto actor:{player,guest}) {
        auto b=world.inspect(actor);
        if (!b || !b->eligible || b->room!=destination.roomKey ||
            !nearPoint(b->pose.at,destination.anchor.at,5,2) ||
            !Space::insidePose(destination,b->pose.at)) return false;
    }
    std::vector<Body> crowd;
    return world.nearby(p.req,crowd) && Space::freeSurface(destination,point,crowd);
}
bool Reservation::hold(Venue& world) {
    if (!seated || !moved || !frozen || !nearSeat(world)) return false;
    position(world);
    held=true;
    return true;
}
void Reservation::unfreeze(Venue& world) {
    if (!frozen) return;
    for (auto a:{player,guest}) if (present(a) && world.inspect(a)) world.freeze(a,false);
    frozen=false;
}
void Reservation::release(Venue& world,bool returnActors) {
    clearVisitors(world);
    auto back=[&](AeActor who,AePose before) {
        auto b=world.inspect(who);
        if (b && b->eligible && nearPoint(b->pose.at,destination.anchor.at,5,2))
            world.move(who,before);
    };
    if (moved && returnActors) {
        back(player,origin);
        if (present(guest)) back(guest,clientOrigin);
    }
    unfreeze(world);
    discard();
}
}
