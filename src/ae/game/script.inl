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
    case Cmd::VOICE: case Cmd::BIND:
    case Cmd::EFFECTS: case Cmd::ENSEMBLE: case Cmd::PLACEMENT:
    case Cmd::STUDIO: case Cmd::CAMERA_SELECT: return c.r.kind==AE_EXTRA && c.live() && c.pair();
    case Cmd::SCENE_PART: case Cmd::SPEED_SELECT:
    case Cmd::FAVORITE_TOGGLE: case Cmd::FAVORITE_PLAY: case Cmd::FAVORITE_REMOVE:
    case Cmd::PLAYLIST:
    case Cmd::NAVIGATE_SCENE: case Cmd::JUMP_TO_SCENE: case Cmd::SPEED_DELTA: case Cmd::METER_ADJUST:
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
    using Restoration=ae::runtime::Restoration;
    using Closet=ae::runtime::Closet;
    using U32=uint32_t;
    bool enabled{};
    ae::game::SceneSupport content;
    ae::game::Generation generation;
    garments::Streaming streaming;
    ae::runtime::FloorMotion motion;
    ae::runtime::ReturnReadback lastReturn;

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
        if (gameTime && (caps&AE_CAP_NATIVE) && g_tracks.pairReady(world,now)) caps|=AE_CAP_PAIR_DANCE;
        if (gameTime && g_engineReady && nativeExists(ae::game::ids::GET_PED_BONE_COORDS) &&
            nativeExists(ae::game::ids::IS_CONTROL_PRESSED) && nativeExists(ae::game::ids::GET_FRAME_TIME))
            caps|=AE_CAP_DANCE_OBSERVER;
        const bool focus=enabled && world && ActivityControls::focused();
        if (!focus || manual || g_commission.ticket) motion.reset();
        const bool paused=gameTime && g_commission.ticket && g_commission.r.kind==AE_EXTRA &&
            nativeExists(ae::game::ids::_GET_PAUSE_STATE_FLAGS) &&
            vh::invoke<BOOL>(ae::game::ids::_GET_PAUSE_STATE_FLAGS)!=FALSE;
        return {world,now,caps,manual,false,focus,gameTime,
                gameTime?vh::invoke<U32>(ae::game::ids::GET_GAME_TIMER):0,paused};
    }
    void suspendExtra(bool resuming) override {
        auto& c=g_commission;
        if (!c.ticket || c.r.kind!=AE_EXTRA) return;
        const bool already=g_extraPaused.exchange(true,std::memory_order_acq_rel);
        if (!already || resuming) {
            c.playable=false;
            c.missingSince=0;
            c.input.close();
            c.resetKeys();
            g_ui.setOwner(c.ticket); // Discard menu commands queued before the pause.
        }
        if (resuming) {
            skel::scriptReceipts.discontinuity();
            logLine("[Adult Enterprise] Extra pause=resume awaiting=poses");
        }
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
    bool mayAwaitPair(AeActor player,AeActor guest) override {
        // This only permits a read on a later frame. A positive replacement
        // or death is definitive. Unknown model/height during loading is not.
        const auto active=nat::playerPedId();
        if (active.valid() && active!=ref(player)) return false;
        for (auto actor:{player,guest}) {
            const auto ped=ref(actor);
            if (!ped.valid()) return false;
            if (!nat::doesEntityExist(ped)) continue;
            const auto model=nat::getEntityModel(ped);
            if ((model && model!=actor.model) || nat::isPedDeadOrDying(ped) ||
                (ped==ref(guest) && nat::isPedAPlayer(ped))) return false;
        }
        return true;
    }
    void reportExit(const ae::runtime::TrialExit& t,uint64_t now,U32 prior,U32 reason,
                    Restoration result) noexcept override {
        const auto& p=lastReturn;
        char line[384]{};
        std::snprintf(line,sizeof(line),
            "[Adult Enterprise] TrialReturn held=%u release=%u prior=%u reason=%u result=%u "
            "ms=%llu gaps=%u reads=%u trip=%u first=%u attempts=%u unlocks=%u "
            "body=%u free=%u local=%u room=%u clip=%u threadMismatch=%u",
            U32(t.held),U32(t.requested),prior,reason,U32(result),
            static_cast<unsigned long long>(t.started && now>=t.started?now-t.started:0),
            t.gaps,t.reads,U32(p.started),U32(p.guestFirst),p.attempts,p.unlocks,
            p.body,p.free,p.local,p.room,U32(p.clip),U32(p.threadMismatch));
        logLine(line);
        lastReturn={};
    }
    bool missionPair(AeActor active,AeActor guest) override {
        using namespace ae::game::ids;
        if (!ae::game::distinctPair(active,guest) || guest.model!=ae::game::clubOwnerModel ||
            !nativeExists(_GET_PLAYER_CHARACTER_HASH) || !nativeExists(_GET_PERSCHAR_MODEL_NAME) ||
            !nativeExists(nid::IS_PED_MALE) || !GameVenue::samePed(active) || !GameVenue::samePed(guest))
            return false;
        const auto other=ref(guest);
        return vh::invoke<U32>(_GET_PLAYER_CHARACTER_HASH,0u)==ae::game::woman.persChar &&
               GameVenue::storyModel(active,ae::game::woman) &&
               nat::playerPedId()==ref(active) && !nat::isPedAPlayer(other) &&
               safety::isAdultLivingHumanPed(other) && nat::isPedMale(other) &&
               GameVenue::samePed(guest);
    }
    std::vector<AeStep> pairSteps(AeActor active,AeActor guest) override {
        return g_tracks.pairSteps(active,guest);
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
        if (p.req.kind==AE_EXTRA && c.playable && focus &&
            g_extraPaused.exchange(false,std::memory_order_acq_rel)) {
            c.input.close();
            g_ui.setOwner(c.ticket);
        }
        o.photoPaused=p.req.kind==AE_EXTRA && (g_studio.paused || g_thread.waitingForChoice());
        if (c.playable || !focus) c.missingSince=0;
        else if (!c.missingSince) c.missingSince=GetTickCount64();
        else if (GetTickCount64()-c.missingSince>ae::runtime::timeouts::missingPose)
            return {0,AE_CLIP_MISSING};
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
            finishAfterEffects();
            lastReturn={};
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
    template<class Poses>
    static ae::runtime::ExitAck fadeFrame(const Plan& p,const AeStatus& s,ae::runtime::ExitStep step,
                                          bool focus,Poses& poses) {
        using ae::runtime::ExitAck;
        auto& c=g_commission;
        if (!c.ticket || c.ticket!=s.ticket || !c.scene || !c.quiet() || c.broken || !g_thread.isActive() ||
            !c.pair() || !c.live() || !c.allowed(g_thread.currentNode(),g_thread.speedIndex(),false,false))
            return ExitAck::Lost;
        if (c.input.sample(p,s,focus,true)==ae::runtime::Controls::Cancel) return ExitAck::Cancel;
        const auto& pair=g_thread.actors();
        return poses.fadePair(pair[0].ped,pair[1].ped,step,c.exitSample);
    }
    ae::runtime::ExitAck fade(const Plan& p,const AeStatus& s,ae::runtime::ExitStep step,bool focus) override {
        auto result=fadeFrame(p,s,step,focus,g_skelMgr);
        if (result==ae::runtime::ExitAck::Applied && !step.verify)
            for (int i=0;i<2;++i) face_driver::fadeActorLayer(i,g_skelMgr.getActorSkelObj(g_thread.actors()[i].ped),
                                                              1.f-step.weight);
        return result;
    }
    bool released(const ae::runtime::Environment& env) override {
        return g_commission.input.released(env);
    }
    bool awaitingReturn(const Plan& p,const AeStatus& s,uint64_t now) override {
        return ae::runtime::awaitingBoothReturn(g_commission.reservation,g_venue,g_tracks,p,s,now);
    }
    Restoration restore(const Plan& plan,bool hold,bool returnActors) override {
        auto& c=g_commission;
        if (!c.ticket) return plan.mission && plan.req.kind==AE_SEATED ?
            Restoration::Failed : Restoration::Complete;
        c.input.close();
        c.performance.release(g_tracks,hold && plan.mission==AE_WI_TRIAL);
        if (hold && c.reservation.hold(g_venue)) return Restoration::Complete;
        if (hold && plan.mission==AE_WI_TRIAL) return Restoration::WaitingForSeat;
        bool restored=!hold;
        c.returnActors=returnActors;
        if (c.scene) {
            stopActiveScene(!c.quiet());
            if (!c.quiet()) restored=confirmOutfits() && restored;
            c.forget();
            if (ae::game::Generation::read()!=c.r.generation) { discard(); return Restoration::Failed; }
            g_thread.applyConfig(g_cfg);
        }



        const auto result=c.reservation.finish(g_venue,returnActors && ae::runtime::allowReturn(),
            plan.mission==AE_WI_TRIAL && plan.req.kind==AE_SEATED ? &lastReturn : nullptr);





        c.clear();
        publishUiViewState();



        return restored ? result : Restoration::Failed;
    }
    void discard() noexcept override {







        auto& c=g_commission;
        if (!c.ticket) return;
        if (c.scene) {
            c.forget();
            endEffects(false);
            garments::clearEnsembles();
            g_thread.abandon();
            g_skelMgr.clearAll();
            g_facial.clearAll();
            g_exprDirector.clearAll();
            g_audio.stopAll();
            g_vocals={};
            g_audioGeneration=0;
            g_scriptedSceneCamMode=false;
            g_studio={};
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
