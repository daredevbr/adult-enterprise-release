#pragma once
#include "service.hpp"
#include <cmath>
#include <optional>

namespace ae::runtime {
inline float distance2(AePoint a,AePoint b) {
    auto x=a.x-b.x,y=a.y-b.y,z=a.z-b.z;
    return x*x+y*y+z*z;
}
inline bool nearPoint(AePoint a,AePoint b,float radius,float height=1.45f) {
    return std::abs(a.z-b.z)<=height && distance2(a,b)<=radius*radius;
}
inline AePoint offset(AePose anchor,float right,float forward,float dz=0) {
    auto s=std::sin(anchor.yaw),c=std::cos(anchor.yaw);
    return {anchor.at.x+right*c-forward*s,anchor.at.y+right*s+forward*c,anchor.at.z+dz};
}
struct Body {
    AeActor who{};
    AePose pose{};
    U32 room{};
    bool visible{},frozen{},eligible{};
};
enum class Obstacle : uint8_t { Clear, Unlisted, Replaced, Ineligible, Occupied, Gone, Unsafe, Quieter };
struct PlaceUse {
    U32 id{};
    std::vector<AeActor> yield;
    Obstacle obstacle{};
};
struct Space {
    static bool inside(const AePlace&,AePoint);
    static bool insidePose(const AePlace&,AePoint);
    static bool inRoom(const AePlace&,AePoint);
    static bool inSeat(const AePlace&,AePoint);
    static bool freeSurface(const AePlace&,AePoint,std::span<const Body>);
    static bool arrived(const AePlace&,const Body&,const Body&);
    static U32 danceFloor(const AePlace&,const Body&,const Body&,std::span<const Body>);
    static AePose lead(const AePlace&,const AeStep&);
    static AePose guest(const AePlace&,const AeStep&,float height);
    static std::optional<AePoint> hand(const AePlace&,const AeHand&,float wristZ,float height,bool male);
    static AePose stand(const AePlace&,bool seat,bool player);
    static AePose floor(const AePlace&);
    static PlaceUse use(const Plan&,const AePlace&,AePoint,std::span<const Body>,bool active=false);
    static PlaceUse choose(const Plan&,AePoint,std::span<const Body>,U32 keep=0,
                           std::span<const U32> blocked={});
};
}
