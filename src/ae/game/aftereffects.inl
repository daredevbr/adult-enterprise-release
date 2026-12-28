// Adult Enterprise. Script fiber only. The game's native sheen already
// follows the live skin while walking. No rig, camera, garment or character
// record is kept open after stopActiveScene returns.
namespace visitEffects {
using Residual=fx::Residual;
static Residual remaining[2]; // active protagonist and verified story partner
static uint64_t lastSample{};

// VISE 1.1.0, sdk/include/vise_natives.hpp.
constexpr uint64_t inWater=0x53BB98DC221A3EDAULL;
constexpr uint64_t switching=0xAD6886E212DF34E0ULL;

static bool freeWorld() {
    using namespace ae::game::ids;
    for (auto id:{inWater,switching,GET_GAME_TIMER,IS_PED_SWIMMING,getSweat,setSweat,clearSweat})
        if (!nativeExists(id)) return false;
    if (vh::invoke<BOOL>(switching) || GetModuleHandleW(L"OStimGTA.asi")) return false;
    const auto query=ae::game::Generation::resolve();
    vise_gameui_api_v1 ui{};
    int32_t busy=-1;
    return query && query(&ui,sizeof(ui)) && ui.ctx && ui.available &&
           ui.version==VISE_GAMEUI_API_VERSION &&
           ui.size>=offsetof(vise_gameui_api_v1,mission_flag_get)+sizeof(ui.mission_flag_get) &&
           ui.mission_flag_get && ui.mission_flag_get(ui.ctx,&busy)==VISE_OK && busy==0;
}

static bool wash(Ped p) {
    return vh::invoke<BOOL>(inWater,p) || vh::invoke<BOOL>(ae::game::ids::IS_PED_SWIMMING,p);
}

static const Member* eligibleLead(Visit& v) {
    if (v.ticket || !g_effects.fx.fluids || !g_effects.fx.marks || !g_effects.fx.afterScene || !v.owns() ||
        ae::runtime::owns() || ae::runtime::allowReturn() || !freeWorld()) return nullptr;
    const auto* lead=v.find(nat::playerPedId());
    return lead && lead->player && lead->binding ? lead : nullptr;
}

static Residual::Actor identity(const Member& m) {
    return {m.id.a,m.id.b,m.id.model,m.binding};
}

static bool stillBound(const Residual::Actor& actor) {
    const Ped p{actor.a,actor.b};
    return actor.valid() && GameVenue::samePed({p.a,p.b,actor.model}) &&
           safety::isAdultLivingHumanPed(p) && liveBinding(p)==actor.binding;
}

static bool present(const Residual::Key& key) {
    const auto& p=key.player;
    const auto& s=key.subject;
    const Ped lead{p.a,p.b},other{s.a,s.b};
    if (nat::playerPedId()!=lead || !stillBound(p) || !nat::isPedAPlayer(lead)) return false;
    if (p==s) return true;
    // Never extend a guest, a temporary stand-in or an actor claimed by
    // another script. A story partner needs the full inverse live mapping.
    using namespace ae::game::ids;
    return lead!=other && stillBound(s) && nativeExists(IS_ENTITY_A_MISSION_ENTITY) &&
           !vh::invoke<BOOL>(IS_ENTITY_A_MISSION_ENTITY,other) &&
           GameVenue::storyPair({p.a,p.b,p.model},{s.a,s.b,s.model});
}

static void sampleResidual(Residual& entry,uint32_t now,bool release) {
    const auto& s=entry.key.subject;
    const Ped p{s.a,s.b};
    entry.update(entry.key,now,release || wash(p),[p] { return readSurface(p); },
                 [p](float value) { writeSurface(p,value); });
}

static bool retain(const Member& lead,Member& member) {
    if (!member.filmApplied || !member.binding) return false;
    const Residual::Key key{g_studioSerial,visit.generation,identity(lead),identity(member)};
    auto& entry=remaining[&lead==&member?0:1];
    const auto now=vh::invoke<uint32_t>(ae::game::ids::GET_GAME_TIMER);
    if (entry.active() || !present(key) ||
        !entry.take(key,now,g_effects,member.motion,member.skin)) return false;
    // Strip only our exertion component before releasing the active scene.
    sampleResidual(entry,now,false);
    member.skin={};
    return true;
}

static void advanceResidual(bool release) {
    if (!remaining[0].active() && !remaining[1].active()) return;
    // Pending comes before the first commission tick. Give back the channel
    // before that tick can reserve or move either participant.
    release=release || ae::runtime::allowReturn();
    const bool occupied=g_commission.ticket || g_thread.isActive() || g_studio.serial ||
                        g_effects.serial || ae::runtime::owns();
    const auto stamp=GetTickCount64();
    if (!occupied && !release && stamp-lastSample<150) return;
    lastSample=stamp;
    const auto generation=!occupied && freeWorld()?ae::game::Generation::read():0;
    const auto now=generation?vh::invoke<uint32_t>(ae::game::ids::GET_GAME_TIMER):0u;
    for (auto& entry:remaining) {
        if (!entry.active()) continue;
        if (!generation || generation!=entry.key.generation || g_studioSerial!=entry.key.serial ||
            !present(entry.key)) {
            entry={};
            continue;
        }
        sampleResidual(entry,now,release);
    }
}
} // namespace visitEffects

static void tickAfterEffects()   { visitEffects::advanceResidual(false); }
static void finishAfterEffects() { visitEffects::advanceResidual(true); }
