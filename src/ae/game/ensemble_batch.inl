// SPDX-License-Identifier: GPL-3.0-only
// Adapted from charleskleinman/OStimGTA src/undress_metaped.h, v5.5.0
// 169461ba1d18dd847af510206cea39a13f55202b (2026-12-27).
// Included in ostim::metaped_detail after g_savedWardrobes. A cached handle
// alone is not permission to put clothes on the next occupant of that handle.
inline bool sameWardrobe(Ped p,const SavedWardrobe& saved) {
    return p.valid() && nat::doesEntityExist(p) && saved.model && saved.resolved &&
           saved.model==nat::getEntityModel(p) && saved.resolved==guardedResolve(p.a,p.b);
}

inline bool attachWardrobe(Ped p,SavedWardrobe& saved) {
    if (saved.resolved) return sameWardrobe(p,saved);
    const uint64_t model=nat::getEntityModel(p),resolved=guardedResolve(p.a,p.b);
    if (!resolved || !model || model==UINT64_MAX) return false;
    saved.model=model;
    saved.resolved=resolved;
    return true;
}

inline bool wardrobeOwner(AeActor actor) {
    const auto it=g_savedWardrobes.find({actor.a,actor.b});
    return it!=g_savedWardrobes.end() && actor.model==it->second.model &&
           sameWardrobe(Ped{actor.a,actor.b},it->second);
}

// Query and submit under the engine lock. Yield only after releasing it.
// A native batch accepts item hashes, never indices from the UI.
inline bool submitWardrobe(Ped ped,const std::vector<SavedPieceKey>& pieces,bool add) {
    if (!g_canKind3Req || pieces.empty() || pieces.size()>kMaxComp) return false;
    std::vector<ItemPackPair> adds;
    std::vector<uint32_t> removes;
    for (const auto& piece:pieces) {
        if (!piece.item) return false;
        if (add) adds.push_back({piece.item,static_cast<uint32_t>(piece.keyLo>>32)});
        else removes.push_back(piece.item);
    }
    ae::runtime::WardrobeScope::resume();
    uint64_t cped=0,meta=0;
    if (!getObjects(ped,&cped,&meta)) return false;
    ScopedEngineLock lock;
    if (!lock.locked || guardedResolveSeh(ped.a,ped.b)!=cped ||
        !readable(cped+kEcsOff,4)) return false;
    uint32_t ecs=0;
    std::memcpy(&ecs,reinterpret_cast<const void*>(cped+kEcsOff),4);
    if (!ecs || guardedMetaSeh(ecs)!=meta || !guardedHasKind3Seh(meta)) return false;
    return guardedKind3BatchSeh(cped,ecs,removes.data(),uint32_t(removes.size()),
                                adds.data(),uint32_t(adds.size()))>0;
}

inline bool waitWardrobe(Ped p,const std::vector<SavedPieceKey>& pieces,bool add,
                         std::vector<WornItem>& worn) {
    // The batch has already been accepted. Only observe the same actor, and
    // return a current snapshot for the caller's exact per-piece comparison.
    constexpr uint32_t limit=ae::runtime::timeouts::wardrobeBatch, step=40;
    const auto start=GetTickCount64();
    for (uint32_t spent=step;spent<=limit;spent+=step) {
        metapedWait(step); // revalidates the entire WardrobeScope chain
        const bool ready=readWorn(p,worn) && nat::isPedReadyToRender(p);
        const bool last=GetTickCount64()-start>=limit || spent+step>limit;
        if (!ready) {
            worn.clear();
            if (last) return false;
            continue;
        }
        // A rendered partial batch can be reconciled once the wait ends.
        if (last) return true;
        const bool done=std::all_of(pieces.begin(),pieces.end(),[&](const auto& item){
            return std::any_of(worn.begin(),worn.end(),[&](const auto& w){
                return w.cat==item.cat && w.item==item.item;
            })==add;
        });
        if (done) return true;
    }
    return false;
}

inline bool exactWardrobePiece(const std::vector<WornItem>& worn,const SavedPieceKey& piece) {
    return std::any_of(worn.begin(),worn.end(),[&](const auto& x){
        return x.item==piece.item && x.cat==piece.cat &&
               (!piece.hasKey || (x.hasKey && x.keyLo==piece.keyLo && x.keyHi==piece.keyHi));
    });
}
