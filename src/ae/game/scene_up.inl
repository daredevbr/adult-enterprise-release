// OP-052. The launcher can translate the keyboard arrow to the phone even
// with no physical pad. Run on the script fiber, after the phone snapshot.
static void tickSceneUp() {

    struct Owner {
        uint64_t scene{},ticket{},generation{};
        bool operator==(const Owner&) const = default;
    };
    static Owner held;
    const auto& visit=visitEffects::visit;
    const Owner now{g_studio.serial,g_commission.ticket,visit.generation};
    const bool continuing=held==now;
    held={};
    if (!now.scene || now.scene!=g_effects.serial || !now.generation || visit.ticket!=now.ticket ||
        !g_providerReady.load(std::memory_order_acquire)) return;

    const auto panel=g_ui.currentPanel();
    const bool hidden=panel==ui::UiPanel::NONE || panel==ui::UiPanel::HUD_ONLY;
    const bool active=panel==ui::UiPanel::STUDIO_MENU || panel==ui::UiPanel::SCENE_MENU ||
                      (hidden && g_freeCam.isActive());
    if (!active && !(hidden && continuing)) return;
    const auto& phone=ae::og::router();
    if (g_phoneActive.load(std::memory_order_acquire) || phone.phone || phone.shown ||
        phone.legacy || phone.offline || phone.generation!=now.generation ||
        !ActivityControls::desktopFocused() ||
        (now.ticket ? !ae::runtime::advancing() : ae::runtime::owns() || ae::runtime::allowReturn()) ||
        !sceneReady()) return;

    // After hiding the panel, finish only a press acquired in this scene.
    // No background key polling, rebind, device enumeration or pad capture.
    const bool down=(shortcutState(VK_UP)&0x8000)!=0;
    if (!active && !down) return;
    if (down) held=now;

    // ViceHook 0.34.0 clears this game-only mask before each script pass.
    // Ask for a single key, leaving the keyboard visible to AE itself.
    using BlockKey=void (*)(int);
    if (const auto dll=GetModuleHandleW(L"ViceHook.dll"))
        if (const auto block=std::bit_cast<BlockKey>(GetProcAddress(dll,"blockGameKey")))
            block(VK_UP);

    constexpr auto disable=ae::game::ids::DISABLE_CONTROL_ACTION;
    if (!down || !nativeExists(disable)) return;
    for (int group:{0,2}) {
        vh::invoke<void>(disable,group,joaat("INPUT_PHONE"),TRUE);
        vh::invoke<void>(disable,group,joaat("INPUT_CELLPHONE_UP"),TRUE);
    }

}
