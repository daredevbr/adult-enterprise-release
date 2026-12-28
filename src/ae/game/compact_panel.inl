// Part of UiOverlay. SceneLayout supplies the same visible bands and column
// indices to both the controller and the drawing port.
struct CompactInk {
    static constexpr uint32_t bg=0x171826FAu,cell=0xFFFFFF10u,selected=0xFFAB91FFu,
        ink=0x171626FFu,text=0xFAF9FFFFu,soft=0xC3C1D1FFu,mint=0x80E6D4FFu,
        rule=0xFFFFFF21u,danger=0xFFA6AEFFu,gold=0xFFDA88FFu,chosen=0xFFD1B7FFu;
};

// The draw port has no glyph measurement call. Budget in units of line
// height, preserving UTF-8 boundaries and reserving space for the ellipsis.
static float compactAdvance(unsigned char c) {
    if ((c&0xc0)==0x80) return 0.f;
    if (c>=0xe0) return 1.05f;
    if (c>=0xc0) return .72f;
    if (std::string_view(" .,:;!|il'").find(char(c))!=std::string_view::npos) return .34f;
    if (std::string_view("MWmw@%").find(char(c))!=std::string_view::npos) return .98f;
    if (c>='A' && c<='Z') return .76f;
    return .63f;
}
static float compactUnits(std::string_view text) {
    float units=0.f;
    for (unsigned char c:text) units+=compactAdvance(c);
    return units;
}
static void compactText(std::string_view text,float x,float y,float width,float size,
                        uint32_t color,int align=0) {
    if (text.empty() || width<=0.f || size<=0.f) return;
    const float ratio=iconWidthForHeight(1.f);
    const float units=compactUnits(text);
    if (units<=0.f) return;
    const float minimum=std::min(size,.0145f);
    const float fit=std::clamp(width/(units*ratio),minimum,size);
    const float budget=width/(fit*ratio);
    std::string out;
    if (units>budget+.001f) {
        float used=1.05f;
        for (unsigned char c:text) {
            used+=compactAdvance(c);
            if (used>budget) break;
            out+=char(c);
        }
        out+="…";
    } else out.assign(text);
    // VISE positions the top of the DirectWrite line, not the ink.
    // Segoe UI Semibold: (ascent 2210 - cap height 1434/2) / 2048.
    drawText(out.c_str(),x,y+.5f*size-.73f*fit,fit,color,align);
}

static void compactParts(float x,float y,float w,float h,int part,int total) {
    using I=CompactInk;
    if (part<1 || part>total || total<2) return;
    const float mid=y+h*.5f;
    // Keep long series legible: use a proportional marker instead of hundreds
    // of subpixel segments. The section title always shows the exact part.
    if (total>12) {
        const float offset=(w-.004f)*float(part-1)/float(total-1);
        drawRect(x,mid-.002f,w,.004f,0xFFFFFF35u);
        if (offset>0.f) drawRect(x,mid-.002f,offset,.004f,0xFFAB9199u);
        drawRect(x+offset,mid-.005f,.004f,.010f,I::chosen);
        return;
    }
    const float pitch=w/float(total);
    for (int i=1;i<=total;++i) {
        const float height=i==part?.010f:.005f;
        drawRect(x+(float(i)-.9f)*pitch,mid-.5f*height,pitch*.8f,height,
                 i==part?I::chosen:i<part?0xFFAB91AAu:0xFFFFFF42u);
    }
}

static const char* compactHeading(int group,bool pt) {
    using C=NavItemView;
    using L=ae::game::SceneLayout;
    switch (group) {
    case C::Pose: return pt?"POSE ATUAL":"CURRENT POSE";
    case C::Interactions: return pt?"INTERAÇÕES":"INTERACTIONS";
    case C::Sequence: return pt?"SEQUÊNCIA":"SEQUENCE";
    case C::Standard: return pt?"ANIMAÇÕES PADRÃO":"DEFAULT ANIMATIONS";
    case C::Installed: return pt?"PACOTES INSTALADOS":"INSTALLED PACKS";
    case C::Favorites: return pt?"FAVORITOS":"FAVORITES";
    case C::Paths: return pt?"ROTAS":"ROUTES";
    case L::Rates: return pt?"VELOCIDADE":"SPEED";
    case L::Options: return pt?"OPÇÕES":"OPTIONS";
    default: return "";
    }
}

