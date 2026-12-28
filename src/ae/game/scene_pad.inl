// Script fiber only. Read one physical frame, never synthesize keyboard events.
// Menu input stays with UiOverlay. A paid session owns its own voluntary End.
static void tickScenePad() {

    namespace pad=ae::game::bindings;
    using Panel=ui::UiPanel;
    using Cmd=ui::UiCommandType;
    using Action=pad::Action;
    static pad::Resolver resolver;
    static uint16_t pending{};
    const auto stop=[] {
        resolver.interrupt();
        if (pending) g_ui.extraLeft(false,false,std::exchange(pending,uint16_t{}));
    };
    const auto panel=g_ui.currentPanel();
    const bool hidden=panel==Panel::NONE || panel==Panel::HUD_ONLY;
    const bool root=panel==Panel::SCENE_MENU && g_ui.sceneRoot();
    const auto& visit=visitEffects::visit;
    const auto& phone=ae::og::router();
    const bool extra=g_commission.ticket!=0;
    if ((!hidden && !root) || !g_studio.serial || g_studio.paused ||
        !g_providerReady.load(std::memory_order_acquire) ||
        !g_sceneActive.load(std::memory_order_acquire) ||
        g_phoneActive.load(std::memory_order_acquire) || phone.phone || phone.shown ||
        phone.legacy || phone.offline || !visit.generation || phone.generation!=visit.generation ||
        (extra ? !ae::runtime::advancing() : ae::runtime::owns() || ae::runtime::allowReturn()) ||
        !ActivityControls::focused() || !visit.owns()) {
        stop();
        return;
    }

    auto settings=g_cfg.bindings;
    pad::Frame frame{};
    if (root) {
        frame.reserved=pad::Faces|pad::Shoulders|pad::LS|pad::RS|pad::Up;
        frame.reserveTriggers=true;
    }
    if (extra) {
        frame.reserved|=settings.endButton();
        settings.disable(pad::End);
    }
    const pad::Owner owner{g_studio.serial,g_commission.ticket,int(panel),0,0,
                           g_padRevision,visit.generation};
    VhPad state{};
    if (!getPadState(&state)) {
        stop();
        return;
    }
    frame.connected=frame.focused=frame.allowed=true;
    frame.buttons=state.buttons;
    frame.leftTrigger=state.leftTrigger;
    frame.rightTrigger=state.rightTrigger;
    frame.time=vh::invoke<uint32_t>(ae::game::ids::_GET_GAME_TIMER_NON_SCALED_CLIPPED);
    const auto action=resolver.sample(owner,settings,frame);
    // A callback can move the menu between the physical read and delivery.
    // Reject stale short taps too, even though they issue no scene command.
    if ((action!=Action::None || resolver.tap() || (!pending && resolver.holding())) &&
        (owner.serial!=g_studio.serial || owner.ticket!=g_commission.ticket ||
         owner.revision!=g_padRevision || owner.generation!=visit.generation ||
         panel!=g_ui.currentPanel() || (root && !g_ui.sceneRoot()) ||
         !ActivityControls::desktopFocused() || !visit.sameWorld())) {
        stop();
        return;
    }
    if (pending && !resolver.holding()) {
        const auto direction=std::exchange(pending,uint16_t{});
        g_ui.extraLeft(false,root && !extra && resolver.tap()==direction,direction);
    }
    if (root && !extra && !pending && resolver.holding()) {
        pending=resolver.holding();
        g_ui.extraLeft(true,false,pending);
    }
    if (action==Action::None) return;
    if (action==Action::End) {
        if (!extra) g_ui.pushCommand({Cmd::END_SCENE});
        return;
    }
    if (!hidden) return;
    switch (action) {
    case Action::Slower: case Action::Faster:
        g_ui.pushCommand({Cmd::SPEED_DELTA,action==Action::Faster?1:-1});
        break;
    case Action::Auto: g_ui.pushCommand({Cmd::TOGGLE_AUTOMODE}); break;
    case Action::FreeCam: g_ui.pushCommand({Cmd::TOGGLE_FREECAM}); break;
    case Action::Cinema: togglePadCinema(); break;
    case Action::Swap: g_ui.pushCommand({Cmd::SWAP_ROLES}); break;
    case Action::Explore:
        refreshDetectedLanguageFromGame();
        g_ui.openPanel(Panel::SEARCH_MENU);
        syncKbFilterMode();
        g_viewDirty=true;
        break;
    case Action::Hide:
        g_hudVisible.store(!g_hudVisible.load(std::memory_order_relaxed),std::memory_order_relaxed);
        g_ui.toggleHud();
        syncKbFilterMode();
        break;
    default: break;
    }

}
