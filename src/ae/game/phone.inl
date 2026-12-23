// SPDX-License-Identifier: GPL-3.0-only
// VISE phone lifecycle and navigation adapted from Work Issues 0.4.0.
// Adult Enterprise, 2026-12-23. One registry and one owner for all clients.
// Runs on scriptMain. Never retain the VISE table or touch GameUI from DllMain.
struct OnlygramPhone {
    using UI=vise_gameui_api_v1;
    using State=vise_gameui_phone_state_v1;
    using U32=uint32_t;
    using Id=uint64_t;
    struct Tile {
        Id picture{},retry{};
        U32 id{},revision{};
        std::string label;
    };
    std::array<Tile,ae::og::capacity+1> tiles{}; // index 0 is the common inbox
    void* context{};
    Id generation{};
    U32 token{};
    bool pad=true;
    int paging{};
    ae::phone::Canvas canvas;















    static bool legacy() {
        auto wi=GetModuleHandleW(L"WorkIssues.asi");
        return wi && !GetProcAddress(wi,"WorkIssuesOnlygramV1");
    }
    static bool compatible(const UI& ui) {
        return ui.available && ui.ctx && ui.version==VISE_GAMEUI_API_VERSION &&
            ui.size>=offsetof(UI,phone_overlay_set)+sizeof(ui.phone_overlay_set) &&
            ui.picture_rgba && ui.picture_release && ui.phone_app_add &&
            ui.phone_app_remove && ui.phone_app_poll && ui.phone_is_open &&
            ui.phone_screen_state && ui.phone_overlay_set;
    }
    static bool query(UI& ui) {
        auto get=ae::game::Generation::resolve();
        return get && get(&ui,sizeof(ui)) && compatible(ui);
    }
    static float aspect() {
        RECT rect{};
        if (ActivityControls::desktopFocused() && GetClientRect(GetForegroundWindow(),&rect) &&
            rect.right>0 && rect.bottom>0) return float(rect.right)/float(rect.bottom);
        return 16.f/9.f;
    }
    void render(const ae::og::Router& router,int turn) {
        const auto dll=GetModuleHandleW(L"ViceHook.dll");
        const auto measure=dll?std::bit_cast<ae::phone::Width>(GetProcAddress(dll,"getTextWidth")):nullptr;
        canvas.prepare(ae::phone::screen(router),!router.owner,pad,aspect(),measure,turn);
        const float h=canvas.height,w=canvas.width;
        drawRect(0,0,1,1,0x040F20C9);
        for (const auto& p:canvas.commands) {
            const float x=(1.f-w)*.5f+p.x*w,y=(1.f-h)*.5f+p.y*h;
            if (p.text.empty()) drawRect(x,y,p.w*w,p.h*h,p.color);
            else drawText(p.text.c_str(),x,y,p.h*h,p.color,p.align);
        }
    }
    struct Keys { U32 action{}; int turn{}; };
    Keys keys() {
        VhPad p{};
        const bool connected=getPadState(&p)!=FALSE;
        if (!connected) { p={}; pad=false; }
        const auto down=[](int key) {




            return (GetAsyncKeyState(key)&0x8000)!=0;

        };
        const bool desktop=ActivityControls::desktopFocused();
        auto key=[&](int vk){ return desktop && down(vk); };
        const bool back=key(VK_BACK)||key(VK_ESCAPE)||key(VK_RBUTTON);
        const bool accept=key(VK_RETURN)||key(VK_SPACE);
        const bool tab=key(VK_TAB),up=key(VK_UP),below=key(VK_DOWN);
        const bool prev=key(VK_PRIOR),next=key(VK_NEXT);
        const auto bits=p.buttons;
        if (back || accept || tab || up || below || prev || next) pad=false;
        else if (bits || p.thumbLY>17000 || p.thumbLY<-17000) pad=true;
        if (back || bits&0x2000) return {AE_OG_BACK};
        if (tab || bits&0x4000) return {AE_OG_LANGUAGE};
        if (accept || bits&0x1000) return {AE_OG_ACCEPT};
        if (up || bits&1 || p.thumbLY>17000) return {AE_OG_UP};
        if (below || bits&2 || p.thumbLY<-17000) return {AE_OG_DOWN};
        if (prev || bits&0x100) return {0,-1};
        if (next || bits&0x200) return {0,1};
        return {};
    }
    static void capture() {
        blockGameInput(VH_BLOCK_KEYBOARD|VH_BLOCK_PAD_NAV|4u);
        static const char* const actions[]{
            "INPUT_GAME_MENU_UP","INPUT_GAME_MENU_DOWN","INPUT_GAME_MENU_LEFT","INPUT_GAME_MENU_RIGHT",
            "INPUT_GAME_MENU_ACCEPT","INPUT_GAME_MENU_CANCEL","INPUT_GAME_MENU_OPTION",
            "INPUT_FRONTEND_UP","INPUT_FRONTEND_DOWN","INPUT_FRONTEND_LEFT","INPUT_FRONTEND_RIGHT",
            "INPUT_FRONTEND_ACCEPT","INPUT_FRONTEND_CANCEL","INPUT_FRONTEND_X","INPUT_FRONTEND_Y",
            "INPUT_FRONTEND_LB","INPUT_FRONTEND_RB","INPUT_CELLPHONE_UP","INPUT_CELLPHONE_DOWN",
            "INPUT_CELLPHONE_LEFT","INPUT_CELLPHONE_RIGHT","INPUT_CELLPHONE_SELECT","INPUT_CELLPHONE_CANCEL",
            "INPUT_CELLPHONE_OPTION","INPUT_CELLPHONE_EXTRA_OPTION","INPUT_CELLPHONE_SCROLL_FORWARD",
            "INPUT_CELLPHONE_SCROLL_BACKWARD","INPUT_PHONE"
        };
        for (auto name:actions) for (int group:{0,2})
            vh::invoke<void>(ae::game::ids::DISABLE_CONTROL_ACTION,group,joaat(name),TRUE);
    }
    void remove(UI& ui,Tile& t) {
        if (t.id) ui.phone_app_remove(ui.ctx,t.id);
        if (t.picture) ui.picture_release(ui.ctx,t.picture);
        t={};
    }
    void release(UI& ui) {
        if (token) ui.phone_overlay_set(ui.ctx,token,0,"");
        token=0;
        paging=0;
        canvas={};
    }
    void reset(UI& ui) {
        if (context==ui.ctx) {
            release(ui);
            for (auto it=tiles.rbegin();it!=tiles.rend();++it) remove(ui,*it);
        }
        *this={};
    }
    void sync(UI& ui,const ae::og::Router& r,bool open,Id now) {
        const bool any=std::any_of(r.slots.begin(),r.slots.end(),[](const auto& s){return s.visible();});
        for (U32 i=0;i<tiles.size();++i) {
            const auto* e=i?&r.slots[i-1]:nullptr;
            const bool wanted=e?e->enabled():any;
            const U32 revision=e?e->iconRevision:1;
            auto& t=tiles[i];
            const std::string_view label=e?std::string_view(e->shortcut):std::string_view("Onlygram");
            // Never invalidate a live cursor for a hide/unpin preference.
            // Suspended clients cannot launch even while removal is deferred.
            if (t.picture && (!wanted || revision!=t.revision || label!=t.label)) {
                if (open || token) continue;
                remove(ui,t);
            }
            if (!wanted || t.id || now<t.retry) continue;
            t.retry=now+2000;
            const auto name=i?"ae_onlygram_"+std::to_string(i):std::string("ae_onlygram");
            if (!t.picture) {
                const uint8_t* bytes=e?e->pixels.data():ae::phone::icon().data();
                const auto pictureName=name+"_art";
                Id key{};
                if (ui.picture_rgba(ui.ctx,pictureName.c_str(),AE_OG_ICON_SIDE,AE_OG_ICON_SIDE,bytes,
                                    AE_OG_ICON_BYTES,&key)!=VISE_OK || !key) continue;
                t.picture=key;
                t.label=label;
                t.revision=revision;
            }
            U32 id{};
            auto rc=ui.phone_app_add(ui.ctx,name.c_str(),t.label.c_str(),t.picture,&id);
            if (id && (rc==VISE_OK || rc==VISE_ERR_UNAVAILABLE)) t.id=id;
        }
    }
    void update(UI& ui,bool old,Id now) {
        auto& r=ae::og::router();
        if (context!=ui.ctx || generation!=r.generation || old) {
            const bool changedHost=context && context!=ui.ctx;
            reset(ui);
            if (changedHost) r.clear(true);
            context=ui.ctx;
            generation=r.generation;
        }
        int32_t open{};
        const bool readable=ui.phone_is_open(ui.ctx,&open)==VISE_OK;
        if (!readable || old || !generation) {
            r.step({open!=0,false,!readable,old});
            release(ui);
            return;
        }
        sync(ui,r,open!=0,now);
        State state{};
        state.size=sizeof(state);
        bool home=open && ui.phone_screen_state(ui.ctx,&state)==VISE_OK && state.home_active;



        const bool foreign=home && (token?state.overlay_token!=token:state.native_overlay_busy!=0);
        if (token && (!r.shown || !home || foreign)) release(ui);
        ae::og::Frame f{open!=0,!home || foreign};
        U32 requested=0;
        for (U32 i=0;i<tiles.size();++i) {
            auto& t=tiles[i];
            if (!t.id) continue;
            U32 id{};
            auto rc=ui.phone_app_poll(ui.ctx,t.id,&id);
            if (rc==VISE_ERR_NOT_FOUND) {
                if (token==t.id) { release(ui); r.clear(true); }
                t.id=0;
                t.retry=now+500;
                continue;
            }
            if (rc!=VISE_OK || id!=t.id) continue;
            if (!token && !requested && home && !foreign && !r.shown) {
                requested=id;
                f.launch=i?AE_OG_SHORTCUT:AE_OG_INBOX;
                f.shortcut=i;
            } else if (id!=token) ui.phone_overlay_set(ui.ctx,id,0,"");
        }
        Keys input{};
        if ((token || requested) && ActivityControls::focused()) input=keys();
        f.key=input.action;
        r.step(f);
        if (requested) {
            State latest{};
            latest.size=sizeof(latest);
            const auto& t=tiles[f.shortcut];
            const auto* label=t.label.size()<sizeof(latest.overlay_label)?t.label.c_str():"Onlygram";
            if (!r.captured() || ui.phone_screen_state(ui.ctx,&latest)!=VISE_OK ||
                !latest.home_active || latest.native_overlay_busy ||
                ui.phone_overlay_set(ui.ctx,requested,1,label)!=VISE_OK) {
                ui.phone_overlay_set(ui.ctx,requested,0,"");
                r.clear(true);
                return;
            }
            token=requested;
        }
        if (!r.captured() || !token) {
            if (token) release(ui);
            if (r.captured()) r.clear(true);
            return;
        }
        capture();
        const int turn=!paging && !r.neutral && !r.exit?input.turn:0;
        paging=input.turn;
        render(r,turn);
    }
    void tick() noexcept {
        auto& r=ae::og::router();



        g_phoneActive.store(false,std::memory_order_release);
        UI ui{};
        try {
            const bool old=legacy();
            const bool service=query(ui);
            if (!service || !nativeExists(ae::game::ids::DISABLE_CONTROL_ACTION)) {
                r.step({false,false,true,old});
                if (service && context==ui.ctx) reset(ui);



                return;
            }
            update(ui,old,GetTickCount64());
            const bool active=(r.phone || token) && !g_commission.ticket && !g_ui.isMenuOpen() &&
                              !g_thread.isActive();
            if (active) {
                g_sigOpenStartMenu.store(false);
                g_menuKeyDownTick.store(0);
                g_menuKeyHoldFired.store(false);
                g_navRepeatKey.store(0);
            }
            g_phoneActive.store(active,std::memory_order_release);



        } catch (...) {
            r.clear(true);
            r.offline=true;
            try { if (compatible(ui) && ui.ctx==context) release(ui); } catch (...) {}
        }
    }
    void shutdown() noexcept {
        try { UI ui{}; if (query(ui)) reset(ui); } catch (...) {}
        g_phoneActive.store(false,std::memory_order_release);
    }
};
static OnlygramPhone g_phone;
