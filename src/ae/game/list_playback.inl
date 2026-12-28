// The script is the only owner of list playback. Use the existing scene
// transaction for every stage, including the route and exact actor tracks.
static void stopList() {
    g_lists.end();
    g_thread.playlistControl(false);
    g_viewDirty=true;
}

static bool overridesList(ui::UiCommandType command) {
    using C=ui::UiCommandType;
    switch (command) {
    case C::NAVIGATE_SCENE: case C::JUMP_TO_SCENE: case C::SWAP_ROLES:
    case C::SELECT_FURNITURE: case C::REPLACE_SCENE_ACTOR:
    case C::ADD_SAVED_ACTOR_TO_SCENE: case C::REMOVE_SCENE_ACTOR:
    case C::RESTORE_PLAYER_TO_SCENE: case C::TOGGLE_AUTOMODE: case C::TRIGGER_PULLOUT:
        return true;
    default: return false;
    }
}

static void listNotice(ae::game::lists::Notice n) {
    using N=ae::game::lists::Notice;
    g_thread.playlistControl(g_lists.playing());
    if (n!=N::none)
        setBanner(ae::game::lists::message(n,i18n::getLang()==i18n::Lang::PT),2500ULL,false);
    g_viewDirty=true;
}

static bool enterInteractiveStage(const SceneNode* target,bool wait) {
    if (g_commission.quiet() || !g_commission.live() || g_commission.broken ||
        (g_commission.ticket && (!g_commission.playable || !g_commission.pair()))) return false;
    const auto context=sceneMenuContext();
    if (!context.origin || !target || target->isTransition) return false;
    auto available=[&](const SceneNode* n) {
        return context.cast.accepts(g_graph,n) &&
               ae::game::exactTracks(g_graph,*n,n->defaultSpeed,&g_animCache);
    };
    // Two intentionally identical successive entries each start at phase zero.
    if (context.origin==target) return available(target) && g_thread.changeNode(target,wait);
    return g_thread.navigateTo(target,available,wait) && g_thread.navigationSourceNode()==target;
}

static bool launchListStage(const SceneNode* target) {
    return enterInteractiveStage(target,false);
}

static void listCommand(const ui::UiCommand& cmd) {
    using Op=ae::game::lists::Op;
    if (cmd.listCommand.op==Op::play && !g_lists.playing() &&
        g_thread.currentNode()!=g_thread.navigationSourceNode()) return;
    const bool wasPlaying=g_lists.playing();
    auto result=g_lists.apply(cmd.fromList,cmd.listCommand,cmd.strArg,g_graph,
                              sceneMenuContext(true),launchListStage);
    if (wasPlaying && !g_lists.playing()) g_thread.blockProgram();
    listNotice(result);
}

template<class Poses>
static void advanceList(float dt,const SceneNode* before,bool focus,const Poses& poses) {
    if (!g_lists.playing()) return;
    const auto live=sceneMenuContext(true);
    const bool route=before!=g_thread.currentNode() || live.origin!=g_thread.currentNode();
    if (g_thread.isAutoMode() || g_commission.broken || !g_commission.live() ||
        (g_commission.ticket && !g_commission.pair())) {
        stopList();
        return;
    }
    bool confirmed=focus && !route && (!g_commission.ticket || g_commission.playable);
    for (int i=0;confirmed && i<g_thread.actorCount();++i)
        confirmed=poses.scriptConfirmed(g_thread.actors()[size_t(i)].ped,i);
    auto result=g_lists.advance(g_graph,live,route,focus,confirmed,
                                std::clamp(dt,0.f,.25f),g_thread.playlistFraction(dt),launchListStage);
    if (result==ae::game::lists::Notice::invalid || result==ae::game::lists::Notice::stopped)
        g_thread.blockProgram();
    if (result!=ae::game::lists::Notice::none) listNotice(result);
    else if (before!=g_thread.currentNode()) g_viewDirty=true;
}
