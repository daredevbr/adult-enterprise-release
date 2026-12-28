// Script side. The caller has matched the UI serial, scene, owner and actor list.
static bool placementCommand(int actor,int axis,int direction,int step) {
    using namespace ae::game::placement;
    if (axis<0 || axis>int(Axis::Recall) || !g_studio.serial || !sceneReady() ||
        !ActivityControls::desktopFocused()) return false;
    auto& c=g_commission;
    if (!c.ticket) {
        if (ae::runtime::owns()) return false;
        return g_thread.adjustPlacement(actor,Axis(axis),direction,step);
    }
    if (!c.scene || c.r.kind!=AE_EXTRA || !c.playable || !c.live() || !c.pair() ||
        !canChange(c.r.player) || !canChange(c.r.guest)) return false;
    ae::runtime::Plan plan{};
    plan.req=c.r;
    return g_thread.adjustPlacement(actor,Axis(axis),direction,step,[&](Ped p,Vector3 center){
        const auto point=GameVenue::point(center);
        const auto& place=c.reservation.place();
        return canChange(c.participant(p)) && ae::runtime::Space::insidePose(place,point) &&
               ae::runtime::nearPoint(point,place.anchor.at,5,2) &&
               c.reservation.freeSurface(g_venue,plan,point);
    });
}