struct CompactBox { float x,y,w,h; };
static void compactCell(const UiViewState& st,CompactBox box,int index,bool selected,bool pt) {
    using I=CompactInk;
    using C=NavItemView;
    const auto& layout=*st.layout;
    const auto* item=index<layout.nav?&st.sceneRows()[index]:nullptr;
    const int action=layout.action(index);
    auto line=item?sceneChoice(st,*item):sceneOption(st,action,pt);
    const bool end=action==10,remove=item && item->kind==C::FavoriteRemove;
    const bool favourite=item && item->kind==C::Open && item->page==st.choices->favoritePage;
    const bool rate=action==0 || action==11;
    const auto [x,y,w,h]=box;
    const auto fill=selected?I::selected:line.active?0xFFA98A26u:end?0xFF9B9B17u:I::cell;
    const auto accent=selected?I::ink:line.active?I::chosen:I::soft;
    const auto color=selected?I::ink:line.dim?0xABAABDFFu:end || remove?I::danger:
                     line.active?I::chosen:I::text;
    sceneButton(x,y,w,h,fill);
    const float pad=.006f;
    float left=x+pad,right=x+w-pad;
    const float mid=y+.5f*h;
    const float size=std::min(.0185f,h*.63f);
    auto text=[&](std::string_view name,float anchor,float width,float height,uint32_t ink,int align=0) {
        compactText(name,anchor,mid-.5f*height,width,height,ink,align);
    };
    if (remove || end) {
        text(line.name,x+w*.5f,w-2.f*pad,size,color,1);
        return;
    }
    if (item && item->formation>=0 && st.choices->pages[st.choicePage].pairs) {
        const auto center=x+w*.5f;
        const float width=w*.5f-2.f*pad;
        auto position=[&](const std::string& label,float anchor) {
            const auto split=label.find(" · ");
            if (split==std::string::npos) {
                text(label,anchor,width,size,color);
                return;
            }
            const std::string_view value=label;
            compactText(value.substr(0,split),anchor,y+h*.25f-.0085f,width,.017f,color);
            compactText(value.substr(split+4),anchor,y+h*.75f-.00775f,width,.0155f,accent);
        };
        position(line.name,left);
        drawRect(center,mid-.0105f,.001f,.021f,selected?0x17162648u:I::rule);
        position(line.detail,center+pad);
        return;
    }
    if (item && !layout.root && item->column==0 &&
        (item->kind==C::FavoritePlay || item->kind==C::Unavailable)) {
        float titleWidth=right-left;
        if (line.dim) {
            // Reserve the localized status at its actual aspect. Only titles may elide.
            const std::string_view status=pt?"Indisponível":"Unavailable";
            constexpr float statusSize=.015f;
            const float statusWidth=iconWidthForHeight(compactUnits(status)*statusSize);
            titleWidth-=statusWidth+.0045f;
            compactText(status,right,y+h*.25f-statusSize*.5f,statusWidth,statusSize,accent,2);
        }
        compactText(line.name,left,y+h*.25f-.00875f,titleWidth,.0175f,color);
        compactText(line.detail,left,y+h*.75f-.00775f,right-left,.0155f,accent);
        return;
    }
    // A single flat list, with a fixed creator column. The star is independent
    // of the playing marker. Both survive scrolling and a favorite refresh.
    if (item && !layout.root && item->kind==C::Direct &&
        (item->section==C::Installed || item->section==C::Standard)) {
        const float creator=w*.30f;
        text(line.detail,left,creator-.005f,.016f,selected?I::ink:I::mint);
        left+=creator;
        if (item->section==C::Installed && st.choices->favoritePage) {
            text(item->starred?"★":"☆",right,.014f,.018f,selected?I::ink:item->starred?I::gold:I::soft,2);
            right-=.017f;
        }
        if (line.active) {
            text("✓",left,.012f,.017f,selected?I::ink:I::mint);
            left+=.014f;
        }
        text(line.name,left,right-left,size,color);
        return;
    }
    if (rate) {
        const float span=(right-left)*.49f;
        if (action==11 && st.meter.paused()) {
            drawRect(left,mid-.006f,.002f,.012f,accent);
            drawRect(left+.004f,mid-.006f,.002f,.012f,accent);
            left+=.010f;
        }
        text(line.name,left,right-left-span-.002f,size,color);
        text("−",right-span,.011f,.017f,accent);
        text(line.detail,right-.5f*span,span-.022f,.017f,color,1);
        text("+",right,.011f,.017f,accent,2);
        return;
    }
    if (line.toggle) {
        right-=.023f;
        sceneButton(right,mid-.009f,.023f,.018f,st.autoModeActive?I::mint:0x61617DFFu);
        sceneButton(right+(st.autoModeActive?.013f:.002f),mid-.006f,.008f,.012f,
                    st.autoModeActive?I::ink:I::text);
        right-=.005f;
        line.detail.clear();
    } else if ((line.opens && !favourite) || (item && item->kind==C::Next)) {
        text(item && item->kind==C::Next?"→":"›",right,.013f,.019f,accent,2);
        right-=.013f;
    }
    const char* icon=favourite?"★":line.active?"✓":item && item->marker?item->marker:
        item && (item->kind==C::Previous || item->kind==C::Back)?"←":
        item && item->kind==C::FavoriteToggle?"+":"";
    if (*icon) {
        text(icon,left,.013f,.017f,selected?I::ink:favourite?I::gold:line.active?I::mint:accent);
        left+=.014f;
    }
    if (!line.detail.empty()) {
        // Category buttons keep only the count. The list below supplies
        // creator, name and availability without a third level.
        const bool group=item && item->kind==C::Open && (item->section==C::Standard ||
            item->section==C::Installed || item->page==st.choices->combinationPage);
        if (group) line.detail=line.detail.substr(0,line.detail.find(' '));
        const float reserve=(group || favourite)?std::clamp(.0065f*float(line.detail.size()),.011f,.035f):
                            (right-left)*.39f;
        text(line.detail,right,reserve,.0155f,accent,2);
        right-=reserve+.0035f;
    }
    // The star already identifies this button. Preserve its count and
    // shorten the title under the Favorites heading only on narrow layouts.
    if (favourite && iconWidthForHeight(.0145f*compactUnits(line.name))>right-left)
        line.name=pt?"Animações":"Animations";
    text(line.name,left,right-left,size,color);
}

