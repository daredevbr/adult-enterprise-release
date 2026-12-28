// Everything that selects, saves or advances a scene runs on the script.
// The renderer only holds a versioned table of labels and integer choices.
struct FavoritesPanel {
    ae::game::MenuContext source;
    ae::game::FavoriteMenu view;
    uint64_t revision{};

    void invalidate() { source={}; }
    const ae::game::FavoriteMenu* present(const ae::game::MenuContext& live) {
        if (!live.origin || !live.studioSerial || g_commission.quiet()) {
            invalidate();
            return nullptr;
        }
        if (source==live) return &view;
        source=live;
        view={};
        view.revision=++revision;
        view.session=g_favorites.sessionOnly();
        const ae::playlist::Entry current{ae::game::lists::series(g_graph,live.cast,*live.origin)};
        view.marked=!live.waiting && g_favorites.indexOf(current)>=0;
        view.canMark=!live.waiting && ae::adapters::FavoriteFile::valid(current) &&
                     (view.marked || g_favorites.items().size()<ae::playlist::maxItems);
        for (const auto& item:g_favorites.items()) {
            const auto& id=item.stages.front();
            const auto* n=ae::game::lists::resolve(g_graph,id);
            view.rows.push_back({n && !n->displayName.empty()?n->displayName:id.name,
                n && !n->packTitle.empty()?n->packTitle:id.pack,int(item.stages.size()),
                ae::game::flow::reachable(g_graph,live.cast,live.origin,item),n?n->id:std::string{}});
        }
        return &view;
    }
};
static FavoritesPanel g_favoritePanel;

// Only a specific search selection made before a manual scene may follow
// the introduction without a fresh command. No automatic choice is implied.
static const SceneNode* g_afterIntro{};

static void sceneNotice(const char* pt,const char* en) {
    setBanner(i18n::getLang()==i18n::Lang::PT?pt:en,3000ULL,false);
}

static bool sceneReady() {
    return g_thread.isActive() && !g_commission.quiet() && !g_commission.broken &&
           (!g_commission.ticket || (g_commission.r.kind==AE_EXTRA && g_commission.playable &&
            g_commission.pair() && g_commission.live()));
}

static void favoriteCommand(const ui::UiCommand& cmd) {
    using C=ui::UiCommandType;
    using Result=ae::game::favorites::Result;
    const auto live=sceneMenuContext();
    if (!sceneReady() || !live.origin || !live.studioSerial || !cmd.fromChoices ||
        live!=g_favoritePanel.source || cmd.fromChoices->favoriteRevision!=g_favoritePanel.revision ||
        !g_choices.owns(live,cmd)) return;
    if (cmd.type==C::FAVORITE_PLAY) {
        if (size_t(cmd.intArg)>=g_favorites.items().size()) return;
        const auto& item=g_favorites.items()[size_t(cmd.intArg)];
        const auto* start=ae::game::lists::checked(g_graph,live.cast,item);
        if (!start || !ae::game::flow::reachable(g_graph,live.cast,live.origin,item) ||
            !launchListStage(start)) {
            sceneNotice("Favorito indisponível nesta cena.","Favorite unavailable in this scene.");
            return;
        }
        if (g_lists.playing()) stopList();
        if (g_thread.isAutoMode()) g_thread.toggleAutoMode();
        g_afterIntro=nullptr;
        g_viewDirty=true;
        return;
    }
    if (live.waiting && cmd.type==C::FAVORITE_TOGGLE && cmd.strArg.empty()) return;
    const auto* marked=cmd.strArg.empty()?live.origin:g_graph.findNode(cmd.strArg);
    if (!marked) return;
    const auto result=cmd.type==C::FAVORITE_TOGGLE?
        g_favorites.toggle({ae::game::lists::series(g_graph,live.cast,*marked)}):
        g_favorites.erase(size_t(cmd.intArg));
    g_favoritePanel.invalidate(); // a second queued click cannot act on a different row
    g_viewDirty=true;
    if (result==Result::session)
        sceneNotice("Favoritos alterados só nesta sessão.","Favorites changed for this session only.");
    if (result==Result::invalid)
        sceneNotice("Não foi possível alterar os favoritos.","Could not update favorites.");
}

