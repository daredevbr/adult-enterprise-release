// This file is part of UiOverlay. Only the script resolves an actual graph node.
// Retain presentation only. A suspended route can publish an empty menu
// between two parts. No command, page index or old Choices survives here.
struct SceneFocus {
    int action,scroll;
    ae::game::SceneLayout::At at;
    NavItemView::Kind kind{};
    NavItemView::Section section{};
    std::string label,destination;

    int locate(const UiViewState& view) const {
        using K=NavItemView;
        const auto& layout=*view.layout;
        if (action>=0) {
            const int id=layout.item(action);
            if (layout.action(id)==action) return id;
        } else {
            const auto& rows=view.sceneRows();
            int nearest=-1,named=-1;
            auto closer=[&](int id,int previous) {
                if (previous<0) return true;
                const auto a=layout.where[id],b=layout.where[previous];
                const int dy=std::abs(a.line-at.line),prev=std::abs(b.line-at.line);
                return dy==prev ? std::abs(a.col-at.col)<std::abs(b.col-at.col) : dy<prev;
            };
            for (int id=0;id<layout.nav;++id) {
                const auto& row=rows[id];
                if (row.section!=section) continue;
                const auto here=layout.where[id];
                if (section==K::Sequence) {
                    if (row.kind==kind) return id;
                    nearest=id; // At the end only the opposite direction remains.
                    continue;
                }
                if (section==K::Pose && here.col!=at.col) continue;
                if (!destination.empty() && row.destinationId==destination) return id;
                if (!label.empty() && row.label==label && closer(id,named)) named=id;
                if (closer(id,nearest)) nearest=id;
            }
            if (named>=0) return named;
            if (nearest>=0) return nearest;
        }
        // A whole section disappeared. Stay near the same visible cell,
        // never falling through to End when the new page is shorter.
        const auto& line=layout.lines[std::min(at.line,int(layout.lines.size())-1)];
        const int id=line.ids[at.col]>=0?line.ids[at.col]:line.first();
        return layout.action(id)==10?layout.item(0):id;
    }
};
std::optional<SceneFocus> sceneFocus_;

void rememberSceneLocked() {
    if (!view_.layout || !view_.layout->root) return;
    const auto& layout=*view_.layout;
    if (size_t(cursor_)>=layout.where.size()) return;
    SceneFocus focus{layout.action(cursor_),scroll_,layout.where[cursor_]};
    if (cursor_<layout.nav) {
        const auto& row=view_.sceneRows()[cursor_];
        focus.kind=row.kind;
        focus.section=row.section;
        focus.label=row.label;
        focus.destination=row.destinationId;
    }
    sceneFocus_=std::move(focus);
}

void restoreSceneLocked() {
    if (!sceneFocus_ || !view_.layout || !view_.layout->root) return;
    cursor_=sceneFocus_->locate(view_);
    scroll_=sceneFocus_->scroll;
    view_.layout->clamp(cursor_,scroll_);
    sceneFocus_.reset();
}

void partCommandLocked(const NavItemView& choice) {
    UiCommand cmd{UiCommandType::SCENE_PART,choice.value};
    cmd.fromChoices=view_.choices;
    cmd.strArg=choice.destinationId;
    pushCommand(std::move(cmd));
}
void leaveToolsLocked() {
    const int target=view_.tools.section;
    setPanelLocked(UiPanel::SCENE_MENU);
    if (view_.layout) cursor_=view_.layout->item(target);
    clampSceneLocked();
}
void openToolsLocked(int section,int tab=0) {
    if (!view_.studio.serial || !view_.choices) return;
    setPanelLocked(UiPanel::STUDIO_MENU);
    view_.tools={section,tab,0,0};
}
bool compactShortcutLocked(DWORD vk) {
    using K=NavItemView;
    if (vk=='H') {
        panel_=view_.hudVisible?UiPanel::HUD_ONLY:UiPanel::NONE;
        updateHighlightedActorLocked();
        return true;
    }
    if (vk=='F' || vk==VK_GAMEPAD_X) {
        if (!view_.choices->favoritePage) return true;
        UiCommand cmd{UiCommandType::FAVORITE_TOGGLE};
        cmd.fromChoices=view_.choices;
        const auto& rows=view_.sceneRows();
        if (view_.choicePage && size_t(cursor_)<rows.size()) {
            const auto& row=rows[cursor_];
            if (row.kind==K::Direct && row.section==K::Installed) cmd.strArg=row.destinationId;
            if (row.kind==K::FavoritePlay || row.kind==K::FavoriteRemove ||
                (row.kind==K::Unavailable && row.starred)) {
                cmd.type=UiCommandType::FAVORITE_REMOVE;
                cmd.intArg=row.value;
            }
        }
        pushCommand(std::move(cmd));
        return true;
    }
    if (vk==VK_GAMEPAD_LEFT_TRIGGER || vk==VK_GAMEPAD_RIGHT_TRIGGER) {
        if (view_.bindings.triggers())
            pushCommand({UiCommandType::SPEED_DELTA,vk==VK_GAMEPAD_LEFT_TRIGGER?-1:1});
        return true;
    }
    if (!view_.choicePage) {
        bool prev=vk=='Q' || vk==VK_GAMEPAD_LEFT_SHOULDER;
        bool next=vk=='E' || vk==VK_GAMEPAD_RIGHT_SHOULDER;
        if (prev || next) {
            const int action=view_.layout->action(cursor_);
            if (action==0 || action==11) {
                pushCommand({action==0?UiCommandType::SPEED_DELTA:UiCommandType::METER_ADJUST,prev?-1:1});
                return true;
            }
            if (vk!='Q' && vk!='E' && view_.bindings.bumpers()) {
                pushCommand({UiCommandType::SPEED_DELTA,prev?-1:1});
                return true;
            }
            for (const auto& item:view_.sceneRows()) if (item.kind==(prev?K::Previous:K::Next)) {
                partCommandLocked(item);
                return true;
            }
            // A D-pad hold can be reserved for ending the scene.
            // Shoulders can still reach the other column outside a series.
            if (vk!='Q' && vk!='E' && view_.choices->parts<=1)
                view_.layout->move(cursor_,scroll_,prev?-1:1,0);
            return true;
        }
        if (view_.studio.serial) {
            if (vk=='C' || vk=='I' || vk==VK_OEM_2) {
                openToolsLocked(vk=='C'?5:vk=='I'?1:GetAsyncKeyState(VK_SHIFT)&0x8000?15:6);
                return true;
            }
            if (vk=='J' || vk==VK_GAMEPAD_Y) {
                openToolsLocked(5,3);
                if (!view_.studio.paused) queueStudioLocked(ae::game::studio::Pause,1);
                return true;
            }
        }
    }
    return false;
}
bool compactMoveLocked(bool up,bool down,bool left,bool right,bool select) {
    const auto& layout=*view_.layout;
    layout.clamp(cursor_,scroll_);
    if (select) return false;
    if (up || down) {
        layout.move(cursor_,scroll_,0,up?-1:1);
        return true;
    }
    if (!left && !right) return true;
    int original=cursor_;
    layout.move(cursor_,scroll_,left?-1:1,0);
    if (cursor_!=original) return true;
    if (view_.choicePage) {
        if (left) backChoiceLocked();
        return true;
    }
    // Expose subpanels on the outer edge. Never activate a button simply
    // because it received focus from the neighbouring column.
    return false;
}
