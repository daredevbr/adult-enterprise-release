// SPDX-License-Identifier: GPL-3.0-only
// An audio selection belongs to a cast member, not a pose, slot or role.
// No entity references leave the script thread.
#pragma once
#include "voice.hpp"
#include "voice_sheet.hpp"
#include <array>
#include <string>

namespace ae::game {
struct VocalSession {
    struct Part {
        VoiceOwner owner{};
        bool female{};
        std::string pack;
        int volume{-1};
    };
    std::vector<Part> cast;
    std::array<std::vector<std::string>,2> choices;
    bool enabled{true};
    int strength{100};
    uint64_t revision{};
    std::array<std::string,2> defaults{"default","default"};

    const std::string& selected(const Part& entry) const {
        return entry.pack.empty()?defaults[entry.female]:entry.pack;
    }
    VoiceSheet sheet() const {
        VoiceSheet page{{},enabled,strength,revision};
        page.cast.reserve(cast.size());
        for (const auto& p:cast)
            page.cast.push_back({p.owner.valid(),selected(p),p.volume});
        return page;
    }
    // Validate the displayed actor again. Never apply an old edit to a new
    // speaker after a role swap, a change of cast or a suspended visit.
    bool adjust(uint64_t source,size_t slot,VoiceOwner who,int row,int dir,bool sync,int level) {
        if ((dir!=1 && dir!=-1) || revision!=source || !revision) return false;
        if (row==4) { reset(sync,level); return true; }
        if (row==2) { enabled=!enabled; return true; }
        if (row==3 && enabled) { strength=std::clamp(strength+dir*10,20,200); return true; }
        if (slot>=cast.size() || !who.valid() || cast[slot].owner!=who) return false;
        auto& entry=cast[slot];
        if (row==1) {
            const int current=entry.volume<0?0:entry.volume/5+1;
            const int next=(current+dir+22)%22;
            entry.volume=next?(next-1)*5:-1;
            return true;
        }
        if (row!=0) return false;
        const auto& packs=choices[entry.female];
        if (packs.empty()) return false;
        const auto it=std::find(packs.begin(),packs.end(),selected(entry));
        const int current=it==packs.end()?0:int(it-packs.begin()),count=int(packs.size());
        entry.pack=packs[(current+dir+count)%count];
        return true;
    }

    void reset(bool active,int level) {
        enabled=active;
        strength=std::clamp(level,20,200);
        for (auto& p:cast) {
            p.pack.clear();
            p.volume=-1;
        }
    }
    // An invalid key never matches a vacant, collective or retired slot.
    const Part* lookup(const VoiceOwner& who) const {
        if (who.valid()) for (const auto& p:cast) if (p.owner==who) return &p;
        return nullptr;
    }
    template<class Read>
    void update(size_t count,Read read) {
        std::array<Part,8> sampled{};
        if (count>sampled.size()) { if (!cast.empty()) ++revision; cast.clear(); return; }
        bool changed=cast.size()!=count;
        for (size_t i=0;i<count;++i) {
            sampled[i]=read(i);
            changed=changed || sampled[i].owner!=cast[i].owner || sampled[i].female!=cast[i].female;
        }
        if (!changed) return;
        ++revision;
        for (size_t i=0;i<count;++i) {
            auto& entry=sampled[i];
            if (const auto* prior=lookup(entry.owner); prior && prior->female==entry.female)
                entry=*prior;
        }
        cast.resize(count);
        for (size_t i=0;i<count;++i) cast[i]=std::move(sampled[i]);
    }
    VoiceRequest request(VoiceOwner who,bool female,float level) const {
        const auto* item=lookup(who);
        if (!item || item->female!=female) return {{},female,0,-1,{},false};
        return {who,female,level,item->volume>=0?item->volume*.01f:-1.f,
                item->pack,enabled,strength*.01f};
    }
};
} // namespace ae::game
