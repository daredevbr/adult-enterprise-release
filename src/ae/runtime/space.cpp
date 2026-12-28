#include "space.hpp"
#include <algorithm>
#include <limits>
#include <numbers>

namespace ae::runtime {
bool Space::inside(const AePlace& p,AePoint a) {
    return !p.bounded || (a.x>=p.low.x && a.x<=p.high.x && a.y>=p.low.y && a.y<=p.high.y &&
                          a.z>=p.low.z && a.z<=p.high.z);
}
bool Space::insidePose(const AePlace& p,AePoint a) {
    // Only the two confirmed roots can descend to the measured floor.
    // Arrival and visitors still use the standing bounds, even on a shared key.
    if (p.bounded && a.z<p.low.z && a.z>=p.floorZ) a.z=p.low.z;
    return inside(p,a);
}
bool Space::inRoom(const AePlace& p,AePoint a) {
    if (!inside(p,a)) return false;
    if (nearPoint(a,p.anchor.at,2.65f,1.35f)) return true;
    for (U32 i=0;i<p.surfaceCount;++i) {
        auto spot=p.surfaces[i].surface.at;
        spot.z=p.anchor.at.z;
        if (nearPoint(a,spot,1.25f,1.35f)) return true;
    }
    return false;
}
bool Space::inSeat(const AePlace& p,AePoint a) {
    if (std::abs(a.z-p.anchor.at.z)>1.20f || !inside(p,a)) return false;
    auto dx=a.x-p.anchor.at.x,dy=a.y-p.anchor.at.y;
    auto s=std::sin(p.anchor.yaw),c=std::cos(p.anchor.yaw);
    auto forward=-dx*s+dy*c;
    return std::abs(dx*c+dy*s)<=p.side && forward>=-p.behind && forward<=p.ahead;
}
bool Space::freeSurface(const AePlace& p,AePoint at,std::span<const Body> crowd) {
    at.z=p.anchor.at.z;
    if (!inside(p,at)) return false;
    for (const auto& actor:crowd)
        if (inRoom(p,actor.pose.at) && nearPoint(at,actor.pose.at,1.18f)) return false;
    return true;
}
bool Space::arrived(const AePlace& p,const Body& a,const Body& b) {
    auto valid=[&](const Body& actor) {
        return actor.eligible && actor.room==p.roomKey && inside(p,actor.pose.at) &&
               nearPoint(p.anchor.at,actor.pose.at,1.55f);
    };
    return valid(a) && valid(b);
}
U32 Space::danceFloor(const AePlace& p,const Body& a,const Body& b,std::span<const Body> crowd) {
    // The standing roots stay in place. Keep a clear strip between them,
    // including its ends, even when a visitor is on the other side of a room seam.
    constexpr float margin=.55f;
    auto fits=[&](const Body& person) {
        const auto at=person.pose.at;
        return person.eligible && person.visible && std::isfinite(person.pose.yaw) &&
               person.room==p.roomKey && inside(p,at) && nearPoint(at,p.anchor.at,1.6f,.35f) &&
               at.z>=p.floorZ && at.z-p.floorZ<=1.4f &&
               at.x>=p.low.x+margin && at.x<=p.high.x-margin &&
               at.y>=p.low.y+margin && at.y<=p.high.y-margin;
    };
    if (!p.id || !p.bounded || !p.roomKey || !fits(a) || !fits(b)) return AE_WORLD_BLOCKED;
    const auto from=a.pose.at,to=b.pose.at;
    const auto dx=to.x-from.x,dy=to.y-from.y;
    const auto d2=dx*dx+dy*dy;
    if (!(d2>=.65f*.65f && d2<=1.6f*1.6f) || std::abs(to.z-from.z)>.25f) return AE_WORLD_BLOCKED;
    for (const auto& body:crowd) {
        if (sameRef(body.who,a.who) || sameRef(body.who,b.who)) return AE_WORLD_BLOCKED;
        const auto v=body.pose.at;
        if (!std::isfinite(v.x) || !std::isfinite(v.y) || !std::isfinite(v.z)) return AE_WORLD_BLOCKED;
        const auto t=std::clamp(((v.x-from.x)*dx+(v.y-from.y)*dy)/d2,0.f,1.f);
        const auto x=v.x-(from.x+t*dx),y=v.y-(from.y+t*dy);
        if (std::abs(v.z-(from.z+t*(to.z-from.z)))<=1.25f && x*x+y*y<.95f*.95f)
            return AE_OCCUPIED;
    }
    return AE_NONE;
}
AePose Space::lead(const AePlace& p,const AeStep& step) {
    return {offset(p.anchor,step.right,step.forward,step.dz),p.anchor.yaw+step.turn};
}
AePose Space::guest(const AePlace& p,const AeStep& step,float height) {
    auto pose=p.anchor;
    if (std::isfinite(height) && height>0)
        pose.at.z+=step.partnerDz+.53f*(std::clamp(height,1.67f,1.92f)-1.72f);
    return pose;
}
std::optional<AePoint> Space::hand(const AePlace& p,const AeHand& h,float wristZ,float height,bool male) {
    if (!male || !(height>=1.65f && height<=1.83f) ||
        !(wristZ>p.cushionZ-.070f && wristZ<p.cushionZ+.035f)) return {};
    auto point=offset(p.anchor,h.right,h.forward);
    point.z=p.cushionZ+h.dz;
    return point;
}
AePose Space::stand(const AePlace& p,bool seat,bool player) {
    const auto forward=seat?(player?p.playerStand:p.guestStand):(player?.82f:0.f);
    return {offset(p.anchor,0,forward),p.anchor.yaw+(player?std::numbers::pi_v<float>:0.f)};
}
AePose Space::floor(const AePlace& p) {
    auto result=p.anchor;
    result.at.z=p.floorZ;
    return result;
}

PlaceUse Space::use(const Plan& plan,const AePlace& p,AePoint player,std::span<const Body> crowd,bool active) {
    PlaceUse result{p.id,{}};
    auto block=[](Obstacle why){ return PlaceUse{0,{},why}; };
    if (plan.req.kind==AE_PAIR_DANCE) return block(Obstacle::Unsafe); // requires both roots
    if (plan.req.kind==AE_FLOOR)
        return nearPoint(player,p.anchor.at,active?5.f:1.5f) ? result : PlaceUse{};
    if (plan.req.kind==AE_EXTRA && p.bounded &&
        (!inside(p,stand(p,false,false).at) || !inside(p,stand(p,false,true).at)))
        return block(Obstacle::Unsafe);
    const bool pole=plan.req.kind==AE_POLE;
    if (pole && (!nearPoint(player,p.anchor.at,4.5f,1.35f) || (!active && !inside(p,player)))) return {};
    for (const auto& b:crowd) {
        if (sameRef(b.who,plan.req.player) || sameRef(b.who,plan.req.guest)) continue;
        const auto at=b.pose.at;
        if (plan.req.kind==AE_EXTRA) {
            if (inRoom(p,at)) return block(Obstacle::Occupied);
            continue;
        }
        if (!pole && !inSeat(p,at)) continue;
        auto it=std::find_if(plan.occupants.begin(),plan.occupants.end(),
                             [&](AeActor a) { return sameRef(b.who,a); });
        auto obstacle=!b.eligible ? Obstacle::Ineligible :
                      it==plan.occupants.end() ? Obstacle::Unlisted :
                      it->model!=b.who.model ? Obstacle::Replaced : Obstacle::Clear;
        const bool authorized=obstacle==Obstacle::Clear;
        if (pole) {
            const auto eligible=authorized && (active || b.visible) &&
                nearPoint(at,p.anchor.at,p.reach+(active?.24f:0.f),active?.78f:p.reach>1.f?.24f:.5f);
            if (!eligible && !nearPoint(at,p.anchor.at,1.02f,.82f)) continue;
            if (!eligible || !result.yield.empty()) return block(authorized?Obstacle::Occupied:obstacle);
        } else if (!authorized) return block(obstacle);
        result.yield.push_back(b.who);
    }
    return result;
}
PlaceUse Space::choose(const Plan& plan,AePoint player,std::span<const Body> crowd,U32 keep,
                       std::span<const U32> blocked) {
    PlaceUse result{};
    float distance=std::numeric_limits<float>::max();
    for (auto& p:plan.places) {
        if (std::find(blocked.begin(),blocked.end(),p.id)!=blocked.end()) continue;
        auto choice=use(plan,p,player,crowd);
        if (!choice.id) {
            if (!result.id) result.obstacle=choice.obstacle;
            continue;
        }
        const auto metric=plan.req.kind==AE_POLE ? distance2(player,p.anchor.at) :
                                                  float(choice.yield.size());
        if (metric<distance || (metric==distance && keep==p.id)) {
            result=std::move(choice);
            distance=metric;
        }
    }
    return result;
}
}
