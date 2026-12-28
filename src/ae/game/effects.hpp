// Adult Enterprise. Visit-local studio controls. Only this copy goes to the UI.
#pragma once

#include <algorithm>
#include <cmath>
#include <cstdint>
#include <string>

namespace ae::game::effects {

enum Row {
    Hands, Head, Feet, Breathing, Physics, PhysicsPower, Anatomy, AnatomyPower, Rhythm,
    Sweat, SweatPower, Blush, BlushPower, Clean, Fluids, FluidPower, Marks, Drying, AfterScene,
    Climax, Recovery, Afterglow, PeakFace, Edging, Slow, Inflation, InflationPower, Duration,
    Audio, Volume, Voice, Sfx, Foley, Expressive, Expressiveness, Gaze, Reset, Count
};

struct Settings {
    bool hands{true}, head{true}, feet{true}, breathing{true}, physics{true}, anatomy{};
    bool autoSpeedControl{true};
    bool sweat{true}, blush{true}, clean{true}, fluids{}, marks{}, afterScene{};
    bool afterglow{true}, peakFace{}, edging{}, slow{}, inflation{};
    bool audio{true}, foley{true}, expressive{true}, gaze{true};
    float physicsPower{1}, anatomyPower{1}, sweatPower{1}, blushPower{1}, fluidPower{1};
    float inflationPower{1}, climax{5}, recovery{15}, drying{180}, duration{120};
    float volume{75}, voice{100}, sfx{100}, expressiveness{100};

    template<class Config> static Settings from(const Config& cfg) {
        Settings f;
        f.hands=cfg.enableContactIK;
        f.head=cfg.enableHeadIK;
        f.feet=cfg.enableLegIK;
        f.physics=cfg.enableBodyPhysics;
        f.physicsPower=cfg.bodyPhysicsStrength;
        f.autoSpeedControl=cfg.autoSpeedControl;
        f.clean=cfg.noDirt;
        f.climax=cfg.climaxDurationSec;
        f.recovery=cfg.postOrgasmExcitement;
        f.audio=cfg.enableAudio;
        f.volume=cfg.audioVolume*100.f;
        f.voice=cfg.moanVolume*100.f;
        f.sfx=cfg.sfxVolume*100.f;
        f.foley=cfg.enableStrokeFoley;
        f.expressive=cfg.enableFacial;
        f.expressiveness=cfg.facialIntensity*100.f;
        return f;
    }
};

struct Descriptor {
    const char *pt, *en;
    bool Settings::* flag{};
    float Settings::* amount{};
    float lo{}, hi{}, step{};
    const char* unit{};
};

inline constexpr Descriptor rows[]={
    {"Mãos","Hands",&Settings::hands},
    {"Cabeça","Head",&Settings::head},
    {"Pés","Feet",&Settings::feet},
    {"Respiração","Breathing",&Settings::breathing},
    {"Física corporal","Body physics",&Settings::physics},
    {"Força da física","Physics strength",nullptr,&Settings::physicsPower,0,2,.1f,"×"},
    {"Movimento íntimo","Intimate motion",&Settings::anatomy},
    {"Força do movimento","Motion strength",nullptr,&Settings::anatomyPower,0,2,.1f,"×"},
    {"Ritmo automático","Automatic rhythm",&Settings::autoSpeedControl},
    {"Suor","Sweat",&Settings::sweat},
    {"Intensidade do suor","Sweat intensity",nullptr,&Settings::sweatPower,0,2,.1f,"×"},
    {"Rubor","Blush",&Settings::blush},
    {"Intensidade do rubor","Blush intensity",nullptr,&Settings::blushPower,0,2,.1f,"×"},
    {"Remover sujeira ambiental","Remove environmental dirt",&Settings::clean},
    {"Fluidos · brilho","Fluid sheen",&Settings::fluids},
    {"Intensidade dos fluidos","Fluid intensity",nullptr,&Settings::fluidPower,0,2,.1f,"×"},
    {"Brilho residual","Lingering sheen",&Settings::marks},
    {"Até secar","Drying time",nullptr,&Settings::drying,30,600,15," s"},
    {"Manter após a cena","Keep after the scene",&Settings::afterScene},
    {"Duração do orgasmo","Climax duration",nullptr,&Settings::climax,1,20,.5f," s"},
    {"Excitação depois","Arousal afterward",nullptr,&Settings::recovery,0,80,5,"%"},
    {"Recuperação","Afterglow",&Settings::afterglow},
    {"Expressão de pico","Climax expression",&Settings::peakFace},
    {"Adiar o clímax","Delay climax",&Settings::edging},
    {"Câmera lenta no clímax","Slow motion at climax",&Settings::slow},
    {"Expansão abdominal","Belly expansion",&Settings::inflation},
    {"Intensidade da expansão","Expansion strength",nullptr,&Settings::inflationPower,0,2,.1f,"×"},
    {"Duração da expansão","Expansion duration",nullptr,&Settings::duration,20,600,15," s"},
    {"Áudio da cena","Scene audio",&Settings::audio},
    {"Geral","Master",nullptr,&Settings::volume,0,100,5,"%"},
    {"Vozes","Voices",nullptr,&Settings::voice,0,100,5,"%"},
    {"Efeitos sonoros","Sound effects",nullptr,&Settings::sfx,0,100,5,"%"},
    {"Sons de movimento","Movement sounds",&Settings::foley},
    {"Expressões automáticas","Automatic expressions",&Settings::expressive},
    {"Intensidade facial","Facial intensity",nullptr,&Settings::expressiveness,20,150,10,"%"},
    {"Contato visual automático","Automatic eye contact",&Settings::gaze},
    {"Restaurar efeitos","Reset effects"}
};
static_assert(sizeof(rows)/sizeof(rows[0])==Count);

// These flags describe adapters actually present on this host and cast.
struct Support {
    bool sweat{}, blush{}, clean{}, fluids{}, inflation{}, anatomy{}, audio{};
};

struct State {
    uint64_t serial{};
    Settings fx{}, baseline{};
    Support support{};
    bool extra{};

