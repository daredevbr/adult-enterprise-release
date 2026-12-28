// Part of UiOverlay. Every tools view is a sibling reached from the scene.
// A tab changes the visible slice of a screen, never the back stack.
#include "tools_rows.inl"

static constexpr int toolLines=15;
static void clampTools(int& cursor,int& first,int n) {
    cursor=std::clamp(cursor,0,std::max(0,n-1));
    first=std::clamp(first,std::max(0,cursor-toolLines+1),std::min(cursor,std::max(0,n-toolLines)));
}
// Called before replacing the view. Restoring defaults can put Strength
// back above Reset. Never let that move the selection to another command.
void restoreVoiceFocusLocked(const UiViewState& next) {
    const auto& t=view_.tools;
    if (t.section!=14 || t.tab!=4 || view_.voices.enabled==next.voices.enabled ||
        !view_.studio.serial || view_.studio.serial!=next.studio.serial ||
        view_.actorCount!=next.actorCount) return;
    const auto previous=toolSheet(view_,pads_);
    if (size_t(cursor_)>=previous.rows.size()) return;
    const auto& row=previous.rows[cursor_];
    const int delta=next.voices.enabled?1:-1;
    // Removing the focused slider returns to the toggle immediately above.
    if (row.kind==Tool::Back || (row.kind==Tool::Voice && row.key>=3)) cursor_+=delta;
    clampTools(cursor_,scroll_,int(previous.rows.size())+delta);
}
void queueToolLocked(UiCommandType kind,int key,int direction,int index=0) {
    UiCommand cmd{kind,key,direction};
    cmd.intValue=index;
    cmd.intValue2=view_.tools.step;
    if (kind==UiCommandType::VOICE) cmd.voiceRevision=view_.voices.revision;
    cmd.studioSerial=view_.studio.serial;
    cmd.studioSource=view_.choices;
    pushCommand(std::move(cmd));
}
void queueStudioLocked(int key,int direction,int index=0) {
    queueToolLocked(UiCommandType::STUDIO,key,direction,index);
}
void photoPageLocked() {
    auto& t=view_.tools;
    t.tab=3; cursor_=scroll_=0;
    if (!view_.studio.paused) queueStudioLocked(ae::game::studio::Freeze,1);
}
bool studioShortcutLocked(DWORD vk) {
    namespace cam=ae::game::studio;
    auto& t=view_.tools;
    const bool photo=t.section==5 && t.tab==3;
    if (cleanView_) {
        if (vk=='H' || vk==VK_RETURN || vk==VK_GAMEPAD_A || vk==VK_ESCAPE ||
            vk==VK_BACK || vk==VK_GAMEPAD_B) cleanView_=false;
        return true;
    }
    const bool prev=vk=='Q' || vk==VK_GAMEPAD_LEFT_SHOULDER;
    const bool next=vk=='E' || vk==VK_GAMEPAD_RIGHT_SHOULDER;
    if (prev || next) {
        const int n=int(toolSheet(view_,pads_).tabs.size());
        if (n<=1) return true;
        if (photo) queueStudioLocked(cam::Unpause,1);
        t.tab=cam::wrap(t.tab,prev?-1:1,n);
        cursor_=scroll_=0;
        if (t.section==5 && t.tab==3) photoPageLocked();
        return true;
    }
    if (t.section==5 && (vk=='J' || vk==VK_GAMEPAD_Y)) {
        if (photo) queueStudioLocked(cam::Pause,1);
        else photoPageLocked();
        return true;
    }
    if (!photo) return false;
    if (vk=='H') { cleanView_=true; return true; }
    const bool backward=vk==VK_OEM_COMMA || vk==VK_GAMEPAD_LEFT_TRIGGER;
    if (backward || vk==VK_OEM_PERIOD || vk==VK_GAMEPAD_RIGHT_TRIGGER) {
        if (view_.studio.paused) queueStudioLocked(cam::Frame,backward?-1:1);
        return true;
    }
    return false;
}

