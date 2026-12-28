#pragma once
#include <algorithm>
#include <array>
#include <cmath>
#include <cstdint>

namespace ae::game::studio {
// Preview belongs to the current clip. Never advance markers or a playlist by
// the scrub distance. The same QPC sample drives both actors and their fades.
struct PoseClock {
    double since{};
    int frames{};
    bool paused{};

    bool set(bool hold,int offset,double now,double& anchor,double& fade) {
        if (!hold) offset=0;
        if (paused==hold && frames==offset) return false;
        if (hold && !paused) since=now;
        if (!hold && paused) {
            const double elapsed=std::max(0.,now-since);
            anchor+=elapsed;
            fade+=elapsed;
        }
        frames=offset;
        paused=hold;
        return true;
    }
    double at(double now) const { return paused ? since : now; }
    float preview() const { return frames/20.f; }
};

enum Row { Pause, Frame, Camera, Subject, Fov, Roll, Palette, Power, Direction, Height, Hide, Back, Count };
enum class Lens { Normal, Orbit, Free, Director, FirstPerson };
enum Tools {
    Mode=Count+1, OrbitSwitch, Cut, Handheld, Avoid, Closeup, PointOfView, Distance, Angle,
    Focus, FocusActor, FocusDepth, FocusPower, DirectorFocus, RollStep, Level,
    LightMode, LightColor, LightPower, LightRange, Rim, Fill, ExtraLight, LightAnchor,
    ResetLights, Defaults, FrameOrigin, Expression, ClearExpression, Unpause, Freeze
};
struct Lamp {
    bool enabled{};
    int color{},origin{},power{160},range{50};
};
inline int wrap(int index,int delta,int count) { return (index+delta+count)%count; }
inline constexpr const char* expressions[]={
    "", "neutral", "pleasure", "penetrated", "climax", "gasp", "afterglow", "kiss", "openmouth", "shy", "smile"
};
struct Lights {
    std::array<Lamp,4> lamps{{{true,0,0,135,45},{},{},{}}};
    int mode{1}, rim{75};
    bool fill{true};
    bool adjust(int row,int dir,int channel,int actors) {
        if (channel<0 || channel>3) return false;
        auto& lamp=lamps[channel];
        if (row==ResetLights) { *this=Lights{}; return true; }
        if (!channel && row==LightMode) { mode=wrap(mode,dir,3); return true; }
        if (channel && row==ExtraLight) { lamp.enabled=!lamp.enabled; return true; }
        if (channel ? !lamp.enabled : !mode) return false;
        if (row==LightColor) lamp.color=wrap(lamp.color,dir,5);
        else if (row==LightPower) lamp.power=std::clamp(lamp.power+dir*10,20,400);
        else if (row==LightRange) lamp.range=std::clamp(lamp.range+dir*5,15,120);
        else if (row==LightAnchor && channel) lamp.origin=wrap(lamp.origin,dir,actors+2);
        else if (row==Rim && !channel) rim=std::clamp(rim+5*dir,0,200);
        else if (row==Fill && !channel) fill=!fill;
        else return false;
        return true;
    }
};
struct Color { int r,g,b; };
struct Colors { Color key,fill,rim; };
inline constexpr Colors palettes[]={
    {{250,238,221},{191,218,255},{255,251,237}},
    {{255,166,92},{151,184,255},{255,204,135}},
    {{231,89,179},{75,204,255},{160,109,255}},
    {{159,195,255},{140,146,213},{206,231,255}},
    {{255,176,94},{231,139,80},{255,209,116}},
};

struct State {
    uint64_t serial{};
    bool paused{}, lighting{};
    int frames{}, subject{}, palette{}, power{100}, direction{}, height{};
    Lens lens{};
    float fov{55}, roll{};
    bool hasDepth{},hasRay{},dof{},directorFocus{},avoid{true},closeup{true};
    int cut{9},handheld{70},pov{},distance{},angle{},focus{},depth{160},strength{65},step{3};
    std::array<int,16> manual{};
    Lights rig{};
    int expression(int actor) const {
        return serial && size_t(actor)<manual.size()?manual[actor]:0;
    }
    bool directs() const { return lens==Lens::Director || lens==Lens::FirstPerson; }
    int mode() const {
        return lens==Lens::Normal?0:lens==Lens::Director?2:lens==Lens::FirstPerson?3:1;
    }
    void reset() {
        const auto id=serial;
        const auto faces=manual;
        const bool lit=lighting,blur=hasDepth,ray=hasRay,hold=paused;
        const int offset=frames;
        *this=State{};
        serial=id; manual=faces; lighting=lit; hasDepth=blur; hasRay=ray; paused=hold; frames=offset;
    }