    void begin(uint64_t id,const Settings& initial,Support available={},bool isExtra=false) {
        *this={};
        if (!id) return;
        serial=id;
        fx=baseline=initial;
        support=available;
        extra=isExtra;
    }
    template<class Config> void begin(uint64_t id,const Config& cfg,Support available={},bool isExtra=false) {
        begin(id,Settings::from(cfg),available,isExtra);
    }
    void end() { *this={}; }
    static constexpr int page(int row) {
        return row<0 || row>=Reset ? -1 : row<Sweat ? 0 : row<Climax ? 1 : row<Audio ? 2 : 3;
    }
    static constexpr bool toggle(int row) {
        return row>=0 && row<Count && rows[row].flag;
    }
    static constexpr const char* label(int row,bool pt) {
        return row<0 || row>=Count ? "" : pt ? rows[row].pt : rows[row].en;
    }
    bool visible(int row) const {
        if (!serial || row<0 || row>=Count) return false;
        switch (row) {
        case PhysicsPower: case Breathing: return fx.physics;
        case Anatomy: case AnatomyPower:
            return support.anatomy && (row==Anatomy || fx.anatomy);
        case Sweat: case SweatPower: return support.sweat && (row==Sweat || fx.sweat);
        case Blush: case BlushPower: return support.blush && (row==Blush || fx.blush);
        case Clean: return !extra && support.clean;
        case Fluids: return support.fluids;
        case Marks: case FluidPower: return support.fluids && fx.fluids;
        case Drying: return support.fluids && fx.fluids && fx.marks;
        case AfterScene: return !extra && support.sweat && support.fluids && fx.fluids && fx.marks;
        case Climax: case Recovery: case Edging: case Slow: return !extra;
        case Inflation: case InflationPower: case Duration:
            return support.inflation && fx.physics && (row==Inflation || fx.inflation);
        case Audio: return support.audio;
        case Volume: case Voice: case Sfx: case Foley: return support.audio && fx.audio;
        case PeakFace: case Expressiveness: case Gaze: return fx.expressive;
        default: return true;
        }
    }
    std::string value(int row,bool pt) const {
        if (row<0 || row>=Reset) return {};
        const auto& d=rows[row];
        if (d.flag) return fx.*d.flag ? (pt?"Sim":"On") : (pt?"Não":"Off");
        const float raw=fx.*d.amount;
        if (!std::isfinite(raw)) return {};
        const int tenths=int(std::lround(std::clamp(raw,d.lo,d.hi)*10.f));
        auto result=std::to_string(tenths/10);
        if (tenths%10 || d.step<1.f) {
            result+=pt?',':'.';
            result+=char('0'+tenths%10);
        }
        return result+d.unit;
    }
    bool adjust(uint64_t source,int row,int direction) {
        if (source!=serial || !visible(row) || (direction!=1 && direction!=-1)) return false;
        if (row==Reset) {
            fx=baseline;
        } else if (const auto& d=rows[row]; d.flag) {
            fx.*d.flag=!(fx.*d.flag);
        } else {
            auto& v=fx.*d.amount;
            if (!std::isfinite(v)) return false;
            const float next=std::clamp(std::round((v+direction*d.step)*10.f)*.1f,d.lo,d.hi);
            if (next==v) return false;
            v=next;
        }
        return true;
    }
};

// Copied together with each actor's facial state. No script-side reads on the
// pose worker and no change to the clip or the game's time scale.
struct Pose {
    bool active{}, breathing{true}, anatomy{};
    float anatomyPower{1}, expansion{};

