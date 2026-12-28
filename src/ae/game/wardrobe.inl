// Included by the game composition root. Only the cooperative script may touch MetaPed.
namespace garments {
namespace md = ostim::metaped_detail;
using ae::runtime::Closet;
using ae::runtime::U32;
using ae::runtime::Id;
template<size_t N> static bool contains(const U32 (&list)[N],U32 key) {
    return std::find(std::begin(list),std::end(list),key)!=std::end(list);
}
static bool garment(U32 category) {
    return contains(md::kTorsoCats,category) || contains(md::kLowerCats,category) ||
           contains(md::kFeetCats,category) || contains(md::kHandsCats,category) ||
           contains(md::kHeadgearCats,category) || category==0x284F1925 || category==0xE42FA6F7;
}
static int resolve(AePiece& p) {
    alignas(16) uint8_t bytes[16]{};
    auto pack=U32(p.key>>32);
    int rc=md::guardedBuild(U32(p.key),(p.variant>>4)&15u,pack ? pack : md::kBasePack,bytes);
    if (rc!=1) return -1;
    U32 item{};
    std::memcpy(&item,bytes,sizeof(item));
    // A successful call only means the lookup ran. Before the donor model
    // streams in, the returned key can be empty or point to another item.
    if (item!=U32(p.key)) return 0;
    if (!p.variant) {
        bytes[10]=0x0F;
        Id key{};
        std::memcpy(&key,bytes,8);
        if (pack && key!=p.key) return -1;
        p.key=key;
        std::memcpy(&p.variant,bytes+8,4);
    }
    return p.variant ? 1 : -1;
}
static int read(Ped ped,const Closet& closet,AePiece* out,U32 capacity,bool scene=false) {
    std::vector<md::WornItem> worn;
    if (!md::initMetaPed() || !md::readWorn(ped,worn) || worn.empty()) return -1;
    U32 n=0;
    for (auto& entry:worn) {
        // The internal receipt covers accessories and base pieces that Estúdio
        // may change. The public wardrobe query keeps its original scope.
        if (!garment(entry.cat) && !closet.includes(entry.item) &&
            !(scene && md::ensembleCategory(entry.cat,true,true))) continue;
        if (n>=capacity || !entry.cat || !entry.item) return -1;
        AePiece p{entry.item,0,entry.cat};
        if (entry.hasKey && entry.keyLo && entry.keyHi) {
            if (U32(entry.keyLo)!=entry.item) return -1;
            p={entry.keyLo,entry.keyHi,entry.cat};
        } else if (resolve(p)!=1) return -1;
        out[n++]=p;
    }
    return int(n);
}
struct Streaming {
    std::vector<Id> requested;
    Id retry{}, release{}, world{};
    void refresh(Id generation,Id now) {
        if (!generation || generation!=world) {
            requested.clear();
            retry=release=0;
            world=generation;
        } else if (!requested.empty() && now>=release) {
            for (auto model:requested) nat::setModelAsNoLongerNeeded(model);
            requested.clear();
        }
    }
    void prime(const Closet& c) {
        auto now=GetTickCount64();
        if (now<retry) return;
        retry=now+850;



        for (Id model:c.donors) {
            if (!nat::isModelAPed(model)) continue;



            if (!nat::hasModelLoaded(model)) {
                if (requested.size()<AE_MAX_DONORS &&
                    std::find(requested.begin(),requested.end(),model)==requested.end()) {
                    requested.push_back(model);
                    nat::requestModel(model);
                }
                continue;
            }



            if (!md::g_canPin) continue;
            U32 number{}, look{};
            alignas(16) uint8_t key[16]{};
            if (md::guardedModel(model,&number)!=1 || md::guardedLook(number,0,key)<0) continue;
            std::memcpy(&look,key,4);
            if (look) {
                if (md::guardedRequest(key)<0) break;



            }
        }
        if (!requested.empty()) release=now+6500;




    }
    int prepare(AePiece& p,const Closet& closet) {
        if (!md::initMetaPed() || !U32(p.key) ||
            (!garment(p.category) && !closet.includes(U32(p.key)))) return -1;
        const auto status=resolve(p);
        if (status==0) {
            if (!closet.includes(U32(p.key)) || closet.donors.empty()) return -1;
            prime(closet);
            return 0;
        }
        if (status<0) return -1;
        alignas(16) uint8_t bytes[16]{};
        std::memcpy(bytes,&p.key,8);
        std::memcpy(bytes+8,&p.variant,4);
        auto ready=md::guardedResident(bytes);
        if (ready==1) return 1;
        if (ready<0 || md::guardedRequest(bytes)<0) return -1;
        return 0;
    }
};
static int apply(Ped ped,const AeOutfit& cmd) {
    if (!nat::isPedReadyToRender(ped)) return AE2_LOADING;
    U32 removed=0,worn=0;
    for (;removed<cmd.removeCount;++removed)
        if (!nat::takeOffMetaPedItem(ped,cmd.remove[removed])) break;
    if (removed==cmd.removeCount) {
        for (;worn<cmd.wearCount;++worn) {
            auto& p=cmd.wear[worn];
            if (!nat::wearMetaPedPiece(ped,p.key,p.variant,true)) break;
        }
        if (worn==cmd.wearCount) return AE2_OK;
    }
    // Compensate only our changes. The consumer still verifies the next read and keeps the civil backup.
    for (U32 i=worn;i>0;--i) nat::takeOffMetaPedItem(ped,U32(cmd.wear[i-1].key));
    if (removed || worn) for (U32 i=0;i<cmd.expectedCount;++i) {
        auto& p=cmd.expected[i];
        nat::wearMetaPedPiece(ped,p.key,p.variant,true);
    }
    return AE2_FAILED;
}
}

namespace garments {
// Only actors actually changed by this commission need a wardrobe receipt.
// Original game outfits and the consumer's civil backup stay outside the ASI.
struct SceneLook {
    AeActor actor{};
    std::vector<AePiece> before;
    bool remember(AeActor who,const Closet& closet) {
        if (actor.model) return ae::runtime::same(actor,who);
        Ped ped{who.a,who.b};
        if (hasSavedWardrobe(ped)) return false;
        before.resize(AE_MAX_PIECES);
        int n=read(ped,closet,before.data(),AE_MAX_PIECES,true);
        if (n<0) { before.clear(); return false; }
        before.resize(size_t(n));
        actor=who;
        return true;
    }
    bool matches(const Closet& closet) const {
        const Ped ped{actor.a,actor.b};
        AePiece result[AE_MAX_PIECES]{};
        if (!nat::isPedReadyToRender(ped)) return false;
        const auto n=read(ped,closet,result,AE_MAX_PIECES,true);
        return n>=0 && ae::runtime::sameOutfit(before,{result,size_t(n)});
    }
};
}
