static bool allowCommand(const ui::UiCommand& cmd) {
    auto& c=g_commission;
    if (cmd.ownerTicket!=c.ticket) return false;
    if (!c.ticket) return true;
    if (!c.scene || c.quiet() || !c.playable) return false;
    if (cmd.type==ui::UiCommandType::END_SCENE) {
        c.input.ending=ActivityControls::mainPanel() && ActivityControls::focused();
        return false;
    }
    using Cmd=ui::UiCommandType;
    switch (cmd.type) {
    case Cmd::SELECT_FURNITURE:












        c.choose(cmd.intArg);

        return false;
    case Cmd::NAVIGATE_SCENE: case Cmd::JUMP_TO_SCENE: case Cmd::SPEED_DELTA:
    case Cmd::SWAP_ROLES: case Cmd::TOGGLE_FREECAM: case Cmd::TOGGLE_AUTOMODE:
    case Cmd::TRIGGER_PULLOUT: case Cmd::TOGGLE_UNDRESS:
    case Cmd::ALIGN_ADJUST: case Cmd::ALIGN_RESET: case Cmd::ALIGN_SAVE:
    case Cmd::APPLY_SETTINGS: case Cmd::SAVE_CONFIG: case Cmd::SET_ACTOR_APPEARANCE:
    case Cmd::APPLY_APPEARANCE_TO_GENDER: case Cmd::SET_REMEMBER_APPEARANCE:
    case Cmd::APPLY_APPEARANCE_PRESET: case Cmd::SAVE_NEW_APPEARANCE_PRESET:
    case Cmd::OVERWRITE_APPEARANCE_PRESET: case Cmd::DELETE_APPEARANCE_PRESET:






        return c.live() && c.pair();

    default: return false; // no global scan, actor mutation or parallel launch
    }
}

struct ScriptPort final : ae::runtime::Port {
    using Plan=ae::runtime::Plan;
    using Closet=ae::runtime::Closet;
    using U32=uint32_t;
    bool enabled{};
    ae::game::SceneSupport content;
    ae::game::Generation generation;
    garments::Streaming streaming;
    ae::runtime::FloorMotion motion;

    static bool scriptConsumer() noexcept {
        // ViceHook returns zero cells outside a registered script. A client
        // can run before scriptMain on a new worker, or during our WAIT.
        using namespace ae::game::ids;
        return (nativeExists(GET_FRAME_COUNT) && vh::invoke<U32>(GET_FRAME_COUNT)!=0) ||
               (nativeExists(GET_GAME_TIMER) && vh::invoke<U32>(GET_GAME_TIMER)!=0);
    }