// A manual jump, including search, always starts the set at its first part.
// One press may cross exactly one validated edge in either direction.
static bool stepInteractive(const ui::UiCommand& cmd) {
    const auto live=sceneMenuContext();
    const auto* current=live.origin;
    if (!sceneReady() || live.waiting || !current || current!=g_thread.currentNode() || current->isTransition ||
        g_studio.paused || !g_choices.owns(live,cmd) || (cmd.intArg!=-1 && cmd.intArg!=1)) return false;
    const auto stages=ae::game::lists::series(g_graph,live.cast,*current);
    int i=current->seqPos-1+cmd.intArg;
    if (current->seqPos<1 || i<0 || size_t(i)>=stages.size()) return false;
    const auto* next=ae::game::lists::resolve(g_graph,stages[size_t(i)]);
    if (!next || next->id!=cmd.strArg || !ae::game::lists::canReach(g_graph,live.cast,current,next) ||
        !launchListStage(next)) return false;
    if (g_lists.playing()) stopList();
    if (g_thread.isAutoMode()) g_thread.toggleAutoMode();
    g_afterIntro=nullptr;
    g_viewDirty=true;
    return true;
}

static bool jumpToSet(const SceneNode* choice,bool poseOnly=false) {
    const auto live=sceneMenuContext();
    if (!choice || !live.origin || !sceneReady()) return false;
    const auto* head=ae::game::flow::first(g_graph,live.cast,*choice);
    if (!head || (poseOnly && head!=choice) || !enterInteractiveStage(head,poseOnly)) {
        sceneNotice("Animação ou série indisponível para esta cena.",
                    "Animation or series unavailable in this scene.");
        return false;
    }
    g_afterIntro=nullptr;
    return true;
}

template<class Poses>
static void advanceInteractive(float dt,const SceneNode* before,bool focus,const Poses& poses) {
    using Cue=OStimThread::Cue;
    if (!before || g_thread.waitingForChoice() || before!=g_thread.currentNode() || before!=g_thread.navigationSourceNode() ||
        before->isTransition || g_studio.paused || !focus || g_lists.playing() ||
        g_thread.programBlocked() || (!g_thread.isAutoMode() && !g_afterIntro) ||
        !sceneReady()) return;
    for (int i=0;i<g_thread.actorCount();++i)
        if (!poses.scriptConfirmed(g_thread.actors()[size_t(i)].ped,i)) return;

    // Avoid catalog or route searches on a render tick. Recompute the
    // current category only when a clip actually starts.
    static uint64_t seen{};
    static bool intro{};
    if (seen!=g_thread.visit()) {
        seen=g_thread.visit();
        intro=ae::game::flow::phase(g_graph,*before)==ae::progression::Stage::tease;
    }
    const auto cue=g_thread.confirmedPlayback(dt,intro,g_afterIntro!=nullptr);
    if (cue==Cue::wait) return;
    const auto live=sceneMenuContext();
    const SceneNode* destination=nullptr;
    if (cue==Cue::part) {
        destination=ae::game::flow::follow(g_graph,live.cast,*before);
    } else if (cue==Cue::requested) {
        destination=std::exchange(g_afterIntro,nullptr);
    } else {
        ae::game::Draw draw;
        const auto next=ae::game::flow::successor(g_graph,live.cast,*before,draw);
        destination=next.node;
        if (cue==Cue::pullout && (!destination || next.stage==ae::game::flow::phase(g_graph,*before))) {
            // Only after the last available category. Respect the pack's
            // own exit, without falling back to an arbitrary idle or action.
            auto link=before->autoTransitions.find("pullout");
            if (link!=before->autoTransitions.end()) {
                const auto* to=g_graph.findNode(link->second);
                if (to && !to->noRandomSelection && jumpToSet(to)) {
                    g_thread.toggleAutoMode();
                    g_viewDirty=true;
                    return;
                }
            }
        }
        if (!destination) {
            g_thread.toggleAutoMode();
            sceneNotice("Sem outro conjunto compatível. Escolha a próxima ação.",
                        "No other compatible set. Choose the next action.");
            g_viewDirty=true;
            return;
        }
    }
    if (!destination || !launchListStage(destination)) {
        g_afterIntro=nullptr;
        g_thread.blockProgram();
        sceneNotice("A sequência parou. Escolha outra animação.",
                    "Sequence stopped. Choose another animation.");
    }
    g_viewDirty=true;
}
