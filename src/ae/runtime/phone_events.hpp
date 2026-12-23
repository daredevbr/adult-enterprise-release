#pragma once

#error Only the private desktop test target may observe phone deliveries

#include "onlygram.hpp"

// Script fibers serialize the client API with the AE tick. No I/O or game
// calls in this observer. Keep receipt order across phone and scene calls.
namespace ae::laboratory {
struct PhoneEvents {
    enum Operation : uint32_t { Phone, Start, Poll, Command };
    struct Delivery {
        uint32_t channel{},key{};
        AeOgEvent event{};
        Operation op{};
        uint32_t kind{};
        AeStatus receipt{};
    };
    std::array<Delivery,2*og::capacity> items{};
    uint32_t size{},dropped{};
    bool armed{};
    void add(uint32_t channel,const AeOgEvent& event,bool physicalBack=false) noexcept {
        if (!armed || !event.kind) return;
        if (size>=items.size()) { ++dropped; return; }
        uint32_t key=0;
        if (event.kind>=AE_OG_UP && event.kind<=AE_OG_LANGUAGE)
            key=event.kind==AE_OG_BACK && !physicalBack ? uint32_t(AE_OG_ACCEPT) : event.kind;
        items[size++]={channel,key,event};
    }
    void scene(uint32_t channel,Operation op,uint32_t kind,const AeStatus& s,uint32_t cmd=0) noexcept {
        if (!armed || !s.ticket) return;
        if (size>=items.size()) { ++dropped; return; }
        items[size++]={channel,cmd,{},op,kind,s};
    }
};
inline PhoneEvents phoneEvents;

// Per-client state. Capture the channel at admission, before any suspension
// or withdrawal of the client's section. Never expose the client handle.
struct SceneTrace {
    uint32_t channel{},kind{},stage{},reason{},signals{};
    void start(og::Router& r,uint64_t handle,uint32_t activity,const AeStatus& s) noexcept {
        *this={};
        if (!phoneEvents.armed) return;
        if (const auto* slot=r.find(handle)) channel=uint32_t(slot-r.slots.data())+1;
        kind=activity;
        phoneEvents.scene(channel,PhoneEvents::Start,kind,s);
    }
    void poll(const AeStatus& s) noexcept {
        if (!kind || (stage==s.stage && reason==s.reason && signals==s.signals)) return;
        stage=s.stage;
        reason=s.reason;
        signals=s.signals;
        phoneEvents.scene(channel,PhoneEvents::Poll,kind,s);
    }
    void command(uint32_t cmd,const AeStatus& s) const noexcept {
        if (kind) phoneEvents.scene(channel,PhoneEvents::Command,kind,s,cmd);
    }
};
}
