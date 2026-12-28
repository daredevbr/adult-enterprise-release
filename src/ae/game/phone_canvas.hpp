#pragma once
// SPDX-License-Identifier: GPL-3.0-only
// Onlygram artwork and phone geometry adapted from Work Issues 0.4.0.
// Adult Enterprise, 2026-12-23. New layout, multi-client routing and paging.
#include "ae/runtime/onlygram.hpp"
#include <algorithm>
#include <cmath>
#include <utility>

namespace ae::phone {
using namespace ae::og;
using Icon=std::array<uint8_t,AE_OG_ICON_BYTES>;

inline const Icon& icon() {
    static const auto picture=[] {
        Icon pixels{};
        const auto disk=[](float x,float y,float r) { return x*x+y*y<=r*r; };
        for (U32 j=0;j<AE_OG_ICON_SIDE;++j) for (U32 i=0;i<AE_OG_ICON_SIDE;++i) {
            unsigned visible{},ink{};
            for (int sy=0;sy<4;++sy) for (int sx=0;sx<4;++sx) {
                const float x=i+(sx+.5f)*.25f,y=j+(sy+.5f)*.25f;
                const float dx=x-48,dy=y-45;
                if (!disk(std::max(std::abs(dx)-26,0.f),std::max(std::abs(y-48)-26,0.f),22)) continue;
                ++visible;
                const bool balloon=disk(dx,dy*1.135f,32) ||
                    (x>=23 && x<=46 && y>=57 && y<=77-.52f*(x-23) && x>27-(y-60)*.27f);
                const bool key=disk(dx,dy+4,7.4f) || (dy>0 && dy<13 && std::abs(dx)<2.6f+dy*.23f);
                if (balloon && !key) ++ink;
            }
            if (!visible) continue;
            const float t=(i*.35f+j*.65f)/AE_OG_ICON_SIDE;
            const std::array bg{8+36*t,205-121*t,182+43*t};
            auto* p=pixels.data()+4*(j*AE_OG_ICON_SIDE+i);
            for (size_t c=0;c<3;++c) p[c]=uint8_t(bg[c]+(255.f-bg[c])*ink/visible);
            p[3]=uint8_t(255*visible/16);
        }
        return pixels;
    }();
    return picture;
}

inline Page screen(const Router& r) {
    Page p;
    if (r.owner) {
        const auto& content=r.slots[r.owner-1].page;
        if (content.revision) return content;
        p.lang=content.lang;
        if (r.origin==AE_OG_SHORTCUT && r.owner==AE_OG_WI) {
            p.title="QoS";
            p.flags=AE_OG_APP;
        } else p.title=content.name;
        p.subtitle=p.lang==AE_LANG_PT?"Abrindo...":"Opening...";
        return p;
    }
    p.title="Onlygram";
    p.selected=r.cursor;
    for (U32 i=0;i<capacity;++i) {
        const auto& e=r.slots[i];
        if (!e.inInbox()) continue;
        if (!p.lang || r.cursor==i+1) p.lang=e.page.lang;
        p.rows.push_back({i+1,(e.page.flags&AE_OG_UNREAD)?U32(AE_OG_MARKED):0u,e.page.name,e.page.preview});
    }
    const bool pt=p.lang==AE_LANG_PT;
    p.subtitle=pt?"Mensagens":"Messages";
    p.hint=p.selected?(pt?"Abrir":"Open"):(pt?"Voltar":"Back");
    p.rows.push_back({0,AE_OG_BACK_ROW,pt?"Voltar":"Back",{}});
    return p;
}

using Width=float (*)(const char*,float);
struct Paint {
    float x,y,w,h;
    U32 color;
    int align;
    std::string text;
};
struct Canvas {
    static constexpr float height=.882f;
    struct Palette {
        U32 header,ink,muted,paper,mark,accent,action,subtitle,detail,back,track,rule;
    };
    static constexpr U32 white=0xFFFFFFFF;
    static constexpr Palette onlygram{
        0x101F35FF,0x112B41FF,0x51677AFF,0xEDF4F8FF,0x087772FF,0x5AE0C9FF,
        0x155B90FF,0xCBDCEAFF,0xCBDBE8FF,0xDBE6EEFF,0xC0D3DFFF,0xB8CBD9FF};
    static constexpr Palette qos{
        0x552044FF,0x33192FFF,0x705969FF,0xF7F2F5FF,0x933768FF,0xFFCE88FF,
        0x702558FF,0xF6E2EFFF,0xF6E2EFFF,0xECDDE7FF,0xE7DCE3FF,0xD5CCD8FF};
    float width{},screenAspect{};
    Width getWidth{};
    Page view;
    bool pad{},root{};
    unsigned sheet{},sheets{1};
    std::vector<Paint> commands;