static void compactBand(const UiViewState& st,const ae::game::SceneLayout::Band& band,
                        CompactBox box,int cursor,bool pt) {
    using C=NavItemView;
    const auto [x,y,w,h]=box;
    constexpr float gap=.0045f;
    const bool favorite=st.choicePage && st.choicePage==st.choices->favoritePage && band.width==2;
    const bool sequence=band.group==C::Sequence;
    const bool middle=sequence && band.ids[0]>=0 && band.ids[1]>=0;
    const float bar=middle?w*.17f:(w-gap)*.5f;
    if (sequence) {
        const float pos=middle?(w-bar)*.5f:band.ids[0]>=0?w-bar:0.f;
        compactParts(x+pos,y,bar,h,st.choices->part,st.choices->parts);
    }
    for (int col=0;col<band.width;++col) {
        const int index=band.ids[col];
        if (index<0) continue;
        float width=(w+gap)/float(band.width)-gap;
        float left=x+float(col)*(width+gap);
        if (favorite) {
            const float removeWidth=w*.22f;
            width=col?removeWidth:w-removeWidth-gap;
            left=col?x+w-removeWidth:x;
        } else if (middle) {
            width=(w-bar)*.5f-gap;
            left=col?x+w-width:x;
        }
        compactCell(st,{left,y,width,h},index,index==cursor,pt);
    }
}

