// Part of UiOverlay. Read only the already-filtered snapshot. No filesystem
// or game queries from the draw port and no mutation of the navigation stack.
struct SceneLine {
    std::string name,detail;
    const char* icon="";
    bool opens{},active{},dim{},toggle{};
};

static SceneLine sceneOption(const UiViewState& st,int id,bool pt) {
    using i18n::Str;
    using i18n::tr;
    const auto& keys=st.keyHints;
    auto open=[](std::string name,std::string detail={},const char* icon=""){
        return SceneLine{std::move(name),std::move(detail),icon,true};
    };
    if (st.layout) switch (id) {
        case 0: return open(pt?"Animação":"Animation",ae::game::rateLabel(st.speedMultiplier,pt));
        case 1: return open(pt?"Figurino":"Outfits");
        case 3: return open(pt?"Pessoas":"Actors",std::to_string(st.actorCount)+"P");
        case 5: return open(pt?"Câmera e luz":"Camera and light");
        case 6: return open(pt?"Ajustar posição":"Alignment");
        case 7: return open(pt?"Explorar cenas":"Browse scenes");
        case 11: return {pt?"Orgasmo":"Orgasm",st.meter.label(pt)};
        case 12: return open(pt?"Listas":"Playlists");
        case 14: return open(pt?"Efeitos":"Effects");
        case 15: return open(pt?"Atalhos e controle":"Controls");
    }
    switch (id) {
    case 0: return open(pt?"Velocidade":"Speed",ae::game::rateLabel(st.speedMultiplier,pt),"±");
    case 1: return {tr(Str::SceneUndressToggle),tr(st.actorsUndressed?Str::StateUndressed:Str::StateDressed)};
    case 2: return open(tr(Str::SceneAppearance));
    case 3: return open(tr(Str::SceneActors),std::to_string(st.actorCount)+"P");
    case 4: return {tr(Str::SceneSwapRoles),st.rolePermTotal>1?
            "◂ "+std::to_string(st.rolePermIndex+1)+"/"+std::to_string(st.rolePermTotal)+" ▸":"⇄"};
    case 5:
        if (st.choices && st.choices->cameraPage)
            return open(pt?"Câmera":"Camera",ae::game::lensLabel(int(st.studio.lens),pt),"◎");
        return {tr(Str::SceneFreeCam),tr(st.freeCamActive?Str::On:Str::Off)};
    case 6: return open(tr(Str::SceneAlign),keys.alignMenu);
    case 7: return open(tr(Str::SceneSearch),keys.searchMenu);
    case 8: return open(tr(Str::SceneFurniture));
    case 9: return {pt?"Modo automático":"Auto mode",st.autoModeActive?(pt?"Ligado":"On"):
                       (pt?"Desligado":"Off"),"⇄",false,false,false,true};
    case 10: return {tr(Str::SceneEnd),keys.endScene};
    case 11: {
        const auto lang=i18n::getLang();
        const bool comma=lang>=i18n::Lang::FR && lang<=i18n::Lang::RU;
        return {tr(Str::SceneMeter),std::string(st.meter.paused()?"II   ":"")+"◂ "+st.meter.label(comma)+" ▸"};
    }
    case 12: return open(listTitle(),listSummary(*st.playlists));
    case 13: return open(studioTitle(),pt?"Foto e luz":"Photo and light");
    }
    return {};
}
static SceneLine sceneChoice(const UiViewState& st,const NavItemView& item) {
    using C=NavItemView;
    const auto& label=item.label.empty()?item.destinationId:item.label;
    SceneLine line{item.kind==C::Route?i18n::translateNavLabel(label.c_str()):label,item.detail};
    line.opens=item.kind==C::Open;
    line.dim=item.kind==C::Unavailable;
    line.active=item.active || (item.kind==C::Speed && item.value==st.speedIndex) ||
                (item.kind==C::Camera && item.value==int(st.studio.lens));
    if (item.kind==C::Back) line.icon="←";
    else if (item.kind==C::FavoriteToggle) line.icon="+";
    else if (item.kind==C::Direct || item.kind==C::Route) line.icon="▷";
    return line;
}

