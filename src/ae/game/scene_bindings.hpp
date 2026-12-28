// Adult Enterprise, 2026-12-27. Scene controls from the Estúdio prototype.
// XInput masks and compatible INI names per OStimGTA 5.7.0 (baf15f5,
// GPL-3.0-only). This module consumes values only. No device or OS calls.
#pragma once
#include <array>
#include <cstdint>
#include <span>
#include <string_view>

namespace ae::game::bindings {

inline constexpr uint16_t Up=1,Down=2,Left=4,Right=8,LS=0x40,RS=0x80,LB=0x100,RB=0x200;
inline constexpr uint16_t A=0x1000,B=0x2000,X=0x4000,Y=0x8000;
inline constexpr uint16_t Dpad=Up|Down|Left|Right,Faces=A|B|X|Y,Shoulders=LB|RB;

enum Row { End, Speed, Auto, FreeCam, Cinema, Swap, Explore, Hide, Reset, Count };
enum class Action { None, End, Slower, Faster, Auto, FreeCam, Cinema, Swap, Explore, Hide };

namespace detail {
struct Option {
    const char* token;
    const char* pt;
    const char* en;
    uint16_t mask{};
};
inline constexpr Option off{"NONE","Desligado","Off"};
inline constexpr Option holds[]{
    {"HOLD_DPAD_LEFT","← por 1 s","← for 1 s",Left},
    {"HOLD_DPAD_RIGHT","→ por 1 s","→ for 1 s",Right},
    {"HOLD_DPAD_DOWN","↓ por 1 s","↓ for 1 s",Down},off};
inline constexpr Option speeds[]{
    {"TRIGGERS","LT / RT","LT / RT"},{"BUMPERS","LB / RB","LB / RB"},off};
inline constexpr Option chords[]{
    off,{"LB+X","LB + X","LB + X",LB|X},{"LB+Y","LB + Y","LB + Y",LB|Y},
    {"LB+A","LB + A","LB + A",LB|A},{"RB+X","RB + X","RB + X",RB|X},
    {"RB+Y","RB + Y","RB + Y",RB|Y},{"RB+A","RB + A","RB + A",RB|A},
    {"LS+RS","LS + RS","LS + RS",LS|RS}};
inline constexpr Action actions[]{Action::Auto,Action::FreeCam,Action::Cinema,
                                  Action::Swap,Action::Explore,Action::Hide};
static_assert(std::size(actions)==Reset-Auto);
constexpr std::span<const Option> options(int row) {
    if (row==End) return holds;
    if (row==Speed) return speeds;
    if (row>=Auto && row<Reset) return chords;
    return {};
}
constexpr bool matches(std::string_view raw,std::string_view token) {
    size_t i=0;
    for (char c:raw) {
        if (c==' ' || c=='\t') continue;
        if (c>='a' && c<='z') c=char(c-'a'+'A');
        if (i>=token.size() || token[i++]!=c) return false;
    }
    return i==token.size();
}
} // namespace detail

class Settings {
    // Option zero is the original binding for every row. Only End and
    // Speed have nonempty defaults. No translated label enters the INI.
    std::array<uint8_t,Reset> selected_{};
    constexpr bool free(int row,int option) const {
        if (row<Auto || !option) return true;
        for (int i=Auto;i<Reset;++i)
            if (row!=i && selected_[i]==option) return false;
        return true;
    }
public:
    constexpr bool operator==(const Settings&) const=default;
    constexpr bool valid() const {
        for (int row=0;row<Reset;++row)
            if (selected_[row]>=detail::options(row).size() || !free(row,selected_[row])) return false;
        return true;
    }
    static constexpr const char* label(int row,bool pt) {
        constexpr const char* names[][2]{
            {"Encerrar cena","End scene"},{"Velocidade","Speed"},{"Modo automático","Auto mode"},
            {"Câmera livre","Free camera"},{"Câmera de cinema","Cinematic camera"},
            {"Trocar papéis","Swap roles"},{"Explorar cenas","Browse scenes"},
            {"Ocultar painel","Hide panel"},{"Restaurar botões","Reset buttons"}};
        return row>=0 && row<Count ? names[row][pt?0:1] : "";
    }
    constexpr const char* value(int row,bool pt) const {
        if (row<0 || row>=Reset) return "";
        const auto& item=detail::options(row)[selected_[row]];
        return pt ? item.pt : item.en;
    }
    static constexpr const char* key(int row) {
        constexpr const char* keys[]{"GAMEPADENDSCENEBIND","GAMEPADBINDSPEED","GAMEPADBINDAUTOMODE",
            "GAMEPADBINDFREECAM","GAMEPADBINDCINECAM","GAMEPADBINDSWAPROLES",
            "GAMEPADBINDSEARCHMENU","GAMEPADBINDTOGGLEHUD"};
        return row>=0 && row<Reset ? keys[row] : "";
    }
    constexpr const char* token(int row) const {
        return row>=0 && row<Reset ? detail::options(row)[selected_[row]].token : "";
    }
    constexpr bool setToken(int row,std::string_view raw) {
        const auto choices=detail::options(row);
        if (detail::matches(raw,"OFF") || detail::matches(raw,"DISABLED")) raw="NONE";
        if (detail::matches(raw,"L3+R3")) raw="LS+RS";
        if (detail::matches(raw,"LT/RT")) raw="TRIGGERS";
        if (detail::matches(raw,"LB/RB")) raw="BUMPERS";
        for (int i=0;i<int(choices.size());++i) {
            if (!detail::matches(raw,choices[i].token)) continue;
            if (!free(row,i)) return false;
            selected_[row]=uint8_t(i);
            return true;
        }
        return false;
    }
    constexpr bool disable(int row) { return setToken(row,"NONE"); }
    constexpr void reset() { selected_={}; }
    constexpr bool adjust(int row,int direction) {
        if (direction!=-1 && direction!=1) return false;
        if (row==Reset) { reset(); return true; }
        const int n=int(detail::options(row).size());
        if (!n) return false;
        int i=selected_[row];
        for (int step=1;step<n;++step) {
            i=(i+n+direction)%n;
            if (free(row,i)) { selected_[row]=uint8_t(i); return true; }
        }
        return false;
    }
    constexpr uint16_t endButton() const { return detail::holds[selected_[End]].mask; }
    constexpr bool triggers() const { return selected_[Speed]==0; }
    constexpr bool bumpers() const { return selected_[Speed]==1; }
    constexpr Action chord(uint16_t mask) const {
        if (mask) for (int i=Auto;i<Reset;++i)
            if (detail::chords[selected_[i]].mask==mask) return detail::actions[i-Auto];
        return Action::None;
    }
    constexpr bool prefix(uint16_t button) const {
        for (int i=Auto;i<Reset;++i)
            if (detail::chords[selected_[i]].mask&button) return true;
        return false;
    }
};

struct Owner {
    uint64_t serial{},ticket{};
    int panel{},section{},tab{};
    uint64_t revision{}; // increment on edit, even when restored to the same settings
    uint64_t generation{};
    bool operator==(const Owner&) const=default;
};
struct Frame {
    uint16_t buttons{};
    uint8_t leftTrigger{},rightTrigger{};
    uint32_t time{}; // unscaled game milliseconds, wraps naturally
    bool connected{},focused{},allowed{};
    uint16_t reserved{}; // navigation, favorite, photo, selection or tab buttons in this context
    bool reserveTriggers{};
};

class Resolver {
    enum class State { Blocked, Ready, Hold, Prefix };
    State state_{};
    Owner owner_{};
    Settings settings_{};
    uint16_t reserved_{},held_{},tap_{};
    bool reserveTriggers_{};
    uint32_t started_{},last_{};
    static constexpr Action rate(bool up) { return up ? Action::Faster : Action::Slower; }
public:
    void interrupt() { *this={}; }
    uint16_t holding() const { return state_==State::Hold ? held_ : 0; }
    uint16_t tap() const { return tap_; }

