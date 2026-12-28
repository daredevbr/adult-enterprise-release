// Adult Enterprise. Included by the script fiber, after commission.inl and
// interactive.inl. The renderer receives only the copied State and Pose.
namespace visitEffects {
namespace fx=ae::game::effects;

// VISE v1.1.0, docs/re-deep/wardrobe-ped-models-1.0.2.1.md §3.2.
// The VISE trainer passes percentages to SET_PED_SWEAT. There is no
// symmetric readback for the game's three wetness channels.
constexpr uint64_t getSweat=0x3EBFABE9D5A7677Eull;
constexpr uint64_t setSweat=0xA69C82E0D84FBFA0ull;
constexpr uint64_t clearSweat=0xEBD9415696ACCF5Cull;

static float readSurface(Ped p) { return vh::invoke<float>(getSweat,p); }
static void writeSurface(Ped p,float amount) {
    if (amount>0.f) vh::invoke<void>(setSweat,p,amount);
    else vh::invoke<void>(clearSweat,p);
}
static uint64_t liveBinding(Ped p) {
    return garments::md::initMetaPed() ? garments::md::guardedResolve(p.a,p.b) : 0;
}

struct Member {
    AeActor id{};
    uint64_t binding{};
    bool player{},filmApplied{};
    fx::Skin skin{};
    fx::Motion motion{};

    Ped ped() const { return GameVenue::ref(id); }
    void surface(float desired) {
        if (skin.lost || (!skin.written && desired==0.f)) return;
        const auto p=ped();
        if (!GameVenue::samePed(id) || (player && nat::playerPedId()!=p) ||
            (binding && binding!=liveBinding(p)) ||
            !safety::isAdultLivingHumanPed(p)) {
            skin.lost=true;
            return;
        }
        skin.set(desired,[p] { return readSurface(p); },[p](float amount) { writeSurface(p,amount); });
    }
};

struct Visit {
    uint64_t ticket{}, generation{};
    Member members[skel::kMaxActors]{};
    float interval{}, rate{1.f};
    bool receiver{};

    Member* find(Ped p) {
        for (auto& m:members) if (m.id.model && m.ped()==p) return &m;
        return nullptr;
    }
    bool owns() const {
        return g_effects.serial && g_effects.serial==g_studio.serial &&
            ticket==g_commission.ticket && !g_commission.exitSample &&
            (!ticket || (generation && generation==g_commission.r.generation &&
                          ae::runtime::advancing())) && sceneReady();
    }
    bool sameWorld() const {
        return generation && ticket==g_commission.ticket &&
               ae::game::Generation::read()==generation;
    }
    void speed(float value) {
        if (value==1.f && value==rate) return;
        g_thread.setVisualRate(value);
        // A node or actor may have rebound while the rate stayed at 0.5.
        g_skelMgr.setVisualRate(value);
        rate=value;
    }
    void capabilities() {
        const auto& actors=g_thread.actors();
        bool male=false,female=false;
        for (const auto& a:actors) {
            male|=!a.isFemale;
            female|=a.isFemale;
        }
        receiver=male && actors.size()>1;
        auto& s=g_effects.support;
        s.anatomy=male;
        s.fluids=receiver && s.sweat;
        s.inflation=male && female;
    }
    void sync(bool allowSkin) {
        const auto& actors=g_thread.actors();
        for (auto& m:members) {
            if (!m.id.model) continue;
            const auto present=[&](const ThreadActorState& a) { return a.ped==m.ped(); };
            if (std::none_of(actors.begin(),actors.end(),present)) {
                if (allowSkin && m.skin.written && sameWorld()) m.surface(0);
                m={};
            }
        }
        for (const auto& a:actors) {
            if (find(a.ped) || !a.ped.valid() || !nat::doesEntityExist(a.ped)) continue;
            for (auto& m:members) if (!m.id.model) {
                m.id={a.ped.a,a.ped.b,nat::getEntityModel(a.ped)};
                m.player=a.isPlayer;
                if (!ticket && generation && !a.spawnedByOStim && g_effects.support.sweat)
                    m.binding=liveBinding(a.ped);
                break;
            }
        }
        capabilities();
    }
} static visit;

static void tint(const ThreadActorState& a,double now,float power) {
    if (!(power>0.f) || !std::isfinite(a.excitement)) return;
    ae::game::eyes::Frame frame{};
    if (!g_skelMgr.readEyes(a.ped,now,frame)) return;
    const float vitality=a.isClimaxing?1.f:std::clamp(a.excitement*.01f,0.f,1.f);
    const float intensity=power*fx::Motion::ease(vitality)*.38f;
    if (!(intensity>.001f)) return;
    auto cheek=[&](int i) { return frame.origin[i]+.045f*frame.forward[i]-.042f*frame.up[i]; };
    if (!nat::drawLightWithRange({cheek(0),cheek(1),cheek(2)},255,68,54,.14f,intensity))
        g_effects.support.blush=false;
}
} // namespace visitEffects

#include "aftereffects.inl"

static bool effectExpressive() { return g_effects.serial?g_effects.fx.expressive:g_cfg.enableFacial; }
static float effectIntensity() { return g_effects.serial?g_effects.fx.expressiveness*.01f:g_cfg.facialIntensity; }
static bool effectPeakFace() { return !g_effects.serial || g_effects.fx.peakFace; }
static bool effectGaze() { return !g_effects.serial || g_effects.fx.gaze; }
static bool effectAudio() { return g_effects.serial?g_effects.fx.audio:g_cfg.enableAudio; }
static ae::game::effects::Pose effectPose(Ped p) {
    if (!g_effects.serial || g_effects.serial!=g_studio.serial ||
        visitEffects::visit.ticket!=g_commission.ticket) return {};
    const auto* m=visitEffects::visit.find(p);
    return m?m->motion.pose(g_effects.fx):ae::game::effects::Motion{}.pose(g_effects.fx);
}