static void sceneButton(float x,float y,float w,float h,uint32_t fill) {
    // Inset the top and bottom strips by one small step on the rectangle port.
    drawRect(x+.002f,y,w-.004f,.0025f,fill);
    drawRect(x,y+.0025f,w,h-.005f,fill);
    drawRect(x+.002f,y+h-.0025f,w-.004f,.0025f,fill);
}
#include "compact_panel.inl"
void drawSceneMenu(const UiViewState& st,int cursor,int scroll) {
    if (st.layout) { drawCompact(st,cursor,scroll); return; }
    using C=NavItemView;
    using ae::game::clipped;
    const auto& rows=st.sceneRows();
    const bool pt=st.choices?st.choices->portuguese:listPt();
    const bool root=!st.choicePage;
    const auto* page=root?nullptr:&st.choices->pages.at(st.choicePage);
    const bool pairs=page && page->pairs;
    const bool review=page && page->review;
    const bool favorites=page && (st.choicePage==st.choices->favoritePage ||
                                  st.choicePage==st.choices->managePage);
    const bool goal=page && page->target>=0 && st.choices->actors.size()<=2;
    const bool profile=root && st.choices && !st.choices->actors.empty() && st.choices->actors.size()<=2;
    const int nav=int(rows.size()),pins=st.pinned(),total=nav+sceneActions(st);
    const int first=pins+scroll,last=std::min(first+sceneCapacity(st),total);
    const int bands=pins?rows[pins-1].band+1:0;
    const bool empty=root && st.choices && !st.choices->actors.empty() && !st.choices->hasActions && !scroll;
    constexpr float x=.017f,y=.031f,w=.309f,header=.061f,footer=.049f;
    const float line=review?.081f:favorites?.065f:.045f;
    constexpr float tag=.034f,step=.051f,pad=.011f;
    constexpr uint32_t peach=0xFFB493FFu,mint=0x77DAD1FFu,ink=0x231E31FFu;
    constexpr uint32_t white=0xFBF7F6FFu,soft=0xBAC5CCFFu,rule=0xFFFFFF29u;
    constexpr int option=100,more=101;
    const auto section=[&](int index){
        if (index<nav) return int(rows[index].section);
        return index-nav<3?option:more;
    };
    auto title=[&](int group)->const char* {
        switch (group) {
        case C::Pose: return pt?"POSE ATUAL":"CURRENT POSE";
        case C::Standard: return pt?"ANIMAÇÕES PADRÃO":"DEFAULT ANIMATIONS";
        case C::Installed: return pt?"PACOTES INSTALADOS":"INSTALLED PACKS";
        case C::Paths: return pt?"ROTAS":"ROUTES";
        case option: return pt?"OPÇÕES":"OPTIONS";
        case more: return pt?"MAIS CONTROLES":"MORE CONTROLS";
        default: return "";
        }
    };
    auto starts=[&](int i){
        return section(i)!=C::Other && (i==first || section(i)!=section(i-1));
    };
    int headings=0;
    for (int i=first;i<last;++i) if (starts(i)) ++headings;
    const float top=profile?tag+.061f+bands*step:goal?.061f:pairs?.039f:0.f;
    const float h=header+top+(empty?.039f:0.f)+headings*tag+(last-first)*line+footer+.020f;
    sceneButton(x,y,w,h,0x17182BF6u);
    constexpr float left=x+pad,right=x+w-pad;
    float textX=left;
    if (const int logo=iconCache_.getLogo();logo>=0) {
        const auto width=iconWidthForHeight(.025f);
        drawImage(logo,left,y+.018f,width,.025f,.98f);
        textX+=width+.008f;
    } else {
        drawText("AE",left,y+.017f,.021f,peach,0);
        textX+=.026f;
    }
    const auto heading=root?(pt?"Cena interativa":"Interactive scene"):st.choices->pages[st.choicePage].title;
    drawText(clipped(heading,root?27:35).c_str(),textX,y+.016f,root?.022f:.018f,white,0);
    drawText(root?"×":"←",right,y+.015f,.021f,soft,2);
    drawRect(x,y+header,w,.0013f,rule);
    float at=y+header+.006f;
    auto label=[&](const char* text) {
        drawText(text,left+.004f,at+.007f,.0138f,soft,0);
        drawRect(left+.122f,at+.015f,w-.122f-pad*2-.004f,.0012f,rule);
        at+=tag;
    };
    if (pairs || goal) {
        const auto& actors=st.choices->actors;
        for (size_t i=0;i<actors.size();++i) {
            const float bx=left+.006f+float(i)*.143f;
            drawText(clipped(actors[i].name,17).c_str(),bx,at+.006f,.017f,i?mint:peach,0);
            if (goal) {
                const auto& slots=st.choices->formations.at(page->target);
                auto to=ae::game::slotText(slots,i,pt);
                drawText(clipped(to,actors.size()>1?22:34).c_str(),bx,at+.031f,.015f,white,0);
            }
        }
        at+=top;
        drawRect(left,at-.003f,right-left,.001f,rule);
    }
    if (profile) {
        label(title(C::Pose));
        const auto& actors=st.choices->actors;
        const float span=(w-pad*2+.005f)/float(actors.size());
        for (size_t i=0;i<actors.size();++i) {
            const float start=left+span*float(i)+.005f;
            const auto& actor=actors[i];
            drawText(clipped(actor.name,actors.size()==2?15:32).c_str(),start,at+.002f,.020f,i?mint:peach,0);
            auto posture=clipped(actor.posture,actors.size()>1?21:36);
            if (actors.size()==2 && actor.known) posture+=((i==0)!=actor.away)?" →":" ←";
            drawText(posture.c_str(),start,at+.028f,.0155f,white,0);
        }
        at+=.061f;
        for (int i=0;i<pins;++i) {
            const auto& row=rows[i];
            const float bx=left+span*row.column,by=at+row.band*step;
            const bool selected=cursor==i;
            const auto color=selected?ink:white;
            sceneButton(bx,by,span-.005f,step-.004f,selected?peach:0xFFFFFF10u);
            const char* icon=row.marker?row.marker:row.kind==C::Open?"+":"·";
            drawText(icon,bx+.007f,by+.010f,.019f,color,0);
            const float size=clipped(row.label,13)!=row.label?.0155f:.0175f;
            drawText(row.label.c_str(),bx+.024f,by+.011f,size,color,0);
            if (row.kind==C::Open) drawText("›",bx+span-.012f,by+.008f,.020f,color,2);
        }
        at+=bands*step;
    }
    if (empty) {
        drawText(pt?"Sem animações para esta pose.":"No animations for this pose.",
                 left+.004f,at+.008f,.016f,soft,0);
        at+=.039f;
    }
    const float listTop=at;
    for (int i=first;i<last;++i) {
        if (starts(i)) label(title(section(i)));
        const auto* item=i<nav?&rows[i]:nullptr;
        const auto id=item?-1:sceneAction(st,i-nav);
        const auto row=item?sceneChoice(st,*item):sceneOption(st,id,pt);
        const bool selected=i==cursor;
        const uint32_t color=selected?ink:row.dim?soft:id==10?peach:white;
        if (selected) sceneButton(left,at,right-left,line-.002f,peach);
        const float ix=left+.007f,iy=at+.011f;
        if (favorites && item && item->value>=0) {
            const bool remove=item->kind==C::FavoriteRemove;
            const char* hint=remove?(pt?"Retirar":"Remove"):row.dim?(pt?"Indisponível":"Unavailable"):"";
            drawText(remove?"×":row.dim?"–":"▷",ix,iy,.017f,color,0);
            drawText(clipped(row.name,*hint?24:36).c_str(),left+.025f,iy,.016f,color,0);
            if (*hint) drawText(hint,right-.005f,iy,.014f,selected?ink:remove?peach:soft,2);
            if (!row.detail.empty()) drawText(clipped(row.detail,40).c_str(),left+.025f,iy+.025f,
                                              .0135f,selected?ink:soft,0);
            at+=line;
            continue;
        }
        if (pairs && item && item->formation>=0) {
            drawText(clipped(row.name,22).c_str(),ix,iy,.0155f,color,0);
            drawRect(left+.141f,iy,.001f,.020f,selected?ink:rule);
            drawText(clipped(row.detail,22).c_str(),ix+.143f,iy,.0155f,color,0);
            if (row.opens) drawText("›",right-.006f,at+.007f,.021f,color,2);
            at+=line;
            continue;
        }
        if (review && item && item->kind==C::Unavailable) {
            drawText(clipped(row.name,32).c_str(),ix,iy,.015f,selected?ink:mint,0);
            // Keep every posture qualifier visible before committing a group change.
            auto mid=row.detail.find(" · ",25);
            drawText(row.detail.substr(0,mid).c_str(),ix,iy+.021f,.015f,color,0);
            if (mid!=std::string::npos) drawText(row.detail.substr(mid+4).c_str(),ix,iy+.042f,.014f,color,0);
            at+=line;
            continue;
        }
        const int tex=item && !item->iconPath.empty()?iconCache_.get(item->iconPath):-1;
        if (row.active) {
            drawText("✓",ix,iy,.017f,selected?ink:mint,0);
        } else if (tex>=0) {
            drawImage(tex,ix,iy,iconWidthForHeight(.021f),.021f,1.f);
        } else if (item && row.opens) {
            drawRect(ix,iy+.004f,.005f,.0025f,color);
            drawRect(ix,iy+.006f,.011f,.0017f,color);
            drawRect(ix,iy+.006f,.001f,.0125f,color);
            drawRect(ix+.010f,iy+.006f,.001f,.0125f,color);
            drawRect(ix,iy+.0185f,.011f,.0017f,color);
        } else if (*row.icon) drawText(row.icon,ix,iy,.017f,color,0);
        else if (id>=0) drawRect(ix+.002f,iy+.007f,.005f,.008f,color);
        const auto limit=row.detail.empty()?39u:row.toggle?19u:25u;
        drawText(clipped(row.name,limit).c_str(),left+.025f,iy,.017f,color,0);
        float end=right-.006f;
        if (row.opens) {
            drawText("›",end,at+.007f,.021f,color,2);
            end-=.011f;
        }
        if (row.toggle) {
            const float tx=end-.022f;
            sceneButton(tx,at+.013f,.022f,.018f,st.autoModeActive?mint:0x636B83FFu);
            sceneButton(tx+(st.autoModeActive?.012f:.002f),at+.016f,.008f,.012f,white);
            end-=.027f;
        }
        if (!row.detail.empty()) drawText(clipped(row.detail,16).c_str(),end,iy+.001f,.015f,selected?ink:soft,2);
        at+=line;
    }
    if (last-first<total-pins) drawScrollbar(x+w-.0055f,listTop,at-listTop,scroll,last-first,total-pins,0x969BB77Fu);
    const float fy=y+h-footer;
    drawRect(x,fy,w,.0012f,rule);
    const bool meter=cursor>=nav && sceneAction(st,cursor-nav)==11;
    const char* hint=meter?i18n::tr(st.meter.paused()?i18n::Str::SceneMeterResume:i18n::Str::SceneMeterPause):
        cursor<pins && st.choices->actors.size()==2 ? (pt?"LB / RB  Pessoa":"LB / RB  Actor"):
        (pt?"↑ ↓  Navegar":"↑ ↓  Navigate");
    drawText(hint,left,fy+.014f,.014f,soft,0);
    if (!meter) drawText(pt?"A / Enter  Escolher":"A / Enter  Select",x+.5f*w,fy+.014f,.014f,soft,1);
    drawText(root?(pt?"B / Esc  Ocultar":"B / Esc  Hide"):(pt?"B / Esc  Voltar":"B / Esc  Back"),
             right,fy+.014f,.014f,soft,2);
}
