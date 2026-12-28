// Script-only coordinator. VISE owns the localized A/X group. The keyboard handler
// only queues a request. Physical pad state also covers SDL pads on the supported ViceHook.
struct ActivityControls {
    using U32=uint32_t;
    using Controls=ae::runtime::Controls;
    using Input=ae::runtime::Input;
    Controls controls{};



    ae::runtime::Release release;
    U32 group{};
    void* groupContext{};
    bool interrupted{};
    bool cancel{},pt{};
    bool ending{}; // Explicit "End scene" menu choice, never a key event.
    enum class KeyEdge : U32 { None, Press, Suppress };
    struct Shortcut { U32 revision; KeyEdge edge; };
    // Only one commission can own keyboard input. Preserve a short tap between
    // frames, without accepting a key pressed before release or in a submenu.
    inline static std::atomic<Shortcut> endEdge{Shortcut{0,KeyEdge::None}};
    // The keyboard callback must never read the script-owned configuration.
    inline static std::atomic<U32> endDirection{Input::Left};
    static void bindEnd(U32 button) {
        endDirection.store(Input::direction(button),std::memory_order_release);
    }
    static bool reservedEndKey(DWORD key) {
        switch (endDirection.load(std::memory_order_acquire)) {
        case Input::Left:  return key==VK_GAMEPAD_DPAD_LEFT;
        case Input::Right: return key==VK_GAMEPAD_DPAD_RIGHT;
        case Input::Down:  return key==VK_GAMEPAD_DPAD_DOWN;
        default: return false;
        }
    }
    // The script is the only writer of the revision. A callback that was
    // checking the foreground during revocation must not arm the next owner.
    static void forgetKey() { endEdge.store({endEdge.load().revision+1,KeyEdge::None}); }
    static void keyEvent(DWORD key,bool repeat,bool up) {
        if (!key || repeat || up || key!=g_keys.endScene.load(std::memory_order_relaxed)) return;
        auto before=endEdge.load();
        const auto event=desktopFocused() && mainPanel(false) ? KeyEdge::Press : KeyEdge::Suppress;
        endEdge.compare_exchange_strong(before,{before.revision,event});
    }
    uint64_t retry{};