    void resume() { paused=false; frames=0; }
    bool adjust(uint64_t source,int row,int dir,int actors,int index=0) {
        if (actors<1 || actors>16) return false;
        if (!serial || source!=serial || (dir!=1 && dir!=-1)) return false;
        switch (row) {
        case Freeze: if (paused) return false; paused=true; break;
        case Unpause: if (!paused) return false; resume(); break;
        case FrameOrigin: if (!paused) return false; frames=0; break;
        case Expression:
            if (index<0 || index>=actors) return false;
            manual[index]=wrap(manual[index],dir,11);
            break;
        case ClearExpression: manual={}; break;
        case Mode: {
            const int m=wrap(mode(),dir,4);
            lens=m==0?Lens::Normal:m==1?Lens::Free:m==2?Lens::Director:Lens::FirstPerson;
            subject=0;
            break;
        }
        case OrbitSwitch:
            if (mode()!=1) return false;
            lens=lens==Lens::Orbit?Lens::Free:Lens::Orbit;
            break;
        case Cut: case Handheld: case Avoid: case Closeup:
            if (lens!=Lens::Director) return false;
            if (row==Cut) cut=std::clamp(cut+dir,3,30);
            if (row==Handheld) handheld=std::clamp(handheld+dir*10,0,150);
            if (row==Avoid) { if (!hasRay) return false; avoid=!avoid; }
            if (row==Closeup) closeup=!closeup;
            break;
        case PointOfView:
            if (lens!=Lens::FirstPerson) return false;
            pov=wrap(pov,dir,actors);
            break;
        case Distance: case Angle:
            if (lens==Lens::FirstPerson) return false;
            if (lens==Lens::Normal || lens==Lens::Free) lens=Lens::Orbit;
            if (row==Distance) distance=wrap(distance,dir,3);
            else angle=wrap(angle,dir,3);
            break;
        case Focus: case FocusActor: case FocusDepth: case FocusPower: case DirectorFocus:
            if (!hasDepth || (row!=Focus && !dof)) return false;
            if (row==Focus) {
                dof=!dof;
                if (dof && lens==Lens::Normal) lens=Lens::Orbit;
            }
            if (row==FocusActor) focus=wrap(focus,dir,actors+2);
            if (row==FocusDepth) {
                if (focus!=actors+1) return false;
                depth=std::clamp(depth+dir*5,15,3500);
            }
            if (row==FocusPower) strength=std::clamp(strength+dir*5,0,100);
            if (row==DirectorFocus) directorFocus=!directorFocus;
            break;
        case RollStep: step=std::clamp(step+dir,1,15); break;
        case Level: roll=0; break;
        case Defaults: reset(); break;
        case LightMode: case LightColor: case LightPower: case LightRange: case Rim: case Fill:
        case ExtraLight: case LightAnchor: case ResetLights:
            return lighting && rig.adjust(row,dir,index,actors);
        case Pause: if (paused) resume(); else paused=true; break;
        case Frame:
            if (!paused) return false;
            frames=std::clamp(frames+dir,-40,40);
            break;
        case Camera: lens=Lens((int(lens)+dir+3)%3); roll=0; subject=0; break;
        case Subject:
            if (lens!=Lens::Orbit || actors<1 || actors>16) return false;
            subject=(subject+dir+actors+1)%(actors+1);
            break;
        case Fov:
            if (lens==Lens::Normal) return false;
            fov=std::clamp(fov+dir*5.f,20.f,100.f);
            break;
        case Roll:
            if (lens==Lens::Normal) return false;
            roll=std::clamp(roll+dir*step,-45.f,45.f);
            break;
        case Palette:
            if (!lighting) return false;
            palette=wrap(palette,dir,6);
            break;
        case Power: case Direction: case Height:
            if (!lighting || !palette) return false;
            if (row==Power) power=std::clamp(power+dir*10,0,200);
            if (row==Direction) direction=(direction+dir*15+360)%360;
            if (row==Height) height=std::clamp(height+dir,-5,10);
            break;
        default: return false;
        }
        return true;
    }
    bool lit() const { return serial && lighting && palette>=1 && palette<=5 && power>0; }

