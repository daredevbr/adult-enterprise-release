#include "controls.inl"
#include "venue.inl"
#include "tracks.inl"
#include "wardrobe.inl"

// Ownership changes only on the main script. Keyboard code reads the mode, never a ped or a plan.
static std::atomic<uint32_t> g_externalMode{};
struct Commission {
    using U32=uint32_t;
    using Id=uint64_t;
    AeRequest r{};
    Id ticket{},missingSince{};
    ActivityControls input;















    ae::game::PairSex male{};
    bool scene{},broken{},returnActors{true},playable{};
    std::string support{"none"};
    ae::runtime::Reservation reservation;
    ae::runtime::Performance performance;
    ae::runtime::Closet closet;
    std::array<garments::SceneLook,2> looks;
    AeActor participant(Ped p) const {
        return p==ped(r.player)?r.player:p==ped(r.guest)?r.guest:AeActor{};
    }
    garments::SceneLook& look(Ped p) { return looks[p==ped(r.player)?0:1]; }
    bool remember(Ped p) {
        if (!ticket) return true;
        auto who=participant(p);
        if (quiet() || !who.model || !look(p).remember(who,closet)) {
            broken=true;
            return false;
        }
        return true;
    }
    void forget() {
        for (const auto& saved:looks) if (saved.actor.model) forgetSavedWardrobe(ped(saved.actor));
    }
    std::vector<FurnitureSpot> spots;
    bool savedHud{},wasHud{};
    U32 selected{};

    bool playerFirst() const {
        return ae::game::playerLeads(quiet(),male[0],male[1]);
    }
    ae::game::PairSex slots() const {
        auto result=male;
        const bool first=g_thread.isActive() && pair() ?
            g_thread.actors()[0].ped==ped(r.player) : playerFirst();
        if (first)
            std::swap(result[0],result[1]);
        return result;
    }
    ae::game::SearchMenu search;
    void catalog(ui::UiViewState& view) {
        if (!scene || r.kind!=AE_EXTRA || !g_thread.isActive()) return;
        using Menu=std::pair<decltype(g_sceneCatalog),decltype(g_availablePacks)>;
        static std::map<std::pair<std::string,ae::game::PairSex>,Menu> menus;
        const auto roles=slots();
        auto& [rows,packs]=menus[{support,roles}];
        if (!rows) buildSceneCatalog(rows,packs,&support,roles);
        const auto* from=g_thread.navigationSourceNode();
        if (!from) return;
        [[maybe_unused]] const bool changed=search.apply(view,rows,packs,from->id,[&] {
            return g_graph.routeExclusions(from,[&](const auto* n) {
                return allowed(n,n->defaultSpeed,false,false);
            });
        });




    }
    const SceneNode* pick(const std::string& type) const {
        const auto roles=slots();
        auto accept=[&](const SceneNode* n) {
            return ae::game::compatible(n,roles,type) && !n->isTransition && !n->noRandomSelection &&
                   ae::game::tracks(g_graph,*n,n->defaultSpeed,&g_animCache);
        };
        const auto* best=pickBestStartNode({ped(r.guest),ped(r.player)},type);
        if (accept(best)) return best;
        for (auto* node:g_graph.getNodesFor(2,type)) if (accept(node)) return node;
        return nullptr;
    }
    static FurnitureSpot measured(const char* type,AePose pose,AePoint floor) {
        FurnitureSpot f{};
        f.valid=true;
        f.type=type;
        f.pos=GameVenue::vector(pose.at);
        f.surfaceZ=pose.at.z;
        f.headingRad=pose.yaw;
        f.dist=std::sqrt(ae::runtime::distance2(floor,pose.at));
        return f;
    }
    const SceneNode* prepareRoom() {
        auto* node=pick("none");
        if (!node) return nullptr;
        const auto& room=reservation.place();
        auto floor=ae::runtime::Space::floor(room);
        spots.push_back(measured("none",floor,floor.at));
        constexpr const char* types[]{"","wall","bench","chair","table","bed"};
        for (U32 i=0;i<room.surfaceCount;++i) {
            const auto& f=room.surfaces[i];
            if (!ae::runtime::Space::freeSurface(room,f.surface.at,{})) continue;
            if (pick(types[f.kind])) spots.push_back(measured(types[f.kind],f.surface,floor.at));
        }
        return node;
    }



