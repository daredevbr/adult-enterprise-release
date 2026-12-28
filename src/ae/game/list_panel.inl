// Part of UiOverlay. The locked input path only queues immutable sheet commands.
static constexpr int listStart=6;
static bool listPt() { return i18n::getLang()==i18n::Lang::PT; }
static const char* listTitle() { return listPt()?"Listas de animações":"Playlists"; }
static int listRows(const UiViewState& st) {
    return st.listDetail<0 ? listStart+int(st.playlists->lines.size())+1 : 3;
}
static std::string listSummary(const ae::game::lists::Sheet& s) {
    std::string out=s.playing?(s.paused?"II  ":"▶  "):"";
    out+=std::to_string(s.slot+1)+(s.dirty?" *":"");
    if (s.playing) out+="  ·  "+std::to_string(s.item+1)+"/"+std::to_string(s.lines.size());
    return out+"  ▸";
}
void submitListLocked(ae::game::lists::Command action,const std::string& id={}) {
    if (!view_.playlists) return;
    UiCommand cmd;
    cmd.type=UiCommandType::PLAYLIST;
    cmd.listCommand=action;
    cmd.strArg=id;
    cmd.fromList=view_.playlists;
    pushCommand(std::move(cmd));
}
void backListLocked() {
    if (view_.addingToList) {
        setPanelLocked(UiPanel::PLAYLIST_MENU);
        cursor_=2;
    } else if (view_.listDetail>=0) {
        cursor_=listStart+view_.listDetail;
        view_.listDetail=-1;
        clampScroll(cursor_,scroll_,listRows(view_));
    } else {
        setPanelLocked(UiPanel::SCENE_MENU);
        cursor_=view_.layout?view_.layout->item(12):int(view_.sceneRows().size())+sceneActions(view_)-3;
        clampSceneLocked();
    }
}
void handleListLocked(bool up,bool down,bool left,bool right,bool select) {
    using ae::game::lists::Op;
    if (!view_.playlists) { setPanelLocked(UiPanel::SCENE_MENU); return; }
    const auto& s=*view_.playlists;
    int count=listRows(view_);
    stepCursor(cursor_,scroll_,count,up,down);
    if (select && cursor_==count-1) { backListLocked(); return; }
    int delta=left?-1:right?1:0;
    if (view_.listDetail>=0) {
        if (cursor_==0 && delta)
            submitListLocked({Op::cycles,view_.listDetail,delta});
        if (cursor_==1 && select) {
            submitListLocked({Op::remove,view_.listDetail});
            backListLocked();
        }
        return;
    }
    if (cursor_==3 && select && !s.lines.empty()) { submitListLocked({Op::play}); return; }
    if (s.playing) {
        if (cursor_==4 && select) submitListLocked({Op::stop});
        return;
    }
    switch (cursor_) {
    case 0: if (delta || select) submitListLocked({Op::slot,0,delta}); break;
    case 1: if (select && s.canAdd) submitListLocked({Op::add}); break;
    case 2:
        if (select) {
            setPanelLocked(UiPanel::SEARCH_MENU);
            view_.addingToList=true;
        }
        break;
    case 5: if (select && s.dirty) submitListLocked({Op::save}); break;
    default:
        const int row=cursor_-listStart;
        if (size_t(row)>=s.lines.size()) break;
        if (delta && size_t(row+delta)<s.lines.size()) {
            submitListLocked({Op::move,row,delta});
            cursor_+=delta;
            clampScroll(cursor_,scroll_,count);
        } else if (select) {
            view_.listDetail=row;
            cursor_=scroll_=0;
        }
    }
}
void drawList(const UiViewState& st,int cursor,int scroll) {
    if (!st.playlists) return;
    const auto& s=*st.playlists;
    const bool pt=listPt(), detail=st.listDetail>=0;
    const auto tr=[&](const char* br,const char* en){return pt?br:en;};
    const int total=listRows(st),visible=std::min(total,kMaxVisibleRows);
    clampScroll(cursor,scroll,total);
    constexpr float x=.022f,y=.045f,w=.347f,header=.056f,rowH=.036f,footer=.032f;
    const float listY=y+header+.005f, h=header+.010f+visible*rowH+footer;
    drawFrameBox(x,y,w,h,col::kPanelBg,col::kBorder);
    const auto sub=detail?s.lines[size_t(st.listDetail)].label:
        std::to_string(s.lines.size())+" / "+std::to_string(ae::playlist::maxItems)+
        tr(" itens"," items")+(s.dirty?tr("  ·  Alterações não salvas","  ·  Unsaved changes"):"");
    drawPanelHeader(x,y,w,header,listTitle(),sub.c_str(),col::kAccentPurple);
    for (int i=0;i<visible;++i) {
        int index=i+scroll;
        float ry=listY+rowH*i;
        bool selected=index==cursor;
        if (selected) {
            drawRect(x+.006f,ry+.002f,w-.016f,rowH-.004f,0x8B5CF63Bu);
            drawRect(x+.006f,ry+.002f,.003f,rowH-.004f,col::kAccentPurple);
        }
        std::string label,value;
        auto tint=col::kTextSecondary;
        if (index==total-1) label=tr("Voltar","Back");
        else if (detail) {
            if (index==0) {
                label=tr("Ciclos por etapa","Loops per stage");
                value="◂ "+std::to_string(s.lines[size_t(st.listDetail)].cycles)+" ▸";
            } else {
                label=tr("Remover da lista","Remove from list");
                tint=col::kAccentRed;
            }
        } else if (index>=listStart) {
            const auto pos=size_t(index-listStart);
            const auto& e=s.lines[pos];
            const bool now=s.playing && s.item==pos;
            label=std::to_string(pos+1)+". "+e.label;
            if (now) tint=col::kAccentGreen;
            if (!e.available) { value=tr("Indisponível","Unavailable"); tint=col::kAccentRed; }
            else {
                value=(now?std::to_string(s.stage+1)+"/":"")+std::to_string(e.stages);
                value+=tr(e.stages==1?" etapa":" etapas",e.stages==1?" stage":" stages");
                if (e.cycles>1) value+=" ×"+std::to_string(e.cycles);
            }
        } else {
            bool enabled=!s.playing;
            switch (index) {
            case 0:
                label=tr("Lista","Playlist");
                value="◂ "+std::to_string(s.slot+1)+" / "+std::to_string(ae::playlist::slots)+" ▸";
                break;
            case 1: label=tr("Adicionar a cena atual","Add current scene"); enabled=s.canAdd; break;
            case 2: label=tr("Adicionar pela busca","Add from search"); value="▸"; break;
            case 3:
                label=!s.playing?tr("Reproduzir lista","Play playlist"):
                    s.paused?tr("Retomar lista","Resume playlist"):tr("Pausar lista","Pause playlist");
                enabled=!s.lines.empty();
                if (enabled) tint=col::kAccentGreen;
                break;
            case 4: label=tr("Parar lista","Stop playlist"); enabled=s.playing; break;
            case 5:
                label=tr("Salvar listas","Save playlists");
                if (!s.writable) value=tr("Somente na memória","In memory only");
                enabled=enabled && s.dirty && s.writable;
                break;
            }
            if (!enabled) tint=col::kTextDim;
        }
        const auto color=selected && tint==col::kTextSecondary?col::kTextPrimary:tint;
        drawText(label.c_str(),x+.014f,ry+.009f,.0135f,color,0);
        if (!value.empty()) drawText(value.c_str(),x+w-.015f,ry+.009f,.0125f,color,2);
    }
    drawScrollbar(x+w-.007f,listY,visible*rowH,scroll,visible,total);
    drawRect(x,y+h-footer,w,footer,col::kFooterBg);
    auto foot=s.playing?tr("Parar a lista mantém a cena atual","Stopping leaves the scene active"):
        detail?tr("◂ ▸  Ciclos por etapa","◂ ▸  Loops per stage"):
        tr("No item   ◂ ▸  Mover    ·    Enter  Editar","On item   ◂ ▸  Move    ·    Enter  Edit");
    drawText(foot,x+.012f,y+h-footer+.007f,.0118f,col::kTextSecondary,0);
}