    static Ped ref(AeActor a) { return {a.a,a.b}; }
    static bool conflict() {



        auto self=GetModuleHandleW(AE_MODULE);
        return GetModuleHandleW(L"OStimGTA.asi") || !self || self!=g_module;
    }
    ae::runtime::Environment sample() override {
        const auto now=GetTickCount64();
        if (conflict()) return {0,now,0,false,true,false};
        auto world=generation.read();
        streaming.refresh(world,now);
        U32 caps=0;
        if (enabled && g_engineReady && world && garments::md::initMetaPed() &&
            nativeExists(nid::WEAR_METAPED_PIECE) && nativeExists(nid::TAKE_OFF_METAPED_ITEM))
            caps|=AE_CAP_WARDROBE;
        const bool controls=enabled && g_engineReady && world && ActivityControls::available();
        if (controls && content.gestures) caps|=AE_CAP_GESTURES;
        if (enabled && g_engineReady && world && GameVenue::available()) {
            caps|=AE_CAP_RESERVATION;
            if (controls && playback::GameTracks::available()) caps|=AE_CAP_NATIVE;
            if (controls && content.floor && nativeExists(ae::game::ids::_GET_GAME_TIMER_NON_SCALED_CLIPPED))
                caps|=AE_CAP_INTERACTIVE;
        }
        const bool manual=!g_commission.ticket && (g_ui.isMenuOpen() || g_thread.isActive() ||
            g_freeCam.isActive() || g_playerHiddenForScene || g_ui.hasCommands() ||
            g_sigOpenStartMenu.load() || g_menuKeyDownTick.load()!=0);
        const bool gameTime=enabled && world && nativeExists(ae::game::ids::GET_GAME_TIMER);
        if (gameTime && g_engineReady && nativeExists(ae::game::ids::GET_PED_BONE_COORDS) &&
            nativeExists(ae::game::ids::IS_CONTROL_PRESSED) && nativeExists(ae::game::ids::GET_FRAME_TIME))
            caps|=AE_CAP_DANCE_OBSERVER;
        const bool focus=enabled && world && ActivityControls::focused();
        if (!focus || manual || g_commission.ticket) motion.reset();
        return {world,now,caps,manual,false,focus,gameTime,
                gameTime?vh::invoke<U32>(ae::game::ids::GET_GAME_TIMER):0};
    }
    bool valid(AeActor a,bool player) override {
        auto ped=ref(a);
        return ped.valid() && (ped==nat::playerPedId())==player &&
               safety::isAdultLivingHumanPed(ped) && nat::getEntityModel(ped)==a.model &&
               (player ? nat::isPedAPlayer(ped) : !nat::isPedAPlayer(ped) && ae::game::guestProfile(a.model));
    }
    bool storyPair(AeActor active,AeActor guest) override {
        return GameVenue::storyPair(active,guest);
    }
    int read(AeActor a,const Closet& c,AePiece* out,U32 capacity) override {
        return garments::read(ref(a),c,out,capacity);
    }
    int prepare(AePiece& p,const Closet& c) override { return streaming.prepare(p,c); }
    int apply(AeActor a,const AeOutfit& cmd) override { return garments::apply(ref(a),cmd); }
    bool dancing(AeActor a) override {
        const auto player=ref(a);
        auto bone=[&](const char* name) {
            return GameVenue::point(vh::invoke<Vector3>(ae::game::ids::GET_PED_BONE_COORDS,
                                                        player,joaat(name),Vector3{}));
        };
        const auto context=ActivityControls::focused() && ActivityControls::down(joaat("INPUT_DANCE"));
        return motion.sample(generation.read(),a,context,vh::invoke<U32>(ae::game::ids::GET_GAME_TIMER),
            [&]() -> ae::runtime::FloorMotion::Frame {
                return {{GameVenue::point(nat::getEntityCoords(player)),nat::getEntityHeading(player)},
                        {bone("SKEL_Pelvis"),bone("SKEL_L_Hand"),bone("SKEL_R_Hand")}};
            });
    }
    static bool withinReach(const AeRequest& r) {
        const auto p=nat::getEntityCoords(ref(r.player)), q=nat::getEntityCoords(ref(r.guest));
        const float dx=p.x-q.x,dy=p.y-q.y,dz=p.z-q.z;
        return dx*dx+dy*dy+dz*dz<=10.24f && std::abs(dz)<=1.5f;
    }
    static U32 launch(const SceneNode* node,const FurnitureSpot* anchor) {
        auto& c=g_commission;
        c.scene=true;
        g_alignDB.beginSession();
        if (!node || !c.allowed(node,node->defaultSpeed,false,true)) return AE_NO_MATCH;
        auto config=g_cfg;
        config.redressOnEnd=true;
        if (c.quiet()) {
            config.autoUndress=config.undressAtStart=config.partialUndressing=false;
            config.noDirt=false;
        }
        g_thread.applyConfig(config);
        struct RestorePin {
            FurnitureSpot saved=g_selectedFurniture;
            bool pinned=g_hasSelectedFurniture;
            ~RestorePin() { g_selectedFurniture=std::move(saved); g_hasSelectedFurniture=pinned; }
        } pin;
        g_hasSelectedFurniture=anchor!=nullptr;
        if (anchor) g_selectedFurniture=*anchor;
        std::vector<Ped> peds{ref(c.r.guest),ref(c.r.player)};
        if (c.playerFirst()) std::swap(peds[0],peds[1]);
        if (!startSceneWithPeds(std::move(peds),node,true) || c.broken)
            return AE_CLIP_MISSING;
        return AE_NONE;
    }
    template<class Poses>
    static ae::runtime::Observation observe(const Plan& p,const AeStatus& status,bool focus,const Poses& poses) {
        auto& c=g_commission;
        ae::runtime::Observation o{};
        o.place=c.reservation.place().id;
        if (!g_thread.isActive()) return {0,AE_AUTO_END};
        if (!c.pair() || !c.live()) return {0,AE_ACTOR_LOST};
        if (c.broken || !c.allowed(g_thread.currentNode(),g_thread.speedIndex(),false,false))
            return {0,AE_CLIP_MISSING};
        for (int i=0;i<2;++i) {
            const auto& a=g_thread.actors()[i];
            if (poses.scriptConfirmed(a.ped,i)) o.mask|=1u<<i;
            o.climax|=a.climaxCount>0 || a.isClimaxing;
        }










        c.playable=o.mask==3;
        if (c.playable || !focus) c.missingSince=0;
        else if (!c.missingSince) c.missingSince=GetTickCount64();
        else if (GetTickCount64()-c.missingSince>2500) return {0,AE_CLIP_MISSING};
        auto action=c.input.sample(p,status,focus,c.playable);
        if (action==ae::runtime::Controls::Cancel) o.reason=AE_CANCELLED;
        if (action==ae::runtime::Controls::Stop) o.ended=o.voluntary=true;
        return o;
    }













































