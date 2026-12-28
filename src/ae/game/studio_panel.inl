// UiOverlay owns visibility. The script alone changes camera, pose and lights.
bool cleanView_{};
static const char* studioTitle() { return listPt()?"Estúdio de cena":"Scene studio"; }
void handleStudioLocked(bool up,bool down,bool left,bool right,bool select,bool back) {
    namespace photo=ae::game::studio;
    if (cleanView_) {
        if (select || back) cleanView_=false;
        return;
    }
    stepCursor(cursor_,scroll_,photo::Count,up,down);
    if (back || (select && cursor_==photo::Back)) {
        setPanelLocked(UiPanel::SCENE_MENU);
        cursor_=int(view_.sceneRows().size())+(view_.scopedCatalog ? 9 : 10);
        clampSceneLocked();
        return;
    }
    if (cursor_==photo::Hide) { if (select) cleanView_=true; return; }
    if (!left && !right && !select) return;
    if (cursor_==photo::Pause && !select) return;
    auto preview=view_.studio;
    if (!preview.adjust(preview.serial,cursor_,left?-1:1,view_.actorCount)) return;
    UiCommand cmd{UiCommandType::STUDIO,cursor_,left?-1:1};
    cmd.studioSerial=preview.serial;
    pushCommand(std::move(cmd));
}
void drawStudio(const UiViewState& st,int cursor) {
    namespace photo=ae::game::studio;
    static_assert(photo::Count<=kMaxVisibleRows);
    const auto& s=st.studio;
    const auto txt=[](const char* br,const char* en){return listPt()?br:en;};
    constexpr float x=.022f,y=.045f,w=.331f,header=.056f,dy=.033f,footer=.034f;
    constexpr float h=header+.01f+int(photo::Count)*dy+footer;
    drawFrameBox(x,y,w,h,col::kPanelBg,col::kBorder);
    const auto sub=s.paused ? txt("Foto em pausa · Voltar retoma a cena","Photo paused · Back resumes the scene") :
                              txt("Ajustes só para esta cena","Settings for this scene only");
    drawPanelHeader(x,y,w,header,studioTitle(),sub,col::kAccentPurple);
    int i=0;
    auto row=[&](const char* name,std::string value={},bool enabled=true) {
        const auto ry=y+header+.005f+i*dy;
        const bool selected=cursor==i++;
        if (selected) {
            drawRect(x+.006f,ry+.002f,w-.012f,dy-.004f,0x8B5CF63Bu);
            drawRect(x+.006f,ry+.002f,.003f,dy-.004f,col::kAccentPurple);
        }
        auto tint=!enabled ? col::kTextDim : selected ? col::kTextPrimary : col::kTextSecondary;
        drawText(name,x+.014f,ry+.008f,.0135f,tint,0);
        if (!value.empty()) drawText(value.c_str(),x+w-.013f,ry+.008f,.0125f,tint,2);
    };
    const bool orbit=s.lens==photo::Lens::Orbit,custom=s.lens!=photo::Lens::Normal;
    row(s.paused?txt("Retomar cena","Resume scene"):txt("Pausar para foto","Pause for photo"));
    row(txt("Prévia da pose","Pose preview"),std::to_string(s.frames)+txt(" quadros"," frames"),s.paused);
    row(txt("Câmera","Camera"),orbit?txt("Órbita","Orbit"):custom?txt("Livre","Free"):"Normal");
    row(txt("Enquadrar","Frame"),s.subject?txt("Pessoa ","Actor ")+std::to_string(s.subject):txt("Centro","Center"),orbit);
    row(txt("Campo de visão","Field of view"),custom?std::to_string(int(s.fov))+"°":"—",custom);
    row(txt("Inclinação","Roll"),custom?std::to_string(int(s.roll))+"°":"—",custom);
    const char* looks[]={txt("Desligada","Off"),txt("Natural","Neutral"),txt("Pôr do sol","Sunset"),
                         "Neon",txt("Luar","Moonlight")};
    row(txt("Iluminação","Lighting"),s.lighting?looks[std::clamp(s.palette,0,4)]:txt("Indisponível","Unavailable"),s.lighting);
    row(txt("Intensidade","Intensity"),std::to_string(s.power)+"%",s.lighting && s.palette);
    row(txt("Direção","Direction"),std::to_string(s.direction)+"°",s.lighting && s.palette);
    row(txt("Altura da luz","Light height"),std::to_string(s.height*10)+" cm",s.lighting && s.palette);
    row(txt("Ocultar interface do AE","Hide AE interface"),txt("B / Esc para exibir","B / Esc to show"));
    row(txt("Voltar","Back"));
    drawRect(x,y+h-footer,w,footer,col::kFooterBg);
    auto hint=cursor==photo::Frame ? txt("Ao retomar, a prévia é descartada","Resume at the original pause point") :
        txt("◂ ▸  Ajustar     ·     A / Enter  Escolher","◂ ▸  Adjust     ·     A / Enter  Select");
    drawText(hint,x+.013f,y+h-footer+.008f,.0118f,col::kTextSecondary,0);
}
