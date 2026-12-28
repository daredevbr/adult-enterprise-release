#pragma once
#include "../../oanim.h"
#include "../host/fence.hpp"
#include "../runtime/gesture_exit.hpp"

namespace ae::game {
// The input of the current pose pass is the game's local pose. Keep the
// authored hierarchy intact while retargeting and blend only the local output.
// No bind pose as destination, no position or heading command to either ped.
struct GestureBlend {
    float weight{};
    bool valid{true};

    void rotation(float* authored,const float* incoming) {
        if (!weight) return;
        float n=0;
        for (int i=0;i<4;++i) n+=incoming[i]*incoming[i];
        if (!(n>1e-8f) || !std::isfinite(n)) {
            valid=false;
            return;
        }
        float dst[4];
        const float scale=1/std::sqrt(n);
        for (int i=0;i<4;++i) dst[i]=incoming[i]*scale;
        ostim::qmath::slerp(authored,dst,weight,authored);
    }

    void translation(float* authored,const float* incoming) {
        if (!weight) return;
        for (int i=0;i<3;++i) {
            if (!std::isfinite(incoming[i])) {
                valid=false;
                return;
            }
        }
        for (int i=0;i<3;++i) authored[i]=std::lerp(authored[i],incoming[i],weight);
    }
};

// One script producer, two asynchronous readers. The script submits a
// complete pair in one publication, and cannot skip or reuse a receipt.
struct GestureFrames {
    PoseFence fence;
    uint64_t serial{};

    template<class Slot,class Publish>
    runtime::ExitAck step(Slot& left,Slot& right,runtime::ExitStep sample,uint64_t& sequence,Publish publish) {
        using runtime::ExitAck;
        if (&left==&right || left.exitSequence!=sequence || right.exitSequence!=sequence)
            return ExitAck::Lost;
        if (sequence && (!fence.confirmed(0,sequence) || !fence.confirmed(1,sequence)))
            return ExitAck::Waiting;
        if (sample.verify)
            return sequence && left.exitWeight==1 && right.exitWeight==1 ? ExitAck::Applied : ExitAck::Lost;
        if (!(sample.weight>0 && sample.weight<=1) || serial==UINT64_MAX) return ExitAck::Lost;
        sequence=++serial;
        left.exitSequence=right.exitSequence=sequence;
        left.exitWeight=right.exitWeight=sample.weight;
        publish();
        return ExitAck::Applied;
    }
};
}
