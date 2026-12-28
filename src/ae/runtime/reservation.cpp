#include "reservation.hpp"
#include "timeouts.hpp"
#include <algorithm>
#include <numbers>

namespace ae::runtime {
namespace {
bool headingMatches(float actual,float expected) {
    return std::abs(std::remainder(actual-expected,2.f*std::numbers::pi_v<float>))<=.05f;
}
// Check the same room separately. Standing up and collision correction can
// put a root away from its exact pre-dance coordinates. WI verifies the
// actual room bounds and the two live people before offering anything.
bool nearOrigin(AePoint at,AePoint origin) {
    return nearPoint(at,origin,2.65f,1.35f);
}
bool turnedTo(Venue& world,AeActor who,float yaw) {
    if (!world.turn(who,yaw)) return false;
    const auto b=world.inspect(who);
    return b && same(b->who,who) && b->frozen && headingMatches(b->pose.yaw,yaw);
}
}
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
        return b && same(b->who,actor) && b->eligible && nearPoint(b->pose.at,destination.anchor.at,5,2);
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
U32 Reservation::reserve(Venue& world,const Plan& p,const PlaceUse& choice,Id now,
                         AePoint fromPlayer,AePoint fromGuest) {
    if (!choice.id) { obstacle=choice.obstacle; return AE_OCCUPIED; }
    const auto dest=std::find_if(p.places.begin(),p.places.end(),[&](auto& x){return x.id==choice.id;});
    if (dest==p.places.end()) return AE_NO_MATCH;
    clearVisitors(world);
    destination=*dest;
    seated=p.req.kind==AE_SEATED;
    if (p.req.kind==AE_EXTRA || seated) {
        world.shade(255);
        if (!frozen) {
            if (trialSeat) trip.thread=world.scriptThread();
            world.freeze(player,true);
            world.freeze(guest,true);
            frozen=true;
        }
        moved=true;
        beforePlayer=fromPlayer;
        beforeGuest=fromGuest;
        movedAt=now;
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
    if (!a || !same(a->who,r.player) || !a->eligible ||
        (paired(r.kind) && (!b || !same(b->who,r.guest) || !b->eligible))) return AE_ACTOR_LOST;
    const auto reuse=held && r.reuseTicket && same(r.player,player) && same(r.guest,guest);
    if (r.reuseTicket && (!reuse || !nearSeat(world))) return AE_ACTOR_LOST;
    if (!reuse && (a->frozen || (b && b->frozen))) return AE_WORLD_BLOCKED;
    held=false;
    trialSeat=p.mission==AE_WI_TRIAL && r.kind==AE_SEATED;
    trip={};
    rejected.clear();
    relocated=false;
    missingUntil=0;
    obstacle=Obstacle::Clear;
    if (!reuse) {
        player=r.player; guest=r.guest;
        origin=a->pose;
        playerRoom=a->room;
        if (b) { clientOrigin=b->pose; guestRoom=b->room; }
    }
    if (r.kind==AE_PAIR_DANCE) {
        if (reuse || p.places.size()!=1 || p.steps.empty() || !p.occupants.empty()) return AE_NO_MATCH;
        destination=p.places.front();
        onFloor=true;
        if (auto reason=checkFloor(world,p,false)) return reason;
        checkAt=now+500;
        settled=true;
        return AE_NONE;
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
    auto reason=reserve(world,p,best,now,a->pose.at,b?b->pose.at:AePoint{});
    if (reason) return reason;
    if (r.kind==AE_POLE && !protect(world,best)) return AE_OCCUPIED;
    return AE_NONE;
}
U32 Reservation::checkFloor(Venue& world,const Plan& p,bool checkGeometry) {
    if (!onFloor || !same(p.req.player,player) || !same(p.req.guest,guest)) return AE_ACTOR_LOST;
    const auto a=world.inspect(player),b=world.inspect(guest);
    if (!a || !b || !same(a->who,player) || !same(b->who,guest) || !a->eligible || !b->eligible)
        return AE_ACTOR_LOST;
    if (a->frozen!=frozen || b->frozen!=frozen || !world.dancePair(player,guest))
        return AE_WORLD_BLOCKED;
    std::vector<Body> crowd;
    if (!world.nearby(p.req,crowd)) return AE_WORLD_BLOCKED;
    if (auto reason=Space::danceFloor(destination,*a,*b,crowd)) return reason;
    if (checkGeometry && !world.clearFloor(destination,a->pose.at,b->pose.at)) return AE_WORLD_BLOCKED;
    if (!frozen) {
        origin=a->pose;
        clientOrigin=b->pose;
    } else if (!nearPoint(a->pose.at,origin.at,.25f) || !nearPoint(b->pose.at,clientOrigin.at,.25f))
        return AE_WORLD_BLOCKED;
    return AE_NONE;
}
U32 Reservation::maintain(Venue& world,const Plan& p,Id now) {
    const auto& r=p.req;
    if (r.kind==AE_PAIR_DANCE) {
        const bool survey=frozen && now>=checkAt;
        if (survey) checkAt=now+500;
        return checkFloor(world,p,survey);
    }
    if (gesture(r.kind)) return AE_NONE;
    auto a=world.inspect(player);
    if (!a || !same(a->who,player) || !a->eligible) return AE_ACTOR_LOST;
    if (r.kind==AE_FLOOR) return nearPoint(a->pose.at,destination.anchor.at,5) ? AE_NONE : AE_ACTOR_LOST;
    std::optional<Body> partner;
    if (moved && paired(r.kind)) {
        partner=world.inspect(guest);
        if (!partner || !same(partner->who,guest) || !partner->eligible) return AE_ACTOR_LOST;
        // A move is a request. Old coordinates may be published for one or
        // both actors. Never accept those coordinates as arrival, repeat the
        // move or extend this deadline on another read of the same request.
        bool waiting=false;
        auto tracked=[&](const Body& body,std::optional<AePoint>& from,bool lead) {
            // The door can be inside the 5 m safety radius. Compare against
            // the standing position before accepting an unchanged reading.
            if (!settled && from && nearPoint(body.pose.at,*from,.25f,.25f) &&
                !nearPoint(body.pose.at,Space::stand(destination,seated,lead).at,.55f,.36f)) {
                waiting=true;
                return now>=movedAt && now-movedAt<timeouts::arrivalPosition;
            }
            // Reading our own move on its issuing tick is not independent
            // confirmation. Only retire this actor's origin on a later tick.
            if (now>movedAt) from.reset();
            return nearPoint(body.pose.at,destination.anchor.at,5,2);
        };
        if (!tracked(*a,beforePlayer,true) || !tracked(*partner,beforeGuest,false)) return AE_ACTOR_LOST;
        if (waiting) {
            world.shade(255);
            return AE_NONE;
        }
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
        // took its last census. Wait for one refresh with a fixed deadline.
        // While waiting no visitor is hidden and no track is launched.
        if (seated && obstacle==Obstacle::Unlisted) {
            if (!missingUntil) {
                missingUntil=now+timeouts::census;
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
                return reserve(world,p,best,now,a->pose.at,partner?partner->pose.at:AePoint{});
            }
        }
        if (now<readyAt) return AE_NONE;
        if (!seated) {
            auto b=world.inspect(guest);
            if (!b || !same(a->who,player) || !same(b->who,guest) || !b->eligible)
                return AE_WORLD_BLOCKED;
            if (!Space::arrived(destination,*a,*b)) {
                // Streaming can update room keys after both positions. Only
                // defer a missing key, never accept another place or actor.
                auto pending=[&](Body body) {
                    if (body.room && body.room!=destination.roomKey) return false;
                    return Space::inside(destination,body.pose.at) &&
                           nearPoint(destination.anchor.at,body.pose.at,1.55f);
                };
                if (now-readyAt<timeouts::arrivalRoom && pending(*a) && pending(*b))
                    return AE_NONE;
                return AE_WORLD_BLOCKED;
            }
        }
        settled=true;
    }
    if (!current.id) return AE_OCCUPIED;
    if (!protect(world,current)) return AE_OCCUPIED;
    return AE_NONE;
}
bool Reservation::acquireTracks(Venue& world,const Plan& p) {
    if (!settled || !native(p.req.kind) || held) return false;
    if (p.req.kind==AE_PAIR_DANCE) {
        if (checkFloor(world,p,true)) return false;
        if (frozen) return turned;
        frozen=true;
        world.freeze(player,true);
        world.freeze(guest,true);
        if (checkFloor(world,p,false)) return false;
        const auto yaw=std::atan2(origin.at.x-clientOrigin.at.x,clientOrigin.at.y-origin.at.y);
        turned=true;
        return turnedTo(world,player,yaw) && turnedTo(world,guest,yaw+std::numbers::pi_v<float>);
    }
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
    if (trialSeat && trip.thread && world.scriptThread()!=trip.thread) {
        trip.last.threadMismatch=true;
        return;
    }
    for (auto a:{player,guest}) if (present(a)) {
        auto b=world.inspect(a);
        if (b && same(b->who,a)) world.freeze(a,false);
    }
    frozen=false;
}
void Reservation::sendBack(Venue& world,bool guestOnly) {
    auto back=[&](AeActor who,AePose before) {
        auto b=world.inspect(who);
        if (!b || !same(b->who,who) || !b->eligible) return;
        const auto& from=same(who,player)?beforePlayer:beforeGuest;
        const bool pending=!settled && from && nearPoint(b->pose.at,*from,.25f,.25f);
        if (pending && nearPoint(b->pose.at,before.at,.25f,.25f)) return;
        // A replacement booth may still be streaming. Only a frozen original
        // at the exact previous departure point can return from the old booth.
        if (!nearPoint(b->pose.at,destination.anchor.at,5,2) && !(pending && frozen && b->frozen)) return;
        if (trialSeat && ((trip.guestFirst && !b->frozen) || nearOrigin(b->pose.at,before.at))) return;
        world.move(who,before);
    };
    // Moving the player can change which interior is streamed immediately.
    // Address the original guest first without making the player's exit
    // depend on a successful inspection of the guest.
    if (trialSeat && present(guest) && trip.attempts<2) back(guest,clientOrigin);
    if (guestOnly) return;
    back(player,origin);
    if (!trialSeat && present(guest)) back(guest,clientOrigin);
}
bool Reservation::atOrigin(Venue& world,bool unlocked) const {
    auto arrived=[&](AeActor who,AePose before,U32 room) {
        const auto body=world.inspect(who);
        return body && same(body->who,who) && body->eligible &&
               (!unlocked || !body->frozen) && (!room || body->room==room) &&
               nearOrigin(body->pose.at,before.at);
    };
    return arrived(guest,clientOrigin,guestRoom) && arrived(player,origin,playerRoom);
}
Restoration Reservation::inspectReturn(Venue& world) {
    // The only recoverable ambiguity concerns the position of the original
    // guest. A different entity, a frozen body or a lost player is a failure.
    const auto a=world.inspect(player), b=world.inspect(guest);
    auto& last=trip.last;
    last.body=last.local=last.room=last.free=0;
    auto observe=[&](const auto& body,AeActor actor,AePoint start,U32 key,U32 bit) {
        if (!body || !same(body->who,actor) || !body->eligible) return;
        last.body|=bit;
        if (!body->frozen) last.free|=bit;
        if (nearOrigin(body->pose.at,start)) last.local|=bit;
        if (key && body->room==key) last.room|=bit;
    };
    observe(a,player,origin.at,playerRoom,1);
    observe(b,guest,clientOrigin.at,guestRoom,2);
    if (last.free!=3 || !guestRoom || !(last.local&last.room&1)) return Restoration::Failed;
    if (last.local==3 && last.room==3) return Restoration::Complete;
    if ((last.local&2) || Space::inSeat(destination,b->pose.at)) return Restoration::GuestUnverified;
    return Restoration::Failed;
}
bool Reservation::checkUnlock(Venue& world,Id now) {
    // Freeze ownership in the game is per script, not per Windows worker.
    // Never clear a new lock after observing the original body free.
    const bool owner=!trip.thread || world.scriptThread()==trip.thread;
    trip.last.threadMismatch|=!owner;
    if (!trip.unlocked) {
        if (!owner) return false;
        unfreeze(world);
        if (frozen) return false;
        trip.unlocked=true;
        // A streamed-out participant can delay the first unlock. Time spent
        // waiting for that actor is not evidence about the result of unlock.
        trip.readUntil=now+1000;
        trip.retryAt=now+200;
        return false;
    }
    const bool retry=owner && now>=trip.retryAt && trip.unlockAttempts<2;
    auto observe=[&](AeActor who,U32 bit) {
        if (trip.freeMask&bit) return;
        const auto body=world.inspect(who);
        if (!body || !same(body->who,who) || !body->eligible) return;
        if (!body->frozen) trip.freeMask|=bit;
        else if (retry) world.freeze(who,false);
    };
    observe(player,1);
    observe(guest,2);
    if (retry) { ++trip.unlockAttempts; trip.retryAt=now+200; }
    return trip.freeMask==3;
}
bool Reservation::awaitingReturn(Venue& world,Id now,bool clipActive) {
    if (!trialSeat || !moved || !held) return false;
    if (!trip.active) {
        trip.active=true;
        trip.started=now;
    }
    const auto elapsed=now-trip.started;
    trip.last.clip=clipActive;
    if (!trip.guestFirst) {
        // STOP_ANIM_TASK has no completion result. A fading task should not
        // pull the guest back to the seat. Never clear unrelated tasks.
        if (clipActive && elapsed<650) return true;
        clearVisitors(world);
        // Changing the player's interior may immediately unload the booth.
        // Give the guest a frame of its own, then consult the original body.
        sendBack(world,true);
        trip.guestFirst=true;
        trip.retryAt=now+350;
        return true;
    }
    if (!trip.attempts) {
        const auto b=world.inspect(guest);
        if (now<trip.retryAt && (!b || !same(b->who,guest) || !b->eligible ||
            !nearOrigin(b->pose.at,clientOrigin.at))) return true;
    } else if (trip.unlocked || elapsed>=2500 || atOrigin(world,false)) {
        // A stale portal can remain unchanged while frozen. Release the two
        // locks even on timeout, then sample the actual world AFTER unlock.
        const bool unlocked=checkUnlock(world,now);
        const auto observed=inspectReturn(world);
        const auto state=unlocked && !clipActive ? observed : Restoration::Failed;
        if (state==Restoration::Failed || state!=trip.candidate) {
            trip.candidate=state;
            trip.observed=now;
        } else if (now>trip.observed && (state==Restoration::Complete || elapsed>=2500)) {
            trip.confirmed=state;
            return false;
        }
        // Release of physical locks remains bounded. After that, permit the
        // interior key to catch up while the bodies are free at the origin.
        const bool portal=unlocked && trip.last.local==3 && trip.last.free==3 &&
                          (!(trip.last.room&1) || state==Restoration::Complete);
        return now<trip.readUntil || elapsed<(portal?timeouts::returnRoom:timeouts::returnBodies);
    }
    if (!trip.attempts || (trip.attempts<3 && now>=trip.retryAt)) {
        sendBack(world);
        ++trip.attempts;
        trip.retryAt=now+350;
    }
    return true;
}
Restoration Reservation::finish(Venue& world,bool returnActors,ReturnReadback* record) {
    clearVisitors(world);
    bool ok=true;
    if (onFloor && frozen) {
        // Do not move anyone back into a crowd or write to a recycled reference.
        auto releaseOne=[&](AeActor who,AePose from) {
            auto b=world.inspect(who);
            if (!b || !same(b->who,who)) { ok=false; return; }
            if (returnActors && turned && (!b->eligible || !b->frozen || b->room!=destination.roomKey ||
                !nearPoint(b->pose.at,from.at,.25f) || !turnedTo(world,who,from.yaw))) ok=false;
            if (b->frozen) world.freeze(who,false);
        };
        releaseOne(player,origin);
        releaseOne(guest,clientOrigin);
        // Read both after the final write. Unfreezing the guest can invalidate
        // an earlier observation of the player. Never retry a move or a turn.
        auto restored=[&](AeActor who,AePose from) {
            const auto b=world.inspect(who);
            if (!b || !same(b->who,who) || b->frozen) return false;
            if (!returnActors || !turned) return true;
            return b->eligible && b->room==destination.roomKey &&
                   nearPoint(b->pose.at,from.at,.25f) && headingMatches(b->pose.yaw,from.yaw);
        };
        const bool leadOk=restored(player,origin);
        const bool guestOk=restored(guest,clientOrigin);
        ok=ok && leadOk && guestOk;
        frozen=false;
    }
    if (moved && returnActors && !trip.attempts) sendBack(world);
    unfreeze(world);
    auto result=ok ? Restoration::Complete : Restoration::Failed;
    if (trialSeat && moved && returnActors) {
        if (trip.active) {
            result=trip.confirmed;
            const auto final=inspectReturn(world);
            // A portal that caught up between samples still goes through
            // WI's own presence check. Never promote a stale confirmation.
            if (final==Restoration::Failed || (result==Restoration::Complete && final!=result))
                result=Restoration::Failed;
        } else if (!atOrigin(world,true)) result=Restoration::Failed;
    }
    if (record) {
        *record=trip.last;
        record->started=trip.active;
        record->guestFirst=trip.guestFirst;
        record->attempts=trip.attempts;
        record->unlocks=trip.unlockAttempts;
    }
    discard();
    return result;
}
}
