// Only the cooperative script calls these functions. No renderer or SDK
// receives a ped handle, a piece key or a pointer into the engine.
namespace garments {
using ae::runtime::EnsembleAction;
using ae::runtime::EnsembleView;
using ae::runtime::FootwearMode;
struct EnsembleRecord {
    Ped ped{};
    uint64_t serial{},ticket{},generation{},model{},resolved{},sampled{};
    EnsembleView view{};
    std::vector<AePiece> original;
};
static std::vector<EnsembleRecord> ensembles;
static void clearEnsembles() { ensembles.clear(); }

static auto findEnsemble(Ped ped) {
    return std::find_if(ensembles.begin(),ensembles.end(),[&](const auto& r){ return r.ped==ped; });
}
static auto ensembleActor(Ped ped) {
    const auto& actors=g_thread.actors();
    const auto* node=g_thread.currentNode();
    if (!g_studio.serial || !g_thread.isActive() || !node || node->isTransition) return actors.end();
    auto it=std::find_if(actors.begin(),actors.end(),[&](const auto& actor){ return actor.ped==ped; });
    const size_t i=static_cast<size_t>(it-actors.begin());
    return i<node->actors.size() && !node->actors[i].noStrip ? it : actors.end();
}
static bool ensembleOwner(AeActor who) {
    const Ped ped{who.a,who.b};
    const auto it=findEnsemble(ped);
    const auto actor=ensembleActor(ped);
    if (it==ensembles.end() || actor==g_thread.actors().end() || it->serial!=g_studio.serial ||
        it->ticket!=g_commission.ticket || it->model!=who.model || !it->generation ||
        !sceneReady() || !safety::isAdultLivingHumanPed(ped) ||
        (actor->isPlayer && nat::playerPedId()!=ped) || nat::getEntityModel(ped)!=who.model ||
        !it->resolved || md::guardedResolve(ped.a,ped.b)!=it->resolved) return false;
    if (it->ticket) return g_commission.scene && it->generation==g_commission.r.generation && canChange(who);
    return !ae::runtime::owns() && ae::game::Generation::read()==it->generation;
}

static bool sampleEnsemble(EnsembleRecord& r) {
    const auto p=r.ped;
    r.sampled=GetTickCount64();
    r.view.available=false;
    if (!ensembleOwner({p.a,p.b,r.model}) || !md::g_canRemove || !nat::isPedReadyToRender(p)) return false;
    std::vector<md::WornItem> worn;
    if (!md::readWorn(p,worn) || worn.empty()) return false;
    const bool skin=md::hasSkinBody(worn),body=nat::isPedAPlayer(p) || md::hasBodyLayers(worn);
    std::vector<AePiece> original;
    uint16_t present=0,visible=0;
    auto add=[&](const auto& item,bool on) {
        const uint16_t group=md::ensembleCategory(item.cat,body,skin);
        if (!group) return true;
        if (!item.item || (item.hasKey && uint32_t(item.keyLo)!=item.item)) return false;
        const AePiece piece{item.hasKey?item.keyLo:item.item,item.hasKey?item.keyHi:0u,item.cat};
        const auto prior=std::find_if(original.begin(),original.end(),[&](const AePiece& x){
            return x.category==item.cat && uint32_t(x.key)==item.item;
        });
        if (prior==original.end()) original.push_back(piece);
        else if (piece.key!=prior->key || piece.variant!=prior->variant) return false;
        present|=group;
        if (on) visible|=group;
        return true;
    };
    for (const auto& item:worn) if (!add(item,true)) return false;
    const auto it=md::g_savedWardrobes.find({p.a,p.b});
    if (it!=md::g_savedWardrobes.end()) {
        if (!md::sameWardrobe(p,it->second)) return false;
        for (const auto& item:it->second.removedItems) if (!add(item,false)) return false;
    }
    if (!present) return false;
    if (!ae::runtime::sameOutfit(r.original,original)) {
        r.original=std::move(original);
        r.view={};
    }
    r.view.available=true;
    r.view.present=present;
    r.view.removed=present&~visible;
    return true;
}

static EnsembleView ensembleView(Ped ped,FootwearMode mode=FootwearMode::Combined) {
    if (!ped.valid() || ensembleActor(ped)==g_thread.actors().end()) return {};
    if (!ensembles.empty() && (ensembles.front().serial!=g_studio.serial ||
        ensembles.front().ticket!=g_commission.ticket)) clearEnsembles();
    auto it=findEnsemble(ped);
    if (it==ensembles.end()) {
        std::erase_if(ensembles,[](const auto& e){
            const auto& actors=g_thread.actors();
            return std::none_of(actors.begin(),actors.end(),[&](const auto& a){ return a.ped==e.ped; });
        });
        if (!sceneReady() || !safety::isAdultLivingHumanPed(ped) || !md::initMetaPed()) return {};
        EnsembleRecord r;
        r.ped=ped;
        r.serial=g_studio.serial;
        r.ticket=g_commission.ticket;
        r.generation=r.ticket?g_commission.r.generation:ae::game::Generation::read();
        r.model=nat::getEntityModel(ped);
        r.resolved=md::guardedResolve(ped.a,ped.b);
        if (!r.generation || !r.model || r.model==UINT64_MAX || !r.resolved) return {};
        ensembles.push_back(std::move(r));
        it=ensembles.end()-1;
        sampleEnsemble(*it);
    } else if (GetTickCount64()-it->sampled>=500) {
        sampleEnsemble(*it);
    }
    return mode==FootwearMode::Combined ? ae::runtime::combinedEnsemble(it->view) : it->view;
}

static bool ensembleCommand(Ped ped,EnsembleAction action,int index,FootwearMode mode=FootwearMode::Combined) {
    auto it=findEnsemble(ped);
    if (it==ensembles.end() || !it->view.available) return false;
    const auto before=it->view;
    const auto outfit=it->original;
    if (!sampleEnsemble(*it) || !ae::runtime::sameOutfit(outfit,it->original) ||
        before.removed!=it->view.removed || before.present!=it->view.present) return false;
    auto next=it->view;
    if (!ae::runtime::selectEnsemble(next,action,index,mode)) return false;
    if (next.removed==before.removed) {
        it->view=next;
        return true;
    }
    const AeActor who{ped.a,ped.b,it->model};
    const auto actor=ensembleActor(ped);
    if (actor==g_thread.actors().end()) return false;
    const auto fem=actor->femaleApp;
    const auto male=actor->maleApp;
    ae::runtime::WardrobeScope scope(ensembleOwner,who);
    if (!g_commission.remember(ped)) return false;
    if (before.removed & ~next.removed) redressPed(ped,next.removed);
    ae::runtime::WardrobeScope::resume();
    const uint16_t take=next.removed & ~before.removed;
    if (take) {
        const bool exposeUpper=(take&ae::runtime::ensembleUpper) &&
            !(next.present&~next.removed&ae::runtime::ensembleUpper);
        const bool exposeLower=(take&ae::runtime::ensembleLower) &&
            !(next.present&~next.removed&ae::runtime::ensembleLower);
        const uint32_t regions=(exposeUpper?1u<<26:0u)|(exposeLower?1u<<22:0u);
        undressPed(ped,regions,false,g_cfg.applyAnatomy,&fem,&male,take);
    }
    ae::runtime::WardrobeScope::resume();
    noteAnatomy(ped);
    if (!md::waitPedReadyToRender(ped,600)) return false;
    it=findEnsemble(ped);
    if (it==ensembles.end() || !sampleEnsemble(*it)) return false;
    const auto& result=it->view;
    const uint32_t mask=ae::runtime::ensembleScriptMask(result.present,result.removed);
    return g_thread.setEnsembleState(ped,mask,result.present==result.removed) &&
           ae::runtime::sameOutfit(outfit,it->original) && result.present==next.present &&
           result.removed==next.removed;
}
} // namespace garments