void handleToolsLocked(bool up,bool down,bool left,bool right,bool select,bool back) {
    namespace cam=ae::game::studio;
    if (cleanView_) { if (back || select) cleanView_=false; return; }
    if (back) { leaveToolsLocked(); return; }
    auto& t=view_.tools;
    const auto sheet=toolSheet(view_,pads_);
    const int count=int(sheet.rows.size());
    clampTools(cursor_,scroll_,count);
    if (up || down) {
        cursor_=cam::wrap(cursor_,up?-1:1,count);
        clampTools(cursor_,scroll_,count);
        return;
    }
    const auto& row=sheet.rows[cursor_];
    if (!select && ((!left && !right) || row.action)) return;
    const int dir=left?-1:1;
    switch (row.kind) {
    case Tool::Actor:
        t.actor=cam::wrap(t.actor,dir,std::clamp(view_.actorCount,1,16)+int(t.section==6));
        break;
    case Tool::Step: t.step=cam::wrap(t.step,dir,6); break;
    case Tool::Channel: t.channel=cam::wrap(t.channel,dir,4); break;
    case Tool::Camera: queueStudioLocked(row.key,dir,row.index); break;
    case Tool::Wardrobe: queueToolLocked(UiCommandType::ENSEMBLE,row.key,row.index,t.actor); break;
    case Tool::Place: queueToolLocked(UiCommandType::PLACEMENT,row.key,dir,row.index); break;
    case Tool::Effect: queueToolLocked(UiCommandType::EFFECTS,row.key,dir); break;
    case Tool::Voice: queueToolLocked(UiCommandType::VOICE,row.key,dir,t.actor); break;
    case Tool::Bind: queueToolLocked(UiCommandType::BIND,row.key,dir); break;
    case Tool::Pad: adjustPadLocked(row.key,dir); break;
    case Tool::Capture: photoPageLocked(); break;
    case Tool::Hide: cleanView_=true; break;
    case Tool::Back: leaveToolsLocked(); break;
    default: break;
    }
}
void drawTools(const UiViewState& st,int cursor,int scroll) {
    using I=CompactInk;
    const auto sheet=toolSheet(st,getPads());
    const int n=int(sheet.rows.size());
    clampTools(cursor,scroll,n);
    const bool pt=st.choices?st.choices->portuguese:listPt();
    const auto& t=st.tools;
    const int shown=std::min(n,toolLines);
    const float w=std::clamp(iconWidthForHeight(.55f),.285f,.405f);
    const float x=.019f,y=.026f,pad=.009f,dy=.0435f;
    const float left=x+pad,inner=w-2*pad;
    float top=y+.075f;
    if (!sheet.tabs.empty()) top+=.048f;
    const bool voices=t.section==14 && t.tab==4;
    const bool buttons=t.section==15 && t.tab==2;
    // The two voice captions are visual headings, never cursor positions.
    constexpr float heading=.030f;
    const float end=top+dy*shown+(voices?2*heading:0.f);
    sceneButton(x,y,w,end-y+.061f,I::bg);
    compactText(pt?"ESTÚDIO":"STUDIO",left,y+.012f,w*.36f,.0148f,I::mint);
    compactText(sheet.title,left,y+.032f,w*.77f,.025f,I::text);
    const std::string page=std::to_string(cursor+1)+" / "+std::to_string(n);
    compactText(page,x+w-pad,y+.038f,w*.20f,.015f,I::soft,2);
    if (!sheet.tabs.empty()) {
        float bx=left;
        for (int i=0;i<int(sheet.tabs.size());++i) {
            // Five equal columns clip "Som e rosto" at the minimum text size.
            constexpr float effectWidths[]={.18f,.16f,.21f,.27f,.18f};
            const float width=sheet.tabs.size()==std::size(effectWidths)
                ? inner*effectWidths[i] : inner/float(sheet.tabs.size());
            const bool active=i==t.tab;
            sceneButton(bx,top-.048f,width-.003f,.036f,active?I::mint:I::cell);
            compactText(sheet.tabs[i],bx+width*.5f-.0015f,top-.039f,width-.007f,.016f,active?I::ink:I::text,1);
            bx+=width;
        }
    }
    for (int i=scroll;i<scroll+shown;++i) {
        const auto& r=sheet.rows[i];
        const bool sync=r.kind==Tool::Voice && r.key==2;
        if (voices && (!i || sync)) {
            compactText(sync?(pt?"ROSTO":"FACE"):(pt?"VOZ INDIVIDUAL":"INDIVIDUAL VOICE"),
                        left,top+i*dy+.005f,inner,.0145f,I::soft);
            top+=heading;
        }
        const float by=top+(i-scroll)*dy;
        bool selected=i==cursor;
        sceneButton(left,by,inner,dy-.003f,selected?I::selected:I::cell);
        const auto textColor=selected?I::ink:I::text;
        const float valueWidth=r.value.empty()?0.f:inner*(
            r.kind==Tool::Voice && r.key==0?.65f:t.section==15 && !t.tab?.47f:.37f);
        compactText(r.label,left+.007f,by+.0108f,inner-.014f-valueWidth,.018f,textColor);
        if (sync) {
            const bool enabled=st.voices.enabled;
            const float right=left+inner-.030f,mid=by+(dy-.003f)*.5f;
            sceneButton(right,mid-.009f,.023f,.018f,enabled?I::mint:0x61617DFFu);
            sceneButton(right+(enabled?.013f:.002f),mid-.006f,.008f,.012f,enabled?I::ink:I::text);
        } else if (valueWidth>0) {
            std::string value=r.value;
            if (selected && !r.action && r.kind!=Tool::Info) value="< "+value+" >";
            compactText(value,left+inner-.007f,by+.0118f,valueWidth-.004f,.0165f,
                        selected?I::ink:r.kind==Tool::Info?I::soft:I::mint,2);
        }
    }
    if (n>shown) {
        const auto height=dy*shown;
        drawRect(x+w-.0055f,top,.002f,height,I::rule);
        drawRect(x+w-.0055f,top+height*scroll/n,.002f,height*shown/n,I::mint);
    }
    const bool photo=t.section==5 && t.tab==3;
    std::string note=photo?(pt?"0,05 s por passo · Voltar retoma a cena":"0.05 s steps · Back resumes the scene"):
        voices?(pt?"Geral segue o volume de vozes em Som e rosto":"Master uses the voice volume in Sound/face"):
        t.section==1?(pt?"Conjuntos desta cena, por pessoa":"Outfits for this scene, per actor"):
        t.section==6?(pt?"Ajustes válidos só nesta cena":"Adjustments apply to this scene only"):
        t.section==5 && t.tab==2?(pt?"Automática em interiores ou à noite":"Auto indoors or at night"):
        (pt?"Setas para ajustar · A / Enter para escolher":"Arrows to adjust · A / Enter to select");
    if (buttons) {
        note=st.effects.extra?(pt?"Extra do WI":"WI Extra"):(pt?"Cena livre":"Free scene");
        note+=pt?" · Encerrar pelo menu":" · End from the menu";
        if (st.bindings.endButton()) {
            note+=pt?" ou com ":" or with ";
            note+=st.bindings.value(ae::game::bindings::End,pt);
        }
    }
    compactText(note,left,end+.006f,inner,.0145f,I::soft);
    if (!sheet.tabs.empty()) compactText(pt?"Q / E · LB / RB  Abas":"Q / E · LB / RB  Tabs",left,end+.030f,inner*.64f,.0146f,I::mint);
    compactText(pt?"B / Esc  Voltar":"B / Esc  Back",left+inner,end+.030f,inner*.35f,.0146f,I::text,2);
}