    Action sample(Owner owner,const Settings& settings,Frame frame) {
        constexpr Action none=Action::None;
        tap_=0;
        if (!owner.serial || !frame.connected || !frame.focused || !frame.allowed || !settings.valid()) {
            interrupt();
            return none;
        }
        if (owner!=owner_ || settings!=settings_ || frame.reserved!=reserved_ ||
            frame.reserveTriggers!=reserveTriggers_) {
            state_=State::Blocked;
            owner_=owner;
            settings_=settings;
            reserved_=frame.reserved;
            reserveTriggers_=frame.reserveTriggers;
        }
        const auto buttons=frame.buttons;
        const bool lt=frame.leftTrigger>30,rt=frame.rightTrigger>30; // VISE 1.1.0 edges
        const bool neutral=!buttons && !lt && !rt;
        const bool stale=uint32_t(frame.time-last_)>250;
        last_=frame.time;
        const auto prior=state_;
        // A fired or ambiguous input cannot produce another command until
        // every button and trigger is physically released.
        state_=neutral ? State::Ready : State::Blocked;
        if (prior==State::Blocked || (buttons&reserved_) ||
            ((lt || rt) && (reserveTriggers_ || buttons || (lt && rt)))) return none;
        if (prior==State::Hold) {
            if (stale) return none;
            const auto duration=uint32_t(frame.time-started_);
            if (neutral && duration<1000) tap_=held_;
            if (buttons!=held_) return none;
            if (duration>=1000) return Action::End;
            state_=State::Hold;
            return none;
        }
        if (prior==State::Prefix) {
            if (stale) return none;
            if (neutral && (held_&Shoulders) && settings.bumpers()) return rate(held_==RB);
            if (buttons==held_) state_=State::Prefix;
            else if (buttons&held_) return settings.chord(buttons);
            return none;
        }
        if (neutral) return none;
        if (lt || rt) return settings.triggers() ? rate(rt) : none;
        if (buttons==settings.endButton()) {
            started_=frame.time;
            held_=buttons;
            state_=State::Hold;
            return none;
        }
        // If LB/RB is also a chord prefix, only a clean release of the
        // solitary shoulder can adjust speed. A face button never arms a chord.
        const bool shoulder=buttons==LB || buttons==RB;
        if ((shoulder || buttons==LS || buttons==RS) && settings.prefix(buttons)) {
            state_=State::Prefix;
            held_=buttons;
            return none;
        }
        if (shoulder && settings.bumpers()) return rate(buttons==RB);
        return settings.chord(buttons);
    }
};
} // namespace ae::game::bindings