static void compactHints(const UiViewState& st,float left,float y,float w,int cursor,bool pt) {
    using I=CompactInk;
    const auto& layout=*st.layout;
    const int id=layout.action(cursor);
    const auto* entry=cursor<layout.nav?&st.sceneRows()[cursor]:nullptr;
    const bool star=entry && entry->kind==NavItemView::Direct &&
        entry->section==NavItemView::Installed && st.choices->favoritePage;
    const char* hint=pt?"↑ ↓  Navegar":"↑ ↓  Navigate";
    const char* enter=pt?"A / Enter  Escolher":"A / Enter  Select";
    if (id==0 || id==11) {
        hint=pt?"Q/E · LB/RB  Ritmo":"Q/E · LB/RB  Rate";
        if (id==0) enter=pt?"A / Enter  Lista":"A / Enter  List";
        else if (st.meter.paused()) enter=pt?"A / Enter  Retomar":"A / Enter  Resume";
        else enter=pt?"A / Enter  Pausar":"A / Enter  Pause";
    } else if (star) {
        hint=entry->starred?(pt?"F / X  Retirar":"F / X  Unmark"):(pt?"F / X  Favoritar":"F / X  Favorite");
    } else if (layout.root && st.choices->parts>1) {
        hint=pt?"Q/E · LB/RB  Parte":"Q/E · LB/RB  Part";
    }
    compactText(hint,left,y,w*.33f,.015f,I::soft);
    compactText(enter,left+w*.51f,y,w*.34f,.015f,I::text,1);
    compactText(layout.root?(pt?"B / Esc  Ocultar":"B / Esc  Hide"):(pt?"B / Esc  Voltar":"B / Esc  Back"),
                left+w,y,w*.31f,.015f,I::soft,2);
}