    static bool mainPanel(bool pad=true) {
        const auto panel=g_ui.currentPanel();
        if (panel!=ui::UiPanel::SCENE_MENU)
            return panel==ui::UiPanel::NONE || panel==ui::UiPanel::HUD_ONLY;
        return !pad || g_ui.sceneRoot();
    }
    void discardHold() {

        if (controls.holding) g_ui.extraLeft(false,false,static_cast<uint16_t>(controls.lastEnd));

        controls.clear();
    }
    void close() {
        forgetKey();
        discardHold();
        vise_gameui_api_v1 ui{};
        if (group && ae::game::Generation::interfaceForPrompts(ui) && ui.ctx==groupContext)
            ui.group_close(ui.ctx,group);
        *this={};
    }
    static bool desktopFocused() {



        DWORD pid=0;
        return GetWindowThreadProcessId(GetForegroundWindow(),&pid)!=0 && pid==GetCurrentProcessId();

    }
    static bool focused() {



        return desktopFocused() && vh::invoke<float>(ae::game::ids::GET_FRAME_TIME)>0;

    }
    static bool down(U32 button) {
        return vh::invoke<BOOL>(ae::game::ids::IS_CONTROL_PRESSED,0,button)!=FALSE;
    }
    static bool endKey() {



        const auto vk=g_keys.endScene.load(std::memory_order_relaxed);
        return vk && (GetAsyncKeyState(int(vk))&0x8000);

    }
    static void shield(U32 buttons) {
        using namespace ae::game::ids;
        auto block=[](const char* name) {
            for (int groupIndex:{0,2}) vh::invoke<void>(DISABLE_CONTROL_ACTION,groupIndex,joaat(name),TRUE);
        };
        if (buttons&Input::Left) {
            block("INPUT_PHONE"); block("INPUT_CELLPHONE_LEFT");
            block("INPUT_GAME_MENU_LEFT"); block("INPUT_FRONTEND_LEFT");
        }
        if (buttons&Input::Right) {
            block("INPUT_PHONE"); block("INPUT_CELLPHONE_RIGHT");
            block("INPUT_GAME_MENU_RIGHT"); block("INPUT_FRONTEND_RIGHT");
        }
        if (buttons&Input::Down) {
            block("INPUT_PHONE"); block("INPUT_CELLPHONE_DOWN");
            block("INPUT_GAME_MENU_DOWN"); block("INPUT_FRONTEND_DOWN");
        }
        if (buttons&Input::A) {
            block("INPUT_CELLPHONE_SELECT"); block("INPUT_GAME_MENU_ACCEPT"); block("INPUT_FRONTEND_ACCEPT");
        }
        if (buttons&Input::B) {
            block("INPUT_CELLPHONE_CANCEL"); block("INPUT_GAME_MENU_CANCEL"); block("INPUT_FRONTEND_CANCEL");
        }
        if (buttons&Input::X) {
            block("INPUT_CELLPHONE_OPTION"); block("INPUT_GAME_MENU_OPTION"); block("INPUT_FRONTEND_X");
        }
    }
    bool released(const ae::runtime::Environment& env) {
        if (!release.buttons && !release.key) return true;
        Input f{};
        f.focus=env.focused;
        if (f.focus) {
            VhPad pad{};
            if (getPadState(&pad)) f.buttons=pad.buttons;
            f.keyDown=endKey();

            if (down(0x5181713D)) f.buttons|=Input::A;
            if (down(0xE3BF959B)) f.buttons|=Input::X;

        }
        auto ready=release.ready(f,env.now);
        if (release.buttons) shield(release.buttons);
        return ready;
    }
    static bool available() {
        vise_gameui_api_v1 ui{};
        return ae::game::Generation::interfaceForPrompts(ui) &&
               nativeExists(ae::game::ids::GET_FRAME_TIME) && nativeExists(ae::game::ids::IS_CONTROL_PRESSED) &&
               nativeExists(ae::game::ids::DISABLE_CONTROL_ACTION);
    }
    U32 prompt(const ae::runtime::Plan& plan,uint64_t activeMs) {
        vise_gameui_api_v1 ui{};
        if (!ae::game::Generation::interfaceForPrompts(ui)) {
            interrupted=true;
            return 0;
        }
        // IDs are scoped to the current GameUI. A choice queued during loss of
        // service must never be applied on recovery, even with the same context.
        if (group && groupContext!=ui.ctx) { group=0; retry=0; }
        groupContext=ui.ctx;
        const auto& r=plan.req;
        const bool localPt=plan.language==AE_LANG_PT || (!plan.language && i18n::getLang()==i18n::Lang::PT);
        const bool before=r.kind==AE_SEATED && activeMs<r.holdAfterMs;
        if (group && (interrupted || cancel!=before || pt!=localPt)) {
            ui.group_close(ui.ctx,group);
            group=0; retry=0;
        }
        interrupted=false;
        const auto now=GetTickCount64();
        if (!group && now>=retry) {
            auto labels=ae::runtime::labels(r.kind,localPt,r.holdAfterMs,activeMs);
            if (r.kind==AE_PAIR_DANCE && plan.steps.size()<2) labels.second=nullptr;
            const char* list[]{labels.first,labels.second};
            if (ui.group_show(ui.ctx,"",list,labels.second?2u:1u,&group)!=VISE_OK) {
                group=0;
                retry=now+300;
            }
            pt=localPt;
            cancel=before;
        } else if (group) {
            int32_t index{};
            if (ui.group_poll(ui.ctx,group,&index)!=VISE_OK) {
                ui.group_close(ui.ctx,group); group=0; retry=now+300;
            } else if (index>0) {
                group=0;
                return U32(index);
            }
        }
        return 0;
    }
    Controls::Action sample(const ae::runtime::Plan& plan,const AeStatus& s,bool focus,bool confirmed) {
        if (!focus || !confirmed) { close(); return Controls::None; }
        auto kind=plan.req.kind;
        VhPad pad{};
        Input f{};
        f.focus=focus;
        f.pad=getPadState(&pad)!=FALSE;
        f.buttons=pad.buttons;
        f.trigger=pad.leftTrigger>30 || pad.rightTrigger>30;
        f.main=kind!=AE_EXTRA || mainPanel(false);
        if (kind==AE_EXTRA) {

            // A subpage keeps its navigation. Keyboard End retains its earlier scope.
            f.endButton=g_cfg.bindings.endButton();
            bindEnd(f.endButton);
            if (!mainPanel()) f.endButton=0;




            f.ticket=s.ticket;
            f.generation=s.generation;
            f.panel=static_cast<U32>(g_ui.currentPanel());
            if (f.main) {
                for (int groupIndex:{0,2})
                    vh::invoke<void>(ae::game::ids::DISABLE_CONTROL_ACTION,groupIndex,joaat("INPUT_PHONE"),TRUE);
            }
            f.time=vh::invoke<U32>(ae::game::ids::_GET_GAME_TIMER_NON_SCALED_CLIPPED);

            const auto edge=endEdge.exchange({endEdge.load().revision,KeyEdge::None}).edge;
            if (edge==KeyEdge::Suppress) controls.keyboard=false;
            f.keyDown=endKey() || edge==KeyEdge::Press;
















        } else {



            f.choice=prompt(plan,s.activeMs);
            if (down(0x5181713D)) f.buttons|=Input::A;
            if (down(0xE3BF959B)) f.buttons|=Input::X;

        }
        release.remember(f);
        if (std::exchange(ending,false) && f.main) {
            discardHold();
            return Controls::Stop;
        }

        const bool wasHolding=controls.holding;
        const auto priorDirection=controls.lastEnd;
        const bool tap=wasHolding && controls.sameExtra(f) && f.main && f.pad &&
                       !f.keyDown && !f.trigger && !f.buttons &&
                       f.time-controls.last<=250 && f.time-controls.started<1000;

        auto action=controls.sample(kind,f);

        if (kind==AE_EXTRA && controls.holding!=wasHolding)
            g_ui.extraLeft(controls.holding,tap && action==Controls::None,
                           static_cast<uint16_t>(controls.holding?f.endButton:priorDirection));

        if (action==Controls::Next && kind==AE_PAIR_DANCE && plan.steps.size()<2) return Controls::None;
        return action;
    }
};
