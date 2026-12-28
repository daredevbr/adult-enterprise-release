#pragma once
#include <ae/runtime.h>
#include <cstdint>

namespace ae::runtime {
struct Input {
    static constexpr uint32_t A=0x1000,X=0x4000,B=0x2000,Left=0x4,Right=0x8,Down=0x2;
    static constexpr uint32_t direction(uint32_t mask) noexcept {
        return mask==Left || mask==Right || mask==Down ? mask : 0;
    }
    bool focus{},pad{},main{},keyDown{},trigger{};
    uint32_t buttons{},time{},choice{};
    uint32_t endButton{Left};
    uint64_t ticket{},generation{};
    uint32_t panel{};
};

// Only the controls observed on the final confirmed frame are ours. Do not
// capture an unrelated key pressed while a menu is waiting for the release.
struct Release {
    static constexpr uint32_t mask=Input::A|Input::X|Input::B;
    uint32_t buttons{};
    bool key{},started{};
    uint64_t since{};
    void remember(const Input& f) {
        buttons=f.buttons&(mask|Input::direction(f.endButton));
        key=f.keyDown;
        started=false;
    }
    bool ready(const Input& f,uint64_t now) {
        if (!f.focus) { *this={}; return true; }
        if (!started) { since=now; started=true; }
        buttons&=f.buttons;
        key&=f.keyDown;
        return (!buttons && !key) || now-since>=1000;
    }
};

struct Controls {
    enum Action { None, Stop, Next, Cancel };
    bool neutral{}, armed{}, holding{}, keyboard{}, lastPad{};
    uint32_t started{},last{};
    uint32_t lastEnd{Input::Left};
    uint64_t ticket{},generation{};
    uint32_t panel{};
    void clear() noexcept { *this={}; }

    bool sameExtra(const Input& f) const noexcept {
        return lastPad==f.pad && lastEnd==Input::direction(f.endButton) &&
               ticket==f.ticket && generation==f.generation && panel==f.panel;
    }

    Action sample(uint32_t kind,Input f) noexcept {
        if (!f.focus || !f.main) { clear(); return None; }
        if (f.pad!=lastPad || (kind==AE_EXTRA && !sameExtra(f))) {
            clear();
            lastPad=f.pad;
            lastEnd=Input::direction(f.endButton);
            ticket=f.ticket;
            generation=f.generation;
            panel=f.panel;
        }
        if (kind==AE_EXTRA) {
            if (!f.keyDown) keyboard=true;
            if (keyboard && f.keyDown) { clear(); return Stop; }
            const bool clean=!f.buttons && !f.trigger;
            if (!lastEnd || !f.pad || f.trigger || f.buttons!=lastEnd) {
                armed=f.pad && clean;
                holding=false;
                return None;
            }
            if (!armed) return None;
            if (!holding) { holding=true; started=last=f.time; return None; }
            // The non-scaled timer is a uint32. Subtraction also handles wrap.
            if (f.time-last>250) { armed=holding=false; return None; }
            last=f.time;
            if (f.time-started<1000) return None;
            clear();
            return Stop;
        }
        const auto held=f.buttons&(Input::A|Input::X|Input::B|Input::Left);
        const bool accept=neutral;
        neutral=!held && !f.choice && !f.trigger;
        if (!accept || f.trigger || (f.buttons && f.buttons!=Input::A && f.buttons!=Input::X))
            return None;
        if (f.buttons==Input::A || (f.choice==1 && !held))
            return kind==AE_HUG || kind==AE_KISS ? Cancel : Stop;
        if ((f.buttons==Input::X || (f.choice==2 && !held)) && kind>=AE_POLE) return Next;
        return None;
    }
};

struct PromptLabels {
    const char* first;
    const char* second;
};
inline PromptLabels labels(uint32_t kind,bool pt,uint32_t minimum,uint64_t ms) {
    const bool social=kind==AE_HUG || kind==AE_KISS;
    const bool cancel=social || (kind==AE_SEATED && ms<minimum);
    return {cancel ? (pt?"Cancelar":"Cancel") : (pt?"Encerrar":"Stop"),
            social ? nullptr : pt?"Próximo passo":"Next move"};
}
}
