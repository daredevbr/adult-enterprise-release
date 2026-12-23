#pragma once
#include "space.hpp"
#include <algorithm>

namespace ae::runtime {
// INPUT_DANCE is contextual. It must be accompanied by changing local poses.
// Polling never owns a task, a prompt, a control or an animation dictionary.
class FloorMotion {
public:
    struct Frame {
        AePose base;
        std::array<AePoint,3> joints; // pelvis, left wrist, right wrist
    };
    void reset() { *this={}; }
    template<typename Read>
    bool sample(Id world,AeActor player,bool contextual,U32 time,Read read) {
        if (!world || !contextual) { reset(); return false; }
        if (generation!=world || !same(actor,player) || time-last>400) {
            reset();
            generation=world;
            actor=player;
        }
        if (seen && time-last<75) return active;
        const Frame f=read();
        auto c=std::cos(f.base.yaw),s=std::sin(f.base.yaw);
        auto local=f.joints;
        for (auto& pt:local) {
            float x=pt.x-f.base.at.x,y=pt.y-f.base.at.y;
            pt={x*c+y*s,y*c-x*s,pt.z-f.base.at.z};
            if (!(distance2(pt,{})<6.25f)) { reset(); return false; }
        }
        if (!(distance2(local[0],local[1])>.003f && distance2(local[0],local[2])>.003f)) {
            reset(); return false;
        }
        if (seen && nearPoint(origin,f.base.at,.45f,.22f)) {
            const auto pelvis=distance2(local[0],previous[0]);
            const auto wrist=std::max(distance2(local[1],previous[1]),distance2(local[2],previous[2]));
            if (time-lastMotion>650) active=primed=false;
            if (pelvis>.015f*.015f || wrist>.035f*.035f) {
                if (primed) active=true;
                primed=true;
                lastMotion=time;
            }
        } else active=primed=false;
        seen=true;
        origin=f.base.at;
        previous=local;
        last=time;
        return active;
    }
private:
    Id generation{};
    AeActor actor{};
    AePoint origin{};
    std::array<AePoint,3> previous{};
    U32 last{},lastMotion{};
    bool seen{},primed{},active{};
};
}
