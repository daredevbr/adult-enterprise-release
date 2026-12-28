// Adult Enterprise. Left-stick menu input is independent of the physical
// D-pad. The latter, triggers and buttons already arrive as keyboard events.
#pragma once

#include <algorithm>
#include <cstdint>
#include <string>

namespace ae::game::navigation {

enum Row { Stick, Threshold, Flip, Reset, Count };

struct Settings {
    bool stick{true};
    int threshold{55};
    bool flip{};

    constexpr bool visible(int row) const {
        return row==Stick || row==Reset || (stick && (row==Threshold || row==Flip));
    }
    static constexpr bool toggle(int row) { return row==Stick || row==Flip; }
    static constexpr const char* label(int row,bool pt) {
        switch (row) {
        case Stick: return pt?"Navegar com o analógico esquerdo":"Navigate with the left stick";
        case Threshold: return pt?"Inclinação mínima":"Minimum tilt";
        case Flip: return pt?"Inverter eixo vertical":"Invert vertical axis";
        case Reset: return pt?"Restaurar controle":"Reset controller";
        default: return "";
        }
    }
    std::string value(int row,bool pt) const {
        if (row==Threshold) return std::to_string(threshold)+"%";
        if (!toggle(row)) return {};
        return (row==Stick?stick:flip) ? (pt?"Sim":"On") : (pt?"Não":"Off");
    }
    bool adjust(int row,int dir) {
        if (!visible(row) || (dir!=1 && dir!=-1)) return false;
        switch (row) {
        case Stick: stick=!stick; break;
        case Flip: flip=!flip; break;
        case Threshold: {
            const int next=std::clamp(threshold+5*dir,30,90);
            if (next==threshold) return false;
            threshold=next;
            break;
        }
        case Reset: *this={}; break;
        default: return false;
        }
        return true;
    }
    bool operator==(const Settings&) const=default;
};

enum class Direction { None, Up, Down, Left, Right };

struct Owner {
    uint64_t serial{}, ticket{};
    int panel{}, section{}, tab{};
    bool operator==(const Owner&) const=default;
};

struct Sample {
    int x{},y{};
    uint16_t buttons{};
    uint8_t leftTrigger{},rightTrigger{};
    bool connected{};
    bool usable() const {
        // VISE 1.1.0 poll_pad_keys uses the same threshold for trigger edges.
        return connected && !buttons && leftTrigger<=30 && rightTrigger<=30 &&
               x>=-32768 && x<=32767 && y>=-32768 && y<=32767;
    }
};

class StickInput {
    Owner owner_{};
    Settings settings_{};
    uint64_t start_{},last_{},next_{};
    Direction held_{};
    bool ready_{};
public:
    void interrupt() { *this={}; }

    Direction sample(Owner owner,const Settings& settings,Sample pad,uint64_t now) {
        using D=Direction;
        if (!owner.serial || !settings.stick || !pad.usable() ||
            settings.threshold<30 || settings.threshold>90) {
            interrupt();
            return D::None;
        }
        if (owner_!=owner || settings_!=settings || now<last_ || now-last_>500) {
            interrupt();
            owner_=owner;
            settings_=settings;
        }
        last_=now;
        // VhPad is signed, right and *up* positive. Promote before negating
        // -32768. The prototype breaks a diagonal tie in favor of vertical.
        const int x=pad.x<0?-pad.x:pad.x;
        const int y=pad.y<0?-pad.y:pad.y;
        const int magnitude=std::max(x,y)*100;
        if (magnitude<=20*32767) {
            ready_=true;
            held_=D::None;
            return D::None;
        }
        if (magnitude<settings.threshold*32767) {
            // Returning part way cannot rearm or restart an old repeat.
            held_=D::None;
            return D::None;
        }
        const D direction=x>y ? (pad.x<0?D::Left:D::Right) :
                         ((pad.y>0)!=settings.flip?D::Up:D::Down);
        if (ready_) {
            held_=direction;
            ready_=false;
            start_=now;
            next_=now+250;
            return direction;
        }
        if (direction!=held_) held_=D::None;
        // Horizontal edges can change a setting. Never repeat them, select,
        // open or go back. Vertical repeat follows the AE keyboard cadence.
        if ((held_!=D::Up && held_!=D::Down) || now<next_) return D::None;
        const auto elapsed=now-start_;
        next_=now+(elapsed<550?95:elapsed<1400?55:28);
        return held_;
    }
};

} // namespace ae::game::navigation