    float outward(bool lower) const {
        // Only the two existing stomach helpers use local +Y as outward.
        if (!active || !std::isfinite(expansion)) return 0.f;
        return (lower?.017f:.024f)*std::clamp(expansion,0.f,2.f);
    }
};

// The script owns these envelopes. A pause or a disabled channel never
// accrues time that could be credited retroactively when it resumes.
struct Motion {
    float film{-1}, fullness{-1};

    void start(const Settings& f,bool canExpand) {
        if (f.fluids) film=0;
        if (canExpand && f.inflation && f.physics) fullness=0;
    }
    void advance(const Settings& f,float dt,bool paused) {
        const float step=paused || !std::isfinite(dt)?0.f:std::clamp(dt,0.f,.25f);
        if (film>=0) {
            film+=step;
            if (!f.fluids || film>=(f.marks?f.drying:4.f)) film=-1;
        }
        if (fullness>=0) {
            fullness+=step;
            if (!f.physics || !f.inflation || fullness>=f.duration) fullness=-1;
        }
    }
    static float ease(float phase) {
        const float t=std::clamp(phase,0.f,1.f);
        return t*t*(3.f-2.f*t);
    }
    Pose pose(const Settings& f) const {
        const float expansion=f.inflation && f.physics && fullness>=0 ?
            f.inflationPower*ease(fullness/.9f)*ease((f.duration-fullness)/5.f) : 0.f;
        return {true,f.breathing,f.anatomy,f.anatomyPower,expansion};
    }
    float surface(const Settings& f,float excitement) const {
        const float effort=std::isfinite(excitement)?std::clamp(excitement*.01f,0.f,1.f):0.f;
        const float sweat=f.sweat ? std::min(100.f,60.f*f.sweatPower*effort) : 0.f;
        const float duration=f.marks?f.drying:4.f;
        const float sheen=f.fluids && film>=0 ?
            std::clamp(.7f*f.fluidPower*ease(film/.35f)*ease(1.f-film/duration),0.f,1.f):0.f;
        return std::round(sweat+(100.f-sweat)*sheen);
    }
};

// A scalar readback is the only reversible channel used here. A subsequent
// change by another owner retires our claim for this actor's entire visit.
struct Skin {
    float base{}, last{};
    bool sampled{}, written{}, lost{};
    static bool valid(float x) { return x>=0.f && x<=100.f; }
    template<class Read,class Write>
    void set(float target,Read read,Write write) {
        if (lost || !valid(target) || (!written && target==0)) return;
        const float actual=read();
        if (!valid(actual) || (sampled && actual!=last)) { lost=true; return; }
        if (!sampled) {
            sampled=true;
            last=base=actual;
        }
        const float next=std::max(base,target);
        if (next==last) return;
        write(next);
        if (read()!=next) { lost=true; return; }
        last=next;
        written=next!=base;
    }
};

// Only transfer an existing, reversible sheen. Keep both handle cells, the
// model and the live entity binding. Neither a slot nor a model identifies
// the same participant after control has returned to the game.
struct Residual {
    struct Actor {
        uint64_t a{}, b{}, model{}, binding{};
        bool operator==(const Actor&) const = default;
        bool valid() const { return (a || b) && model && binding; }
    };
    struct Key {
        uint64_t serial{},generation{};
        Actor player{},subject{};
        bool operator==(const Key&) const = default;
    } key{};
    Skin skin{};
    uint32_t since{};
    float age{},duration{},power{};