void drawCompact(const UiViewState& st,int cursor,int scroll) {
    using I=CompactInk;
    using C=NavItemView;
    const auto& layout=*st.layout;
    const auto& menu=*st.choices;
    const auto& page=menu.pages[st.choicePage];
    const bool pt=menu.portuguese;
    const int total=int(layout.lines.size());
    if (!total) return;
    layout.clamp(cursor,scroll);
    const int last=std::min(scroll+layout.limit,total);
    const int visible=last-scroll;
    const bool pairs=page.pairs && menu.actors.size()==2;
    const bool profile=layout.root && !menu.actors.empty() && menu.actors.size()<=2;
    const bool empty=profile && !menu.hasActions;
    const bool catalog=!layout.root && !page.rows.empty() && page.rows[0].kind==C::Direct &&
                       (page.rows[0].section==C::Installed || page.rows[0].section==C::Standard);
    auto begins=[&](int i) {
        const int group=layout.lines[i].group;
        return layout.root && group!=C::Other && (!profile || group!=C::Pose) &&
               (i==scroll || group!=layout.lines[i-1].group);
    };
    int headings=0;
    for (int i=scroll;i<last;++i) if (begins(i)) ++headings;
    // Root: at most 17 visible bands. Long lists scroll
    // by band with the cursor, preserving the two actor headings and hints.
    constexpr float x=.0145f,y=.023f,cap=.924f,header=.055f,footer=.043f;
    constexpr float tag=.026f,gap=.004f;
    const float width=std::clamp(iconWidthForHeight(.551f),.21f,.385f);
    const float pad=width*.033f;
    const float left=x+pad,right=x+width-pad,w=right-left;
    const float fixed=header+footer+.012f+float(headings)*tag+(profile?tag+.047f:0.f)+
                      (empty?.025f:0.f)+(pairs || catalog?.033f:0.f);
    const float line=std::min(layout.root?.047f:.055f,(cap-fixed)/float(visible));
    const float height=fixed+line*float(visible);
    sceneButton(x,y,width,height,I::bg);
    drawRect(x+.004f,y,width*.73f,.002f,I::selected);
    drawRect(x+.004f+width*.73f,y,width*.24f,.002f,0xFFAB914Au);
    float title=left;
    if (layout.root) {
        if (const int logo=iconCache_.getLogo();logo>=0) {
            const float span=iconWidthForHeight(.027f);
            drawImage(logo,left,y+.014f,span,.027f,.98f);
            title+=span+.008f;
        } else {
            compactText("AE",left,y+.015f,w*.081f,.0225f,I::selected);
            title+=w*.092f;
        }
        compactText(pt?"Cena interativa":"Interactive scene",title,y+.014f,right-title-.023f,.023f,I::text);
        compactText("×",right,y+.013f,.020f,.023f,I::soft,2);
    } else {
        compactText("←",title,y+.015f,.019f,.020f,I::selected);
        compactText(page.title,title+.022f,y+.014f,w-.022f,.021f,I::text);
    }
    drawRect(x,y+header,width,.0013f,I::rule);
    float at=y+header+.006f;
    auto heading=[&](int group) {
        const auto name=compactHeading(group,pt);
        std::string note;
        if (group==C::Sequence) note=std::string(pt?"Parte ":"Part ")+std::to_string(menu.part)+
                                             (pt?" de ":" of ")+std::to_string(menu.parts);
        if (group==C::Standard) note="OStim";
        if (group==ae::game::SceneLayout::Rates && st.autoModeActive)
            note=st.manualRate?(pt?"Ajuste manual":"Manual override"):
                 st.adaptiveRate?(pt?"Ritmo automático":"Auto rhythm"):(pt?"Ritmo fixo":"Fixed rhythm");
        if (group==C::Pose) note=st.sceneTitle;
        const float limit=w*.55f;
        compactText(name,left,at+.003f,limit,.015f,I::soft);
        const float start=std::min(limit,iconWidthForHeight(.015f)*.75f*float(utf8Codepoints(name)))+.004f;
        const float end=note.empty()?w:w*.65f;
        if (end>start) drawRect(left+start,at+.011f,end-start,.0012f,I::rule);
        if (!note.empty()) compactText(note,right,at+.003f,w*.33f,.0148f,I::soft,2);
        at+=tag;
    };
    if (profile) heading(C::Pose);
    if (profile || pairs) {
        const float span=(w+.0045f)/float(menu.actors.size());
        for (size_t i=0;i<menu.actors.size();++i) {
            const auto& actor=menu.actors[i];
            const float start=left+span*float(i)+.004f;
            compactText(actor.name,start,at+(profile?.001f:.004f),span-.0125f,.018f,i?I::mint:I::selected);
            if (!profile) continue;
            const bool arrow=menu.actors.size()==2 && actor.known;
            // In a pair the arrow already states the facing direction. Keep
            // its own space even when a posture also carries a layer.
            auto label=actor.posture;
            if (arrow && actor.away) {
                const std::string_view facing=pt?" · de costas":" · facing away";
                if (auto atFacing=label.find(facing);atFacing!=std::string::npos)
                    label.erase(atFacing,facing.size());
            }
            compactText(label,start,at+.022f,span-(arrow?.028f:.0125f),.0165f,I::text);
            if (arrow) compactText((i==0)!=actor.away?"→":"←",start+span-.014f,at+.019f,.015f,.019f,
                                    i?I::mint:I::selected,2);
        }
        at+=profile?.047f:.033f;
        if (empty) {
            compactText(pt?"Sem animações para esta pose.":"No animations for this pose.",left,at,w,.016f,I::soft);
            at+=.025f;
        }
    } else if (catalog) {
        compactText(pt?"CRIADOR":"CREATOR",left+.006f,at+.005f,w*.28f,.0148f,I::mint);
        compactText(pt?"ANIMAÇÃO":"ANIMATION",left+.006f+w*.30f,at+.005f,w*.62f,.0148f,I::soft);
        at+=.033f;
    }
    const float top=at;
    for (int i=scroll;i<last;++i) {
        const auto& band=layout.lines[i];
        if (begins(i)) heading(band.group);
        compactBand(st,band,{left,at,w,line-gap},cursor,pt);
        at+=line;
    }
    if (visible<total)
        drawScrollbar(x+width-.005f,top,at-top,scroll,visible,total,0xCCB4BE99u);
    const float bottom=y+height-footer;
    drawRect(x,bottom,width,.0012f,I::rule);
    compactHints(st,left,bottom+.012f,w,cursor,pt);
}