static void applyEffects() {
    const auto defaults=ae::game::effects::Settings::from(g_cfg);
    const auto& f=g_effects.serial?g_effects.fx:defaults;
    const auto& rules=g_effects.extra?g_effects.baseline:f;
    g_thread.setSceneEffects(rules.climax,rules.recovery,f.foley,rules.clean,
                             !g_effects.extra && f.edging,f.afterglow);
    g_thread.setAutoSpeedControl(f.autoSpeedControl);
    skel::g_enableContactIK.store(f.hands,std::memory_order_relaxed);
    skel::g_enableHeadIK.store(f.head,std::memory_order_relaxed);
    skel::g_enableLegIK.store(f.feet,std::memory_order_relaxed);
    skel::g_enableBodyPhysics.store(f.physics,std::memory_order_relaxed);
    skel::g_bodyPhysicsStrength.store(f.physicsPower,std::memory_order_relaxed);
    face_driver::setEnabled(f.expressive && g_cfg.useNativeMood && g_exprHookOk);
    g_facial.setIntensity(effectIntensity());
    g_audio.setVolume(f.volume*.01f);
    g_audio.setMoanVolume(f.voice*.01f);
    g_audio.setSfxVolume(f.sfx*.01f);
    g_audio.setMuted(!f.audio);
}

static void beginEffects() {
    using namespace visitEffects;
    visit={};
    visit.ticket=g_commission.ticket;
    visit.generation=visit.ticket?g_commission.r.generation:ae::game::Generation::read();
    fx::Support support{};
    support.sweat=visit.generation && nativeExists(getSweat) &&
                  nativeExists(setSweat) && nativeExists(clearSweat);
    support.clean=nativeExists(nid::CLEAR_PED_ENV_DIRT)!=FALSE;
    support.blush=g_studio.lighting;
    support.audio=g_audio.isReady();
    g_effects.begin(g_studio.serial,g_cfg,support,visit.ticket!=0);
    visit.sync(false);
    applyEffects();
}

// Capture the source and target from this node before an automatic climax
// transition can replace their roles. Never guess from a nearby actor.
static void onEffectPeak(int index) {
    auto& v=visitEffects::visit;
    const auto& f=g_effects.fx;
    if ((!f.fluids && !f.inflation) || g_studio.paused || !v.owns()) return;
    const auto& actors=g_thread.actors();
    if (index<0 || size_t(index)>=actors.size()) return;
    const auto& a=actors[size_t(index)];
    const int target=a.penisTargetSlot;
    if (a.isFemale || !a.isClimaxing || (a.penisTargetMode!=4 && a.penisTargetMode!=5) ||
        target<0 || target==index || size_t(target)>=actors.size() || !hasExposedRig(a.ped)) return;
    const auto& other=actors[size_t(target)];
    if (auto* receiver=v.find(other.ped)) {
        receiver->filmApplied=false;
        receiver->motion.start(f,other.isFemale && a.penisTargetMode==4);
    }
}

static bool adjustEffects(uint64_t serial,int row,int dir) {
    auto& v=visitEffects::visit;
    if (!v.owns() || !g_effects.adjust(serial,row,dir)) return false;
    for (auto& m:v.members) m.motion.advance(g_effects.fx,0.f,true);
    applyEffects();
    if (!g_effects.fx.slow) v.speed(1);
    v.interval=0;
    return true;
}

static void tickEffects(float dt) {
    auto& v=visitEffects::visit;
    if (!g_effects.serial || !v.owns()) return;
    v.sync(true);
    const auto& f=g_effects.fx;
    const double now=skel::math::qpcSeconds();
    bool peak=false;
    v.interval-=std::isfinite(dt)?std::clamp(dt,0.f,.25f):0.f;
    const bool refresh=v.interval<=0 && g_effects.support.sweat;
    if (refresh) {
        v.interval=.15f;
        if (!v.sameWorld()) {
            // A return to the same save later must not rearm old writes.
            g_effects.support.sweat=g_effects.support.fluids=false;
            for (auto& m:v.members) m.skin.lost=true;
        }
    }
    for (const auto& a:g_thread.actors()) {
        peak|=a.isClimaxing;
        if (f.blush && g_effects.support.blush) visitEffects::tint(a,now,f.blushPower);
        if (auto* m=v.find(a.ped)) {
            m->motion.advance(f,dt,g_studio.paused || g_thread.waitingForChoice());
            if (refresh && g_effects.support.sweat) {
                m->surface(m->motion.surface(f,a.excitement));
                m->filmApplied=f.marks && m->skin.written && !m->skin.lost &&
                               m->motion.surface(f,0)>m->skin.base;
            }
        }
    }
    v.speed(ae::game::effects::rate(g_effects,peak));
}

static void endEffects(bool restore=true) {
    if (!g_effects.serial) return;
    auto& v=visitEffects::visit;
    if (restore) {
        if (g_effects.support.sweat && v.sameWorld()) {
            const auto* lead=visitEffects::eligibleLead(v);
            for (auto& m:v.members)
                if (m.skin.written && !(lead && visitEffects::retain(*lead,m))) m.surface(0);
        }
        v.speed(1);
    }
    if (!g_effects.fx.audio) g_audio.stopAll();
    v={};
    g_effects.end();
    applyEffects();
}
