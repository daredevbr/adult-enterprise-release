// Included on the script fiber after visitEffects. Never choose a speaker
// from gender or distance. A group sound is still audible, without lip motion.
static ae::game::VocalSession g_vocals;
static uint64_t g_audioGeneration{};
static bool g_voiceSuspended{};

static ae::game::VoiceOwner currentVoice(Ped ped) {
    if (!ped.valid() || !g_audioGeneration || g_commission.exitSample ||
        (g_commission.ticket && (!ae::runtime::advancing() ||
         g_audioGeneration!=g_commission.r.generation))) return {};
    AeActor member{};
    if (g_commission.quiet()) {
        for (auto id:{g_commission.r.player,g_commission.r.guest})
            if (ped==GameVenue::ref(id)) member=id;
    } else {
        auto& visit=visitEffects::visit;
        if (!g_studio.serial || g_effects.serial!=g_studio.serial ||
            visit.ticket!=g_commission.ticket || visit.generation!=g_audioGeneration) return {};
        const auto* m=visit.find(ped);
        if (!m || (m->player && nat::playerPedId()!=ped)) return {};
        member=m->id;
    }
    if (!member.model || !GameVenue::samePed(member)) return {};
    return {member.a,member.b,member.model,g_audioGeneration,g_commission.ticket,
        g_commission.quiet()?g_commission.ticket:g_studio.serial};
}

static void beginVocals() {
    g_vocals={};
    g_audioGeneration=0;
    g_voiceSuspended=false;
    g_vocals.reset(g_cfg.enableAudioLipSync,int(std::lround(g_cfg.lipSyncStrength*100.f)));
    g_vocals.choices[0]=g_audio.listVoicePacks(false);
    g_vocals.choices[1]=g_audio.listVoicePacks(true);
    for (int i=0;i<2;++i) {
        auto name=ae::game::voice::lower(i?g_cfg.voicePackFemale:g_cfg.voicePackMale);
        for (const auto& p:g_vocals.choices[i])
            if (ae::game::voice::lower(p)==name) { g_vocals.defaults[i]=p; break; }
    }
}

// Drop the clip at the first suspended frame. A stale syllable must not
// reach a resumed session. Nothing is restarted when control returns.
static void tickVocals() {
    if (!g_thread.isActive()) return;
    const bool stopped=g_studio.paused || g_commission.exitSample ||
        (g_commission.ticket && !ae::runtime::advancing());
    if (stopped) {
        if (!g_voiceSuspended) g_audio.stopAll();
        g_audioGeneration=0;
    } else g_audio.tickVoices();
    g_voiceSuspended=stopped;
}

static void refreshVocals() {
    const auto& actors=g_thread.actors();
    g_audioGeneration=ae::game::Generation::read();
    const bool usable=g_audioGeneration && (effectAudio() || effectExpressive()) && !g_studio.paused &&
        !g_commission.exitSample && (!g_commission.ticket || ae::runtime::advancing());
    if (!usable) return;
    g_vocals.update(actors.size(),[&](size_t i) {
        const auto& actor=actors[i];
        return ae::game::VocalSession::Part{currentVoice(actor.ped),actor.isFemale,{},-1};
    });
}

static bool adjustVoice(const ui::UiCommand& cmd) {
    if (g_audioGeneration!=ae::game::Generation::read() || !g_audioGeneration) return false;
    const auto i=size_t(cmd.intValue);
    const auto& members=g_thread.actors();
    if (i>=members.size()) return false;
    auto owner=currentVoice(members[i].ped);
    if (!g_vocals.adjust(cmd.voiceRevision,i,owner,cmd.intArg,cmd.subArg,
                         g_cfg.enableAudioLipSync,int(std::lround(g_cfg.lipSyncStrength*100.f)))) return false;
    return true;
}

static ae::game::VoicePose lipSample(Ped ped) {
    if (!effectAudio() || !g_vocals.enabled || g_studio.paused || !effectExpressive()) return {};
    const auto who=currentVoice(ped);
    const auto* part=g_vocals.lookup(who);
    if (!part || part->volume==0) return {};
    return g_audio.sampleVoice(who);
}