    // One transient light rig per scene. Positions are supplied by the owner.
    template<class Vec,class Draw,class Locate>
    void illuminate(Vec center,Vec eye,bool dim,Draw draw,Locate locate) const {
        if (!serial || !lighting || !std::isfinite(center.x+center.y+center.z+eye.x+eye.y+eye.z)) return;
        const auto& main=rig.lamps[0];
        if (rig.mode==2 || (rig.mode==1 && dim)) {
            const auto& color=palettes[main.color];
            float azimuth=std::atan2(eye.y-center.y,eye.x-center.x);
            auto lamp=[&](float turn,float z,Color c,float amount) {
                if (!(amount>0)) return;
                auto point=center;
                point.x+=1.65f*std::cos(azimuth+turn);
                point.y+=1.65f*std::sin(azimuth+turn);
                point.z+=z;
                draw(point,c,main.range*.1f,amount);
            };
            lamp(-.65f,1.8f,color.key,main.power*.01f);
            if (rig.fill) lamp(1.f,1.1f,color.fill,main.power*.004f);
            lamp(2.9f,2.f,color.rim,main.power*rig.rim*.0001f);
        }
        for (size_t i=1;i<rig.lamps.size();++i) {
            const auto& lamp=rig.lamps[i];
            if (!lamp.enabled) continue;
            auto p=lamp.origin?center:eye;
            if (lamp.origin==1) p.z+=1.2f;
            if (lamp.origin>=2 && !locate(lamp.origin-2,p)) continue;
            if (std::isfinite(p.x+p.y+p.z))
                draw(p,palettes[lamp.color].key,lamp.range*.1f,lamp.power*.01f);
        }
    }

    // Camera-relative three-point fill. These are transient draw calls, so no
    // light, timecycle or world setting survives loss of scene ownership.
    template<class Vec,class Draw> void render(Vec anchor,Vec eye,Draw draw) const {
        if (!lit() || !std::isfinite(anchor.x+anchor.y+anchor.z+eye.x+eye.y+eye.z)) return;
        const float dx=eye.x-anchor.x,dy=eye.y-anchor.y;
        if (dx*dx+dy*dy<.0001f) return;
        const float azimuth=std::atan2(dy,dx)+float(direction)*.01745329252f;
        const auto& colors=palettes[palette-1];
        auto light=[&](float angle,float z,Color c,float strength) {
            Vec p=anchor;
            p.x+=1.65f*std::cos(azimuth+angle);
            p.y+=1.65f*std::sin(azimuth+angle);
            p.z+=z+height*.1f;
            draw(p,c,5.f,strength*power*.01f);
        };
        light(-.65f,1.8f,colors.key,1.35f);
        light(1.f,1.1f,colors.fill,.55f);
        light(2.9f,2.f,colors.rim,.95f);
    }
};
} // namespace ae::game::studio
