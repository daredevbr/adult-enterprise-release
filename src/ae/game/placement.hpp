#pragma once
#include <algorithm>
#include <array>
#include <cstddef>

namespace ae::game::placement {
enum class Axis { X,Y,Z,Angle,Scale,Bend,Reset,Save,Recall };
inline constexpr std::array<float,6> strides{.5f,1,5,10,25,50};
inline constexpr std::array<float,6> turns{1,5,15,30,45,90};
inline constexpr std::array<float,6> scales{.5f,1,2,5,5,10};

// Centimetres, degrees and relative percent. A visit owns the adjustments.
// Actor entries travel with the person, independently of their role.
struct Offset {
    float x{},y{},z{},rotation{},scale{100};
    int bend{};
    bool operator==(const Offset&) const=default;
};
struct Entry {
    Offset target{},saved{};
    bool used{};
    bool adjust(Axis axis,int direction,int step,bool scaleAllowed,bool bendAllowed) {
        if (step<0 || static_cast<size_t>(step)>=strides.size() || direction < -1 || direction > 1) return false;
        const auto i=static_cast<size_t>(step);
        if (axis==Axis::Save) { saved=target; used=true; return true; }
        if (axis==Axis::Reset) { target={}; return true; }
        if (axis==Axis::Recall) {
            if (!used || (!scaleAllowed && saved.scale!=100) || (!bendAllowed && saved.bend)) return false;
            target=saved;
            return true;
        }
        if (!direction) return false;
        auto move=[&](float& v,float amount,float low,float high) {
            v=std::clamp(v+float(direction)*amount,low,high);
        };
        switch (axis) {
        case Axis::X: move(target.x,strides[i],-200,200); break;
        case Axis::Y: move(target.y,strides[i],-200,200); break;
        case Axis::Z: move(target.z,strides[i],-200,200); break;
        case Axis::Angle: move(target.rotation,turns[i],-180,180); break;
        case Axis::Scale:
            if (!scaleAllowed) return false;
            move(target.scale,scales[i],75,125);
            break;
        case Axis::Bend:
            if (!bendAllowed) return false;
            target.bend=std::clamp(target.bend+direction,-10,9);
            break;
        default: return false;
        }
        return true;
    }
};

struct State {
    std::array<Offset,17> target{},saved{};
    std::array<bool,17> used{},canScale{},canBend{};
    void put(size_t index,const Entry& entry,bool scale=false,bool bend=false) {
        if (index>=target.size()) return;
        target[index]=entry.target;
        saved[index]=entry.saved;
        used[index]=entry.used;
        canScale[index]=scale;
        canBend[index]=bend;
    }
};
} // namespace ae::game::placement