    void choose(int index) {

        const auto next=index==-1?0u:U32(index);
        if (next>=spots.size() || next==selected || !pair() || !live()) return;
        auto& spot=spots[next];
        ae::runtime::Plan plan{};
        plan.req=r;





        if (!reservation.freeSurface(g_venue,plan,GameVenue::point(spot.pos))) return;
        const auto* dest=pick(spot.type);
        if (!dest || !reservation.freeSurface(g_venue,plan,GameVenue::point(spot.pos))) return;

        auto previous=support;
        support=spot.type;
        if (!g_thread.changeSupport(spot,dest)) { support=previous; return; }
        selected=next;
        playable=false;
        g_viewDirty=true;
    }

    static Ped ped(AeActor a) { return {a.a,a.b}; }
    bool quiet() const { return ae::runtime::gesture(r.kind); }
    bool pair() const {
        const auto& actors=g_thread.actors();
        if (actors.size()!=2) return false;
        auto a=actors[0].ped, b=actors[1].ped;
        return (a==ped(r.guest) && b==ped(r.player)) || (a==ped(r.player) && b==ped(r.guest));
    }
    bool allowed(const SceneNode* node,int speed,bool swap,bool load) const {
        if (!scene) return true;
        auto sexes=slots();
        if (swap) std::swap(sexes[0],sexes[1]);
        if (quiet() && (swap || !ae::game::directed(node,r.kind==AE_KISS,sexes))) return false;
        return ae::game::compatible(node,sexes,support) &&
               ae::game::tracks(g_graph,*node,speed,load?&g_animCache:nullptr);
    }
    bool ownsPed(Ped p) const {
        const auto& who=p==ped(r.player) ? r.player : r.guest;
        return p==ped(who) && nat::doesEntityExist(p) && nat::getEntityModel(p)==who.model &&
               (p!=ped(r.player) || nat::playerPedId()==p);
    }
    bool live() const {
        return !ticket || (ae::game::Generation::read()==r.generation &&
               ownsPed(ped(r.player)) && (!ae::runtime::paired(r.kind) || ownsPed(ped(r.guest))));
    }
    void begin(const ae::runtime::Plan& plan,const AeStatus& s) {
        ActivityControls::forgetKey();
        r=plan.req;
        ticket=s.ticket;
        closet=plan.closet;
        if (!savedHud) { wasHud=g_hudVisible.load(); savedHud=true; }
        g_externalMode.store(r.kind,std::memory_order_release);
        g_ui.setOwner(ticket);
        if (ae::runtime::paired(r.kind)) male={nat::isPedMale(ped(r.guest)),nat::isPedMale(ped(r.player))};
    }
    void clear() {
        ActivityControls::forgetKey();
        if (scene) g_alignDB.endSession();







        g_menuKeyDownTick.store(0);
        g_menuKeyHoldFired.store(false);
        g_sigOpenStartMenu.store(false);
        g_sigToggleAlignMenu.store(false);
        g_sigToggleSearchMenu.store(false);
        g_sigToggleFreeCamOrbit.store(false);
        g_sigFreeCamFovStep.store(0);
        g_navRepeatKey.store(0);
        if (savedHud) g_hudVisible.store(wasHud);
        g_ui.setOwner(0);
        g_externalMode.store(0,std::memory_order_release);
        *this={};
    }
};
static Commission g_commission;
static bool canDress(AeActor who) {
    auto p=Commission::ped(who);
    return who.model && ae::game::Generation::read()==g_commission.r.generation &&
           g_commission.ownsPed(p) && safety::isAdultLivingHumanPed(p);
}
static bool canChange(AeActor who) {
    return ae::runtime::advancing() && canDress(who) && g_commission.live();
}
static bool confirmOutfits() {
    auto& c=g_commission;
    const auto start=GetTickCount64();
    for (;;) {
        if (ae::game::Generation::read()!=c.r.generation) throw ae::runtime::Revoked{};
        bool ready=true;
        for (const auto& saved:c.looks) {
            if (!saved.actor.model || !canDress(saved.actor)) continue;
            if (!saved.matches(c.closet)) ready=false;
        }
        if (ready) return true;
        if (GetTickCount64()-start>=1600) return false;
        WAIT(50); // recheck the generation and both actors before the next read
    }
}
static bool allowCommand(const ui::UiCommand& cmd);
