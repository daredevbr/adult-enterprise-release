#include "posture.hpp"
#include <algorithm>
#include <tuple>

namespace ae::pose {
namespace {
// Normalize display labels only. This must never be applied to paths or IDs.
std::string label(std::string_view raw) {
    if (raw.size()>128) return {};
    std::string out;
    for (char c:raw) {
        if (c==' ' || c=='_' || c=='-' || c=='\t' || c=='\r' || c=='\n') continue;
        if (c>='A' && c<='Z') c=char(c-'A'+'a');
        if ((c<'a'||c>'z') && (c<'0'||c>'9')) return {};
        out+=c;
    }
    return out;
}

bool known(const Formation& slots) {
    return !slots.empty() && std::all_of(slots.begin(),slots.end(),[](auto& p){
        return p.base!=Base::unknown;
    });
}
bool valid(const Motion& motion,size_t count) {
    return !motion.action.empty() && size_t(motion.from)<count && size_t(motion.to)<count;
}
}

bool matches(Posture a,Posture b) {
    if (a.layer==Layer::unspecified || b.layer==Layer::unspecified)
        a.layer=b.layer=Layer::unspecified;
    return a==b;
}

// Height is a navigation hint, never an eligibility test. Seated and squatting
// are branches at the same height. Poses without a height remain browsable.
int height(Base base) {
    switch (base) {
        case Base::standing: return 0;
        case Base::kneeling: return 1;
        case Base::sitting: case Base::squatting: return 2;
        case Base::fours: return 3;
        case Base::back: case Base::front: case Base::side: case Base::bottom: return 4;
        default: return -1;
    }
}

std::vector<Posture> adjacent(Posture from,std::vector<Posture> available) {
    const int level=height(from.base);
    int down=5,up=-1;
    // The direction of travel out of a prone pose follows the same rule
    // as entering it. A pack need not tag lyingFront with facingAway.
    const bool away=from.base==Base::front || (from.base!=Base::back && from.away);
    const auto preferred=away?Base::front:Base::back;
    for (auto p:available) {
        const int next=height(p.base);
        if (next<0 || matches(from,p)) continue;
        if (next>level) down=std::min(down,next);
        if (next<level) up=std::max(up,next);
    }
    std::erase_if(available,[&](Posture p) {
        if (p.base==Base::unknown || matches(from,p)) return true;
        const int next=height(p.base);
        if (level<0 || next<0 || next==level) return false;
        // The studio keeps two explicit downward shortcuts even when the
        // catalog also offers the intervening step.
        const bool shortcut=(from.base==Base::kneeling && p.base==Base::fours) ||
                            (from.base==Base::squatting && p.base==preferred);
        if (next!=down && next!=up && !shortcut) return true;
        // The other direction is still in More poses, never substituted.
        return (p.base==Base::front || p.base==Base::back) && p.base!=preferred;
    });
    auto priority=[&](Posture p) {
        auto turned=from;
        turned.away=!from.away;
        const int next=height(p.base);
        const bool travel=level>=0 && next>=0 && next!=level;
        const bool turn=matches(turned,p);
        const bool reverse=travel && next!=4 && p.away!=away;
        const bool side=travel && next==4 && p.base!=preferred;
        const bool variant=p.bent!=from.bent || p.raised!=from.raised ||
                           p.inverted!=from.inverted || p.layer!=from.layer;
        const int order=turn?3:!travel?4:next<level?2:next==down?0:1;
        return std::tuple{reverse || side,variant,order,p.away!=away,p.base!=Base::squatting,p};
    };
    std::sort(available.begin(),available.end(),[&](auto a,auto b){return priority(a)<priority(b);});
    available.erase(std::unique(available.begin(),available.end()),available.end());
    return available;
}

Posture read(const std::vector<std::string>& labels) {
    Posture p;
    bool top=false,bottom=false,kneel=false,fours=false;
    auto set=[&](Base next){
        if (p.base!=Base::unknown && p.base!=next) return false;
        p.base=next;
        return true;
    };
    for (auto& raw:labels) {
        auto t=label(raw);
        if (t=="ontop") top=true;
        else if (t=="onbottom") bottom=true;
        else if (t=="facingaway") p.away=true;
        else if (t=="bendover" || t=="bentover") p.bent=true;
        else if (t=="suspended") p.raised=true;
        else if (t=="upsidedown") p.inverted=true;
        else if (t=="kneeling") kneel=true;
        else if (t=="allfours" || t=="onallfours") fours=true;
        else if (t=="standing") { if (!set(Base::standing)) return {}; }
        else if (t=="sitting" || t=="seated") { if (!set(Base::sitting)) return {}; }
        else if (t=="squatting") { if (!set(Base::squatting)) return {}; }
        else if (t=="lyingback" || t=="lyingonback" || t=="supine") { if (!set(Base::back)) return {}; }
        else if (t=="lyingfront" || t=="lyingonfront" || t=="prone") { if (!set(Base::front)) return {}; }
        else if (t=="lyingside" || t=="lyingonside") { if (!set(Base::side)) return {}; }
        else if (t=="lyingbottom") { if (!set(Base::bottom)) return {}; }
        else if (t=="handstanding" || t=="handstand") { if (!set(Base::handstand)) return {}; }
        else if (t=="crab") { if (!set(Base::crab)) return {}; }
    }
    // "All fours" can explicitly include both kneeling and bending.
    if (fours) {
        if (!set(Base::fours)) return {};
        p.bent=false;
    } else if (kneel && !set(Base::kneeling)) return {};
    if (top && bottom) return {};
    p.layer=top?Layer::top:bottom?Layer::bottom:Layer::unspecified;
    if (p.base==Base::unknown && p.raised) p.base=Base::suspended;
    if (p.base==Base::unknown && p.inverted) p.base=Base::inverted;
    return p;
}

std::string verb(std::string_view raw) {
    auto type=label(raw);
    if (type=="kissing") return "kiss";
    if (type=="hugging") return "hug";
    if (type=="oraljob") return "blowjob";
    if (type=="vaginal") return "vaginalsex";
    if (type=="anal") return "analsex";
    return type;
}

bool canStart(const Offer& offer) {
    if (offer.restricted || offer.stage>1 || !known(offer.slots)) return false;
    if (offer.actions.empty()) return offer.idle;
    return std::all_of(offer.actions.begin(),offer.actions.end(),[&](const Motion& m) {
        return valid(m,offer.slots.size()) && m.from!=m.to &&
            (m.action=="kiss" || m.action=="hug" || m.action=="holdinghand" ||
             m.action=="pattinghead" || m.action=="caress");
    });
}

Menu build(const Formation& origin,const std::vector<Offer>& eligible) {
    Menu result;
    result.moves.resize(origin.size());
    if (origin.empty()) return result;
    // An identifier is scoped by package. Do not pick a winner for collisions.
    std::map<SceneKey,const Offer*> ordered;
    for (auto& offer:eligible) {
        if (offer.slots.size()!=origin.size() || offer.stage>1) continue;
        auto [it,added]=ordered.emplace(offer.key,&offer);
        if (!added) it->second=nullptr;
    }
    for (auto& [key,item]:ordered) {
        if (!item || key.pack.empty() || key.name.empty() || !known(item->slots)) {
            ++result.incomplete;
            continue;
        }
        std::set<Motion> actions;
        for (auto& a:item->actions) if (valid(a,origin.size())) actions.insert(a);
        const bool rest=item->idle && item->actions.empty();
        if (!rest && actions.empty()) {
            ++result.incomplete;
            continue;
        }
        const auto& slots=item->slots;
        const bool same=std::equal(slots.begin(),slots.end(),origin.begin(),matches);
        auto& choices=same?result.current:result.alternatives[slots];
        if (rest) choices.rest.push_back(key);
        for (auto& a:actions) choices.groups[a].push_back(key);
    }
    // Prefer a change in only one participant. A move involving another person
    // is still offered but displayed as a combined choice, never silently applied.
    for (auto& [slots,_]:result.alternatives) {
        for (size_t i=0;i<origin.size();++i)
            if (!matches(origin[i],slots[i])) result.moves[i].push_back(slots);
    }
    auto changes=[&](const Formation& f) {
        size_t count=0;
        for (size_t i=0;i<origin.size();++i) if (!matches(origin[i],f[i])) ++count;
        return count;
    };
    for (auto& list:result.moves)
        std::stable_sort(list.begin(),list.end(),[&](const auto& a,const auto& b) {
            return changes(a)<changes(b);
        });
    return result;
}
}