    bool active() const { return skin.written && !skin.lost; }

    // Never carry exertion, borrowed sweat, expansion or scene settings.
    // Retain the original drying deadline, even during the attack of a peak.
    bool take(Key who,uint32_t now,const State& s,const Motion& m,const Skin& actual) {
        *this={};
        const auto& f=s.fx;
        if (!who.serial || who.serial!=s.serial || !who.generation || !who.player.valid() ||
            !who.subject.valid() || s.extra || !s.support.sweat || !s.support.fluids ||
            !f.fluids || !f.marks || !f.afterScene || !(f.drying>=30 && f.drying<=600) ||
            !(f.fluidPower>0 && f.fluidPower<=2) || !(m.film>0 && m.film<f.drying) ||
            !actual.sampled || !actual.written || actual.lost || !Skin::valid(actual.last) ||
            !Skin::valid(actual.base) || !(actual.last>actual.base) ||
            !(m.surface(f,0)>actual.base)) return false;
        key=who;
        skin=actual;
        since=now;
        age=m.film;
        duration=f.drying;
        power=f.fluidPower;
        return true;
    }

    template<class Read,class Write>
    void update(Key current,uint32_t now,bool wash,Read read,Write write) {
        if (!active() || current!=key) { *this={}; return; }
        const float elapsed=age+float(now-since)*.001f;
        float target=0;
        if (!wash && elapsed<duration) {
            Settings f{};
            f.fluids=f.marks=true;
            f.drying=duration;
            f.fluidPower=power;
            target=std::min(skin.last,Motion{elapsed}.surface(f,0));
        }
        // Skin rechecks the previous write even when the target is unchanged.
        skin.set(target,read,write);
        if (!active()) *this={};
    }
};

inline float rate(const State& state,bool peak) {
    return state.serial && !state.extra && state.fx.slow && peak ? .5f : 1.f;
}

// Preserve the unwrapped clip phase, not the photo preview's frame offset.
// The photo clock will account for the full hold when it resumes.
template<class Slot>
bool retime(Slot& p,double now,float rate) {
    if (!std::isfinite(now) || !(rate>=.1f && rate<=1.f) || p.visualRate==rate) return false;
    const double at=p.photo.at(now);
    const double elapsed=at-p.anchorQpcSec;
    if (!std::isfinite(elapsed) || elapsed<0 || !(p.speed>0.f) || !(p.visualRate>0.f)) return false;
    const float next=p.anchorClipTime+static_cast<float>(elapsed)*p.speed*p.visualRate;
    if (!std::isfinite(next)) return false;
    p.anchorClipTime=next;
    p.anchorQpcSec=at;
    p.visualRate=rate;
    return true;
}

} // namespace ae::game::effects
