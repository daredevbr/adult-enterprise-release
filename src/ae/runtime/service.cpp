#include "service.hpp"
#include "onlygram.hpp"
#include "wardrobe.hpp"



#include <algorithm>
#include <atomic>
#include <cmath>
#include <cstring>
#include <utility>
#define WIN32_LEAN_AND_MEAN
#define NOMINMAX
#include <windows.h>

namespace ae::runtime {
bool Closet::includes(U32 item) const { return std::find(items.begin(),items.end(),item)!=items.end(); }
namespace {
constexpr size_t capacity = 16;
struct Client {
    Id id{}, renewed{};
    AeStatus last{};
    Closet closet;
    Plan original;
    bool lost{};



};
struct Current {
    Id owner{}, since{}, lastTick{};
    Plan plan;
    bool began{}, active{}, next{}, finish{}, abandon{};
    U32 cancelled{}, lastGameMs{};
    bool gameTime{};
};
struct State {
    Port* port{};
    Id serial{}, generation{};
    std::array<Client,capacity> clients{};
    Current live{};
    bool updating{};
    void reset(Id replacement) {
        if (live.owner && port) port->discard();
        og::reset(replacement);
        live = {};
        clients = {};
        generation = replacement;
    }
    Client* find(Id id) {
        if (id) for (auto& c : clients) if (c.id==id) return &c;
        return nullptr;
    }
};
State state;
std::atomic<bool> attached{};
struct ScriptScope {
    void* provider{};
    ScriptCheck consumer{};
    DWORD testThread{};
    bool allowed(bool ownerOnly) const noexcept {
        if (!consumer) return testThread==GetCurrentThreadId();
        if (!provider || !IsThreadAFiber()) return false;
        return GetCurrentFiber()==provider || (!ownerOnly && consumer());
    }
};
ScriptScope scope;
bool onScript(bool ownerOnly=false) noexcept {
    return attached.load(std::memory_order_acquire) && scope.allowed(ownerOnly);
}

template<class Fn> int32_t guard(Fn fn, int32_t fallback=AE2_FAILED) noexcept {
    try { return fn(); } catch (...) { return fallback; }
}
bool finite(AePoint p) { return std::isfinite(p.x) && std::isfinite(p.y) && std::isfinite(p.z); }
bool finite(AePose p) { return finite(p.at) && std::isfinite(p.yaw); }
bool measure(float v) { return std::isfinite(v) && std::abs(v)<=100; }
bool usable(const AePlace& p, U32 kind) {
    if (!p.id || !finite(p.anchor) || p.surfaceCount>AE_MAX_SURFACES || p.bounded>1) return false;
    if (p.bounded && (!finite(p.low) || !finite(p.high) || p.low.x>p.high.x ||
                      p.low.y>p.high.y || p.low.z>p.high.z)) return false;
    if (kind==AE_POLE && (!measure(p.reach) || p.reach<=0)) return false;
    if (kind==AE_SEATED && (!std::isfinite(p.cushionZ) || !measure(p.side) || !measure(p.behind) ||
        !measure(p.ahead) || p.side<=0 || p.behind<=0 || p.ahead<=0 ||
        !measure(p.guestStand) || !measure(p.playerStand))) return false;
    if (kind==AE_EXTRA && (!std::isfinite(p.floorZ) || !p.roomKey)) return false;
    if (kind!=AE_EXTRA && p.surfaceCount) return false;
    for (U32 i=0;i<p.surfaceCount;++i) {
        auto& f=p.surfaces[i];
        if (!finite(f.surface) || f.kind<AE_WALL || f.kind>AE_BED) return false;
    }
    return true;
}
bool validStep(const AeStep& s, U32 kind) {
    if (!s.dictionary || !s.lead || bool(s.partner)!=(kind==AE_SEATED) ||
        s.handCount>2 || (s.handCount && !s.partner)) return false;
    if (!measure(s.right) || !measure(s.forward) || !measure(s.dz) ||
        !measure(s.turn) || !measure(s.partnerDz)) return false;
    for (U32 i=0;i<s.handCount;++i) {
        auto& h=s.hands[i];
        if (!h.wrist || (h.arm!=3 && h.arm!=4) ||
            !measure(h.right) || !measure(h.forward) || !measure(h.dz)) return false;
    }
    return true;
}
bool actors(const AeRequest& r, const AeActor* people, U32 count) {
    if (count>AE_MAX_OCCUPANTS || (count && !people)) return false;
    for (U32 i=0;i<count;++i) {
        if (!present(people[i]) || sameRef(r.player,people[i]) || sameRef(r.guest,people[i])) return false;
        for (U32 j=0;j<i;++j) if (sameRef(people[i],people[j])) return false;
    }
    return true;
}
bool valid(const AeRequest& r) {
    if (!r.requestId || r.kind<AE_HUG || r.kind>AE_SEATED || !present(r.player)) return false;
    if (paired(r.kind) ? (!present(r.guest) || sameRef(r.player,r.guest)) :
                         (r.guest.a || r.guest.b || r.guest.model)) return false;
    if (r.placeCount>AE_MAX_PLACES || (r.placeCount && !r.places) ||
        gesture(r.kind)==bool(r.placeCount) || r.stepCount>AE_MAX_STEPS ||
        (r.stepCount && !r.steps) || native(r.kind)!=bool(r.stepCount) ||
        !actors(r,r.occupants,r.occupantCount)) return false;
    for (U32 i=0;i<r.placeCount;++i) {
        if (!usable(r.places[i],r.kind)) return false;
        for (U32 j=0;j<i;++j) if (r.places[i].id==r.places[j].id) return false;
    }
    for (U32 i=0;i<r.stepCount;++i) if (!validStep(r.steps[i],r.kind)) return false;
    return true;
}

U32 required(U32 kind) {
    if (gesture(kind)) return AE_CAP_GESTURES;
    if (kind==AE_EXTRA) return AE_CAP_INTERACTIVE | AE_CAP_RESERVATION;
    return AE_CAP_NATIVE | AE_CAP_RESERVATION;
}
Environment sample() {
    auto env = state.port->sample();
    if (env.conflict) env.generation = 0;
    return env;
}
int availability(const Environment& env) {
    if (env.conflict) return AE2_CONFLICT;
    if (!env.generation || env.generation!=state.generation || !env.capabilities) return AE2_LOADING;
    return env.manual || state.live.owner ? AE2_BUSY : AE2_OK;
}
Client* link(Id handle, const Environment& env, bool renew=true) {
    auto* c=state.find(handle);
    if (!c || c->lost || !env.generation || env.generation!=state.generation ||
        env.now-c->renewed>AE_LEASE_MS) return nullptr;
    if (renew) c->renewed=env.now;
    return c;
}
bool holds(Id h,Id ticket) {
    auto* c=state.find(h);
    return c && ticket && c->last.ticket==ticket && state.live.owner==h;
}
bool eligible(const AeRequest& req) {
    if (!state.port->valid(req.player,true)) return false;
    return !paired(req.kind) || state.port->valid(req.guest,false) ||
           (gesture(req.kind) && state.port->storyPair(req.player,req.guest));
}

int32_t probe(AeHost* out) {
    if (!out) return AE2_INVALID;
    *out = {sizeof(AeHost),AE_RUNTIME_VERSION,0,AE2_LOADING,0,AE_LEASE_MS,0};
    return guard([&]() -> int {
        if (!onScript()) return AE2_OK;
        auto env=sample();
        out->state=U32(availability(env));
        if (env.generation && env.generation==state.generation) {
            out->generation=env.generation;
            out->capabilities=env.capabilities;
        }
        return AE2_OK;
    });
}
int32_t open(Id generation,Id* out) {
    if (!out) return AE2_INVALID;
    *out=0;
    return guard([&]() -> int {
        if (!onScript()) return AE2_LOADING;
        auto env=sample();
        if (env.conflict) return AE2_CONFLICT;
        if (!env.generation || env.generation!=state.generation) return AE2_LOADING;
        if (generation!=env.generation) return AE2_STALE;
        for (auto& c:state.clients) if (!c.id) {
            c.id=*out=++state.serial;
            c.renewed=env.now;
            return AE2_OK;
        }
        return AE2_BUSY;
    });
}
int32_t close(Id handle) {
    if (!onScript() || !handle) return AE2_STALE;
    if (auto* c=state.find(handle)) {
        og::forget(handle);
        if (state.live.owner==handle) c->lost=true;
        else *c={};
    }
    return AE2_OK;
}

template<class T> bool equal(const std::vector<T>& copy, const T* data) {
    return copy.empty() || std::memcmp(copy.data(),data,sizeof(T)*copy.size())==0;
}
int32_t start(Id handle,const AeRequest* r,Id* out) {
    if (!out) return AE2_INVALID;
    *out=0;
    return guard([&]() -> int {
        if (!onScript()) return AE2_STALE;
        if (!r || (r->size!=sizeof(*r) && r->size!=sizeof(AeLocalizedRequest)) || !valid(*r))
            return AE2_INVALID;
        U32 language=AE_LANG_AUTO;
        if (r->size==sizeof(AeLocalizedRequest)) {
            const auto& extended=*reinterpret_cast<const AeLocalizedRequest*>(r);
            if (extended.reserved || extended.language>AE_LANG_PT) return AE2_INVALID;
            language=extended.language;
        }
        auto env=sample();
        auto* c=link(handle,env);
        if (!c || r->generation!=env.generation || r->requestId<c->last.requestId) return AE2_STALE;
        auto& active=state.live;
        auto req=*r;
        req.occupants=nullptr;
        req.places=nullptr;
        req.steps=nullptr;
        if (r->requestId==c->last.requestId) {
            const auto& orig=c->original;
            if (language!=orig.language || std::memcmp(&req,&orig.req,sizeof(req)) || !equal(orig.places,r->places) ||
                !equal(orig.steps,r->steps) || !equal(orig.occupants,r->occupants)) return AE2_CONFLICT;
            *out=c->last.ticket;
            return AE2_OK;
        }
        if ((env.capabilities & required(r->kind))!=required(r->kind)) return AE2_UNAVAILABLE;
        if (state.updating || env.manual || og::blocksScene()) return AE2_BUSY;
        if (r->reuseTicket) {
            if (!holds(handle,r->reuseTicket) || c->last.stage!=AE_HELD || active.cancelled ||
                !same(active.plan.req.player,r->player) || !same(active.plan.req.guest,r->guest) ||
                !paired(r->kind)) return AE2_STALE;
        } else if (active.owner) return AE2_BUSY;
        if (!eligible(*r)) return AE2_INVALID;
        Plan next{req};
        next.language=language;
        if (r->kind==AE_EXTRA) next.closet=c->closet;
        if (r->placeCount) next.places.assign(r->places,r->places+r->placeCount);
        if (r->stepCount) next.steps.assign(r->steps,r->steps+r->stepCount);
        if (r->occupantCount) next.occupants.assign(r->occupants,r->occupants+r->occupantCount);
        Plan saved=next;
        c->original=std::move(saved);
        active={handle,env.now,env.now,std::move(next)};
        *out=++state.serial;
        c->last={*out,env.generation,r->requestId,0,AE_PENDING};



        return AE2_OK;
    });
}
int32_t poll(Id handle,Id ticket,AeStatus* out) {
    if (!out) return AE2_INVALID;
    *out={};
    return guard([&]() -> int {
        if (!onScript()) return AE2_STALE;
        auto env=sample();
        auto* c=link(handle,env,false);
        if (!c || (ticket && c->last.ticket!=ticket)) return AE2_STALE;
        c->renewed=env.now;
        if (ticket) *out=c->last;
        else out->generation=env.generation;



        return AE2_OK;
    });
}
int32_t command(Id handle,Id ticket,U32 value) {
    return guard([&]() -> int {
        if (!onScript()) return AE2_STALE;
        auto* c=link(handle,sample());
        if (!c || !holds(handle,ticket)) return AE2_STALE;
        auto& active=state.live;
        auto kind=active.plan.req.kind;
        if (value==AE_CANCEL || value==AE_ABANDON || (value==AE_RELEASE && c->last.stage==AE_HELD)) {
            active.cancelled=AE_CANCELLED;
            if (value==AE_ABANDON) active.abandon=true;



            return AE2_OK;
        }
        if (c->last.stage!=AE_PLAYING || active.cancelled) return AE2_INVALID;
        if (value==AE_COMPLETE_GESTURE && gesture(kind)) active.finish=true;
        else if (value==AE_NEXT && native(kind)) active.next=true;
        else return AE2_UNSUPPORTED;



        return AE2_OK;
    });
}
int32_t occupants(Id handle,Id ticket,const AeActor* list,U32 count) {
    return guard([&]() -> int {
        if (!onScript() || !link(handle,sample()) || !holds(handle,ticket)) return AE2_STALE;
        auto& plan=state.live.plan;
        if (state.updating) return AE2_BUSY;
        if (!actors(plan.req,list,count)) return AE2_INVALID;
        if (count) plan.occupants.assign(list,list+count);
        else plan.occupants.clear();
        plan.req.occupantCount=count;
        ++plan.census;
        return AE2_OK;
    });
}

int32_t wardrobe(Id handle,const Id* donors,U32 nd,const U32* items,U32 ni) {
    return guard([&]() -> int {
        if (!onScript()) return AE2_STALE;
        auto* c=link(handle,sample());
        if (!c) return AE2_STALE;
        if (nd>AE_MAX_DONORS || ni>AE_MAX_ITEMS || (nd && !donors) || (ni && !items)) return AE2_INVALID;
        Closet next;
        for (U32 i=0;i<nd;++i) {
            if (!donors[i]) return AE2_INVALID;
            next.donors.push_back(donors[i]);
        }
        for (U32 i=0;i<ni;++i) {
            if (!items[i]) return AE2_INVALID;
            next.items.push_back(items[i]);
        }
        c->closet=std::move(next);
        return AE2_OK;
    });
}
int snapshot(Client& c,AeActor actor,AePiece* buffer,U32 size) {
    if (!buffer || !size || size>AE_MAX_PIECES || !present(actor) ||
        !state.port->valid(actor,true)) return -1;
    AePiece staged[AE_MAX_PIECES]{};
    auto count=state.port->read(actor,c.closet,staged,size);
    if (count<0 || count>int(size)) return -1;
    for (int i=0;i<count;++i)
        if (!U32(staged[i].key) || !staged[i].variant || !staged[i].category) return -1;
    std::copy_n(staged,count,buffer);
    return count;
}
int32_t read(Id handle,AeActor actor,AePiece* buffer,U32 size) {
    return guard([&]() -> int {
        if (!onScript()) return -1;
        auto env=sample();
        auto* c=link(handle,env);
        return c && (env.capabilities & AE_CAP_WARDROBE) ? snapshot(*c,actor,buffer,size) : -1;
    },-1);
}
int32_t prepare(Id handle,AePiece* p) {
    return guard([&]() -> int {
        if (!onScript() || !p || !U32(p->key)) return -1;
        auto env=sample();
        auto* c=link(handle,env);
        if (!c || !(env.capabilities & AE_CAP_WARDROBE)) return -1;
        auto copy=*p;
        int result=state.port->prepare(copy,c->closet);
        if ((result!=0 && result!=1) || (result==1 && !copy.variant) ||
            U32(p->key)!=U32(copy.key) || (p->variant && (copy.key!=p->key || copy.variant!=p->variant)) ||
            ((p->key>>32) && copy.key!=p->key) || copy.category!=p->category) return -1;
        *p=copy;
        return result;
    },-1);
}

int32_t apply(Id handle,AeActor actor,const AeOutfit* cmd) {
    return guard([&]() -> int {
        if (!onScript()) return AE2_STALE;
        auto env=sample();
        auto* c=link(handle,env);
        if (!c) return AE2_STALE;
        auto& live=state.live;
        if (env.manual || state.updating || (live.owner &&
            (live.owner!=handle || !same(actor,live.plan.req.player) || !native(live.plan.req.kind) ||
             (c->last.stage!=AE_PLAYING && c->last.stage!=AE_HELD)))) return AE2_BUSY;
        if (!(env.capabilities & AE_CAP_WARDROBE)) return AE2_UNAVAILABLE;
        if (!cmd || cmd->reserved || cmd->expectedCount>AE_MAX_PIECES ||
            cmd->wearCount>AE_MAX_PIECES || cmd->removeCount>AE_MAX_PIECES ||
            (cmd->expectedCount && !cmd->expected) || (cmd->wearCount && !cmd->wear) ||
            (cmd->removeCount && !cmd->remove)) return AE2_INVALID;
        AePiece before[AE_MAX_PIECES]{};
        auto count=snapshot(*c,actor,before,AE_MAX_PIECES);
        if (count<0) return AE2_UNAVAILABLE;
        if (U32(count)!=cmd->expectedCount || (count && std::memcmp(before,cmd->expected,count*sizeof(AePiece))))
            return AE2_CONFLICT;
        for (U32 i=0;i<cmd->removeCount;++i) {
            auto item=cmd->remove[i];
            if (!item || std::none_of(before,before+count,[&](auto& p){ return U32(p.key)==item; }))
                return AE2_INVALID;
        }
        for (U32 i=0;i<cmd->wearCount;++i) {
            auto part=cmd->wear[i];
            if (!U32(part.key) || !part.variant || (!part.category && !c->closet.includes(U32(part.key))))
                return AE2_INVALID;
            auto ready=prepare(handle,&part);
            if (ready!=1) return ready==0 ? AE2_LOADING : AE2_INVALID;
        }
        if (!link(handle,sample()) || !state.port->valid(actor,true)) return AE2_STALE;
        return state.port->apply(actor,*cmd);
    });
}
int32_t dance(Id handle,AeActor player,U32* out) {
    if (!out) return AE2_INVALID;
    *out=0;
    return guard([&]() -> int {
        if (!onScript()) return AE2_STALE;
        auto env=sample();
        if (!link(handle,env)) return AE2_STALE;
        if (env.manual || state.live.owner) return AE2_BUSY;
        if (!(env.capabilities&AE_CAP_DANCE_OBSERVER)) return AE2_UNAVAILABLE;
        if (!present(player) || !state.port->valid(player,true)) return AE2_INVALID;
        *out=state.port->dancing(player) ? 1 : 0;
        return AE2_OK;
    });
}

void closing(AeStatus& s,U32 reason) {
    s.stage=AE_CLOSING;
    s.reason=reason;
}
void drain(Client& c) {
    auto& a=state.live;
    auto& s=c.last;
    bool hold=s.reason==AE_VOLUNTARY && a.plan.req.kind==AE_SEATED &&
              a.plan.req.holdAfterMs && s.activeMs>=a.plan.req.holdAfterMs && !a.cancelled;
    bool ok=true;
    if (a.began || a.plan.req.reuseTicket) {
        try { ok=state.port->restore(a.plan,hold,!a.abandon); }
        catch (...) { ok=false; }
    }
    // A restoration may yield on the game fiber. Never turn a late cancellation into success.
    auto env=sample();
    if (env.generation!=state.generation) { state.reset(env.generation); return; }
    if (!ok) { state.port->discard(); s.reason=AE_RESTORE_FAILED; }
    else if (c.lost || env.now-c.renewed>AE_LEASE_MS) s.reason=AE_CLIENT_GONE;
    else if (a.cancelled) s.reason=a.cancelled;
    else if (!eligible(a.plan.req)) s.reason=AE_ACTOR_LOST;
    if (hold && s.reason==AE_VOLUNTARY) { s.stage=AE_HELD; return; }
    if (hold && ok) {
        if (!state.port->restore(a.plan,false,!a.abandon)) s.reason=AE_RESTORE_FAILED;
    }
    s.stage=(s.reason==AE_GESTURE_DONE || s.reason==AE_VOLUNTARY) ? AE_FINISHED : AE_INTERRUPTED;
    a={};
}
void advance() {
    auto env=sample();
    if (env.generation!=state.generation) state.reset(env.generation);
    for (auto& c:state.clients) if (c.id && (c.lost || env.now-c.renewed>AE_LEASE_MS)) {
        og::forget(c.id);
        if (c.id!=state.live.owner) c={};
        else c.lost=true;
    }
    auto& a=state.live;
    auto* owner=state.find(a.owner);
    if (!owner) return;
    auto& s=owner->last;
    auto& req=a.plan.req;
    if (owner->lost) a.cancelled=AE_CLIENT_GONE;
    else if (env.manual || (env.capabilities & required(req.kind))!=required(req.kind))
        a.cancelled=AE_WORLD_BLOCKED;
    else if (!eligible(req)) a.cancelled=AE_ACTOR_LOST;
    if (s.stage==AE_CLOSING) {
        if (a.cancelled) s.reason=a.cancelled;
        if (a.began && !a.cancelled && !state.port->released(env)) return;
        drain(*owner);
        return;
    }
    if (a.cancelled) return closing(s,a.cancelled);
    if (!(s.signals&AE_CONFIRMED) && env.now-a.since>10000) return closing(s,AE_TIMEOUT);
    const bool first=!a.began;
    a.began=true;
    if (first) s.stage=AE_STARTING;
    auto p=state.port->tick(a.plan,s,first,std::exchange(a.next,false),env.focused);
    auto after=sample();
    if (after.generation!=env.generation) { state.reset(after.generation); return; }
    if (a.cancelled || owner->lost) return closing(s,owner->lost ? AE_CLIENT_GONE : a.cancelled);
    if (p.reason) return closing(s,p.reason);
    if (s.stage==AE_HELD) return;
    s.placeId=p.place;
    s.step=p.step;
    if (p.changes!=s.changes) s.signals|=AE_STEP_CHANGED;
    s.changes=p.changes;
    if (env.focused) s.signals|=AE_FOCUSED;
    else s.signals&=~U32(AE_FOCUSED);
    const bool confirmed=p.mask==(paired(req.kind)?3u:1u);
    const auto wall=env.now-a.lastTick;
    const auto elapsed=env.gameTime ? Id(U32(env.gameMs-a.lastGameMs)) : wall;
    const bool continuous=a.gameTime==env.gameTime && wall<=250 && elapsed<=250;
    a.lastTick=env.now;
    a.lastGameMs=env.gameMs;
    a.gameTime=env.gameTime;
    if (!confirmed) {
        a.active=false;
        if (p.ended || a.finish) return closing(s,AE_CLIP_MISSING);
        s.stage=AE_STARTING;
        return;
    }
    if (a.active && env.focused && continuous) s.activeMs+=elapsed;
    a.active=env.focused;
    s.signals|=AE_CONFIRMED;
    if (p.climax) s.signals|=AE_CLIMAX;
    s.stage=AE_PLAYING;
    if (p.ended) {
        if (!p.voluntary || !env.focused || gesture(req.kind)) return closing(s,AE_AUTO_END);
        if (req.kind==AE_SEATED && s.activeMs<req.holdAfterMs) return closing(s,AE_CANCELLED);
        s.signals|=AE_END_PRESSED;
        return closing(s,AE_VOLUNTARY);
    }
    if (a.finish && gesture(req.kind)) closing(s,AE_GESTURE_DONE);
}
const AeRuntime api{AE_RUNTIME_MAJOR,sizeof(AeRuntime),AE_RUNTIME_VERSION,0,probe,open,close,
                    start,poll,command,occupants,wardrobe,read,prepare,apply,dance};
}

// Called under loader lock. Do not clear script state or acquire a UI lock here.
void detach() noexcept { attached.store(false,std::memory_order_release); }
void bind(Port* port,ScriptCheck check) noexcept {
    detach();
    state.reset(0);
    state.port=port;
    scope={check && IsThreadAFiber() ? GetCurrentFiber() : nullptr,check,check ? 0 : GetCurrentThreadId()};
    if (port) attached.store(true,std::memory_order_release);
}
bool owns() noexcept { return onScript() && state.live.owner && state.live.began; }
int clientFrame(Id handle,Environment& env,bool& busy) noexcept {
    if (!onScript()) return AE2_STALE;
    if (state.updating) return AE2_BUSY;
    return guard([&]() -> int {
        env=sample();
        busy=env.manual || state.live.owner;
        if (env.conflict) return AE2_CONFLICT;
        if (!env.generation || env.generation!=state.generation) return AE2_LOADING;
        if (handle && !link(handle,env)) return AE2_STALE;
        return AE2_OK;
    });
}
bool allowReturn() noexcept { return onScript() && state.live.owner && !state.live.abandon; }
bool advancing() noexcept {
    if (!owns() || state.live.cancelled) return false;
    auto* c=state.find(state.live.owner);
    return c && !c->lost && c->last.stage!=AE_CLOSING;
}
void interrupt(U32 reason) noexcept {
    if (onScript() && state.live.owner) state.live.cancelled=reason==AE_NONE ? AE_WORLD_BLOCKED : reason;
}
void tick() noexcept {
    if (!onScript(true) || state.updating) return;
    state.updating=true;
    try { advance(); }
    catch (const Revoked&) {
        if (auto* c=state.find(state.live.owner)) closing(c->last,AE_ACTOR_LOST);
    }
    catch (...) {
        if (auto* c=state.find(state.live.owner)) closing(c->last,AE_WORLD_BLOCKED);
    }
    state.updating=false;
}
}

extern "C" __declspec(dllexport) int32_t AdultEnterpriseGetApi(uint32_t major,uint32_t bytes,AeRuntime* out) {
    if (major!=AE_RUNTIME_MAJOR) return AE2_UNSUPPORTED;
    if (!out || bytes<sizeof(AeRuntime)) return AE2_INVALID;
    *out=ae::runtime::api;
    return AE2_OK;
}