    ae::runtime::Observation tick(const Plan& p,const AeStatus& s,bool begin,bool next,bool focus) override {

        auto& c=g_commission;
        const auto now=GetTickCount64();
        if (begin) {
            if (ae::runtime::paired(p.req.kind) && !withinReach(p.req)) return {0,AE_ACTOR_LOST};
            c.begin(p,s);
            if (auto reason=c.reservation.start(g_venue,p,now)) return {0,reason};
            if (c.quiet()) {
                auto key=ae::rules::gestureId(p.req.kind==AE_KISS);
                if (auto reason=launch(g_graph.findNode(std::string(key)),nullptr)) return {0,reason};
            }
        }
        if (!c.scene) {
            if (auto reason=c.reservation.maintain(g_venue,p,now)) return {0,reason};
            if (!c.reservation.ready()) return {0,0,c.reservation.place().id};
            if (ae::runtime::native(p.req.kind)) {
                if (s.stage==AE_HELD) return {};
                auto o=c.performance.tick(g_venue,g_tracks,c.reservation,p,now,next,focus);
                auto choice=c.input.sample(p,s,focus,o.mask==(ae::runtime::paired(p.req.kind)?3u:1u));
                if (choice==ae::runtime::Controls::Next) c.performance.next();
                if (choice==ae::runtime::Controls::Stop) o.ended=o.voluntary=true;
                return o;
            }
            if (p.req.kind!=AE_EXTRA) return {0,AE_WORLD_BLOCKED};
            const auto* start=c.prepareRoom();
            if (!start || c.spots.empty()) return {0,AE_NO_MATCH};




            if (!c.reservation.freeSurface(g_venue,p,GameVenue::point(c.spots.front().pos)))
                return {0,AE_OCCUPIED};
            c.reservation.unfreeze(g_venue);
            if (auto reason=launch(start,&c.spots.front())) return {0,reason};
        }
        return observe(p,s,focus,g_skelMgr);
    }
    bool released(const ae::runtime::Environment& env) override {
        return g_commission.input.released(env);
    }
    bool restore(const Plan&,bool hold,bool returnActors) override {
        auto& c=g_commission;
        if (!c.ticket) return true;
        c.input.close();
        c.performance.release(g_tracks);
        if (hold && c.reservation.hold(g_venue)) return true;
        bool restored=!hold;
        c.returnActors=returnActors;
        if (c.scene) {
            stopActiveScene(!c.quiet());
            if (!c.quiet()) restored=confirmOutfits() && restored;
            c.forget();
            if (ae::game::Generation::read()!=c.r.generation) { discard(); return false; }
            g_thread.applyConfig(g_cfg);
        }



        c.reservation.release(g_venue,returnActors && ae::runtime::allowReturn());




        c.clear();
        publishUiViewState();



        return restored;
    }
    void discard() noexcept override {






        auto& c=g_commission;
        if (!c.ticket) return;
        if (c.scene) {
            c.forget();
            g_thread.abandon();
            g_skelMgr.clearAll();
            g_facial.clearAll();
            g_exprDirector.clearAll();
            g_audio.stopAll();
            g_scriptedSceneCamMode=false;
            g_freeCam=FreeCam{};
            g_sceneZoomCam=SceneZoomCam{};
            g_sceneActive.store(false);
            g_freeCamActive.store(false);
            g_ui.closeMenu();
            g_thread.applyConfig(g_cfg);
            setSceneActiveEnv(false);
            hooks::kb_filter::setWheelCapture(false);
            hooks::kb_filter::setMode(hooks::kb_filter::FilterMode::None);
            g_viewDirty=true;
        }
        c.clear();



    }
};
static ScriptPort g_provider;