    float measure(const std::string& text,float size) const {
        const auto actual=getWidth?getWidth(text.c_str(),size*height):0.f;
        if (actual>0 && std::isfinite(actual)) return actual/width;
        const auto count=std::count_if(text.begin(),text.end(),[](unsigned char c){return (c&192)!=128;});
        return .55f*size*height*float(count)/(width*screenAspect);
    }
    static size_t next(const std::string& s,size_t i) {
        if (i==s.size()) return i;
        do { ++i; } while (i<s.size() && (uint8_t(s[i])&192)==128);
        return i;
    }
    static std::string clean(std::string s) {
        for (auto& c:s) if (c=='\r' || c=='\t') c=' ';
        return s;
    }
    std::vector<std::string> wrap(std::string s,float size,float limit) const {
        std::vector<std::string> result;
        if (s.empty()) return result;
        s=clean(std::move(s));
        std::string line;
        for (size_t i=0;i<s.size();) {
            if (s[i]=='\n') { result.push_back(line); line.clear(); ++i; continue; }
            if (s[i]==' ') { ++i; if (!line.empty()) line+=' '; continue; }
            auto end=s.find_first_of(" \n",i);
            if (end==s.npos) end=s.size();
            auto word=s.substr(i,end-i);
            if (!line.empty() && measure(line+word,size)>limit) {
                result.push_back(line); line.clear();
            }
            while (measure(word,size)>limit) {
                size_t k=next(word,0);
                while (k<word.size() && measure(word.substr(0,next(word,k)),size)<=limit) k=next(word,k);
                result.push_back(word.substr(0,k)); word.erase(0,k);
                if (word.empty()) break;
            }
            line+=word;
            i=end;
        }
        if (!line.empty()) result.push_back(line);
        return result;
    }
    void box(float x,float y,float w,float h,U32 color) {
        if (w>0 && h>0) commands.push_back({x,y,w,h,color,0,{}});
    }
    void round(float x,float y,float w,float h,float radius,U32 color) {
        const auto ry=std::min(radius,h*.5f),rx=std::min(ry*1.7f,w*.5f);
        box(x,y+ry-.0004f,w,h-2*ry+.0008f,color);
        const int slices=std::clamp(int(std::ceil(ry*390.f)),3,13);
        for (int i=0;i<slices;++i) {
            const float t=1-(i+.5f)/slices,dx=rx*(1-std::sqrt(1-t*t));
            box(x+dx,y+i*ry/slices,w-2*dx,ry/slices+.0005f,color);
            box(x+dx,y+h-(i+1)*ry/slices,w-2*dx,ry/slices+.0005f,color);
        }
    }
    void text(std::string s,float x,float y,float size,float limit,U32 color,int align=0) {
        if (s.empty()) return;
        for (auto& c:s) if (c=='\r' || c=='\t' || c=='\n') c=' ';
        const float actual=measure(s,size);
        if (actual>limit) {
            const auto scaled=limit/actual;
            const auto original=size;
            size*=std::max(.72f,scaled);
            y+=(original-size)*.5f;
            if (scaled<.72f) {
                size_t i=0;
                while (i<s.size() && measure(s.substr(0,next(s,i))+"...",size)<=limit) i=next(s,i);
                s=s.substr(0,i)+"...";
            }
        }
        commands.push_back({x,y,0,size,color,align,std::move(s)});
    }
    struct Line { unsigned group{}; std::string value; bool outgoing{}; };
    float messages(float y,float maximum,const Palette& colors,bool task) {
        if (view.bubbles.empty() && view.body.empty()) { sheets=1; return y; }
        std::vector<Line> lines;
        unsigned group=0;
        auto collect=[&](float size) {
            lines.clear(); group=0;
            for (const auto& b:view.bubbles) {
                ++group;
                for (auto& s:wrap(b.text,size,.73f)) lines.push_back({group,std::move(s),b.outgoing});
            }
            for (auto& s:wrap(view.body,size,.83f)) lines.push_back({0,std::move(s),false});
        };
        float size=.027f;
        for (;;) {
            collect(size);
            if (size<=.0201f || (size+.005f)*lines.size()+.029f*(group+1)<=maximum) break;
            size-=.001f;
        }
        if (lines.empty()) { sheets=1; return y; }
        const auto step=size+.005f;
        std::vector<size_t> starts{0};
        float used=0;
        for (size_t i=0;i<lines.size();++i) {
            const bool change=!i || lines[i].group!=lines[i-1].group;
            if (used+step+(change?.029f:0.f)>maximum && i>starts.back()) {
                starts.push_back(i); used=0;
            }
            used+=step+((change || i==starts.back())?.029f:0.f);
        }
        sheets=unsigned(starts.size());
        sheet=std::min(sheet,sheets-1);
        const size_t end=sheet+1<sheets?starts[sheet+1]:lines.size();
        for (size_t i=starts[sheet];i<end;) {
            size_t j=i;
            float longest=0;
            while (j<end && lines[j].group==lines[i].group) {
                longest=std::max(longest,measure(lines[j].value,size));
                ++j;
            }
            const bool chat=lines[i].group!=0,outgoing=lines[i].outgoing;
            const auto w=chat?std::clamp(longest+.075f,.20f,.806f):.91f;
            const float x=outgoing?.955f-w:.045f;
            const float h=float(j-i)*step+.018f;
            round(x,y,w,h,.012f,outgoing?colors.action:task?0xFFEBCFFF:white);
            for (;i<j;++i) {
                text(lines[i].value,x+.036f,y+.009f,size,w-.072f,outgoing?white:colors.ink);
                y+=step;
            }
            y+=.029f;
        }
        return y;
    }
    void choices(float y,const Palette& colors) {
        const auto count=unsigned(view.rows.size());
        if (!count) return;
        const float space=.878f-y;
        const bool detailed=std::any_of(view.rows.begin(),view.rows.end(),[](const Row& r){return !r.detail.empty();});
        const float preferred=root?.103f:detailed?.078f:.062f;
        const auto visible=std::min(count,std::max(1u,unsigned(space/preferred)));
        unsigned selected=0;
        while (selected+1<count && view.rows[selected].id!=view.selected) ++selected;
        const unsigned start=std::min(count-visible,selected>visible/2?selected-visible/2:0);
        const float dy=std::min(preferred,space/visible);
        if (visible<count) {
            const float track=dy*visible-.007f;
            box(.970f,y,.007f,track,colors.track);
            box(.970f,y+track*start/count,.007f,track*visible/count,colors.action);
        }
        for (unsigned i=start;i<start+visible;++i) {
            const auto& r=view.rows[i];
            const bool active=r.id==view.selected;
            const bool back=r.flags&AE_OG_BACK_ROW;
            const bool disabled=r.flags&AE_OG_DISABLED;
            const bool mark=r.flags&AE_OG_MARKED;
            const float h=dy-.007f;
            round(.045f,y,.91f,h,.010f,active?colors.header:back?colors.back:white);
            if (active || mark) round(.065f,y+.014f,.012f,h-.028f,.003f,active?colors.accent:colors.mark);
            const float size=root?.031f:.026f;
            const bool detail=!r.detail.empty();
            text(r.label,.098f,y+(detail?h*.12f:(h-size)*.5f),size,.807f,
                 active?white:disabled?colors.muted:colors.ink);
            if (detail) text(r.detail,.098f,y+h*.54f,.021f,.807f,active?colors.detail:colors.muted);
            if (mark && !back) round(.891f,y+.014f,.026f,.015f,.0075f,active?colors.accent:colors.mark);
            y+=dy;
        }
    }
    void careerProgress(float y,bool pt) {
        const auto percent=std::min(view.progress,100u);
        round(.045f,y,.91f,.088f,.012f,white);
        text(pt?"Progresso":"Progress",.081f,y+.011f,.025f,.58f,qos.ink);
        text(std::to_string(percent)+"%",.919f,y+.011f,.025f,.22f,qos.action,2);
        box(.081f,y+.054f,.838f,.013f,qos.track);
        box(.081f,y+.054f,.838f*percent/100.f,.013f,qos.mark);
    }
    void layout() {
        commands.clear();
        const bool pt=view.lang==AE_LANG_PT;
        const bool language=view.flags&AE_OG_LANGUAGE_KEY;
        const bool app=!root && (view.flags&AE_OG_APP);
        const bool progress=app && (view.flags&AE_OG_PROGRESS);
        const auto& colors=app?qos:onlygram;
        round(0,0,1,1,.032f,colors.header);
        round(.012f,.006f,.976f,.988f,.026f,colors.paper);
        round(.012f,.006f,.976f,.139f,.026f,colors.header);
        box(.012f,.111f,.976f,.035f,colors.header);
        text(root?(pt?"CAIXA DE ENTRADA":"INBOX"):app?"QoS":"ONLYGRAM",.060f,.022f,.019f,.59f,colors.accent);
        text(view.title,.057f,.049f,.043f,.885f,white);
        text(view.subtitle,.060f,.101f,.023f,.88f,colors.subtitle);
        const auto rows=view.rows.size();
        const float reserve=rows>0?std::min(.252f,float(rows)*.084f):0.f;
        // Keep at least three detailed choices visible even on a long, paged task.
        const float panel=progress?.100f:0.f;
        if (progress) careerProgress(.164f,pt);
        const auto after=messages(.164f+panel,.705f-reserve-panel,colors,progress);
        choices(after,colors);
        if (sheets>1) {
            std::string label=pad?"LB  ":"PgUp  ";
            label+=std::to_string(sheet+1)+" / "+std::to_string(sheets)+(pad?"  RB":"  PgDn");
            text(label,.935f,.021f,.019f,.36f,colors.accent,2);
        }
        box(.05f,.891f,.90f,.0016f,colors.rule);
        const std::string accept=pad?"A":"Enter";
        const std::string back=pad?"B":"Backspace";
        const std::string action=view.hint.empty()?(pt?"Selecionar":"Select"):view.hint;
        text(accept+"    "+action,.061f,.906f,.024f,.87f,colors.action);
        text(back+"    "+(pt?"Voltar":"Back"),.061f,.947f,.021f,.49f,colors.muted);
        if (language) text(std::string(pad?"X":"Tab")+"    "+(pt?"Idioma":"Language"),.94f,.947f,.021f,.39f,colors.muted,2);
    }
    void prepare(Page page,bool inbox,bool controller,float aspect,Width widthFn,int turn=0) {
        if (!std::isfinite(aspect) || aspect<=0.f) aspect=16.f/9.f;
        const float nextWidth=std::clamp(height*.59f/aspect,.14f,.348f);
        const bool change=page!=view || root!=inbox;
        if (change) sheet=0;
        else if (turn && sheets>1) {
            if (turn<0 && sheet) --sheet;
            if (turn>0 && sheet+1<sheets) ++sheet;
        }
        if (!change && !turn && !commands.empty() && pad==controller && screenAspect==aspect &&
            getWidth==widthFn) return;
        screenAspect=aspect;
        root=inbox;
        view=std::move(page);
        pad=controller;
        width=nextWidth;
        getWidth=widthFn;
        layout();
    }
};
}
