#pragma once
#include "posture.hpp"
#include <algorithm>
#include <cstdlib>
#include <iterator>
#include <random>

namespace ae::progression {
enum class Stage { tease, manual, oral, vaginal, anal, unknown };

constexpr Stage next(Stage stage) {
    switch (stage) {
        case Stage::tease: return Stage::manual;
        case Stage::manual: return Stage::oral;
        case Stage::oral: return Stage::vaginal;
        case Stage::vaginal: return Stage::anal;
        default: return Stage::unknown;
    }
}

namespace detail {
// Read only declared actions and playback slots. A hold can accompany an
// action but cannot turn a neutral pose into an interactive opening.
inline Stage inspect(const pose::Offer& offer, Tags* verbs) {
    if (offer.restricted || offer.stage>1 || offer.stage<0 || offer.slots.size()<2 ||
        offer.key.pack.empty() || offer.key.name.empty()) return Stage::unknown;
    for (auto p:offer.slots) if (p.base==pose::Base::unknown) return Stage::unknown;
    Stage result=Stage::unknown;
    for (const auto& m:offer.actions) {
        if (m.from==m.to || size_t(m.from)>=offer.slots.size() || size_t(m.to)>=offer.slots.size())
            return Stage::unknown;
        const auto verb=pose::verb(m.action);
        Stage stage;
        if (verb=="kiss" || verb=="hug" || verb=="caress" || verb=="kissingneck" || verb=="pattinghead" ||
            verb=="cuddling" || verb=="caressing")
            stage=Stage::tease;
        else if (verb=="handjob" || verb=="fingering" || verb=="vaginalfingering" ||
                 verb=="analfingering" || verb=="rubbingclitoris") stage=Stage::manual;
        else if (verb=="blowjob" || verb=="cunnilingus" || verb=="lickingvagina" ||
                 verb=="vulvallicking" || verb=="lickingpenis" || verb=="deepthroat" ||
                 verb=="deepthroating" || verb=="rimjob") stage=Stage::oral;
        else if (verb=="vaginalsex") stage=Stage::vaginal;
        else if (verb=="analsex") stage=Stage::anal;
        else if (verb=="holdinghand" || verb=="holdinghip" || verb=="holdinghead" || verb=="holdingbody" ||
                 verb=="holdingleg" || verb=="holdingarm" || verb=="holdingthigh" ||
                 verb=="holdingchin" || verb=="holdingfoot") continue;
        else return Stage::unknown;
        // Packs often tag a kiss or a hug alongside another action.
        // Such a scene belongs only to that other action, never the opener.
        if (result!=Stage::unknown && result!=stage) {
            if (stage==Stage::tease) continue;
            if (result!=Stage::tease) return Stage::unknown;
            if (verbs) verbs->clear();
        }
        result=stage;
        if (verbs) verbs->insert(verb);
    }
    return result;
}

inline bool away(pose::Posture p) {
    return p.base==pose::Base::front || (p.base!=pose::Base::back && p.away);
}
}

inline Stage classify(const pose::Offer& offer) { return detail::inspect(offer,nullptr); }
inline bool teaser(const pose::Offer& offer) { return classify(offer)==Stage::tease; }

// Height and facing follow the same convention as the manual pose picker.
// Unknown origins carry no preference. Selection never prunes a distant pose.
inline int cost(const pose::Formation& from,const pose::Formation& to) {
    if (from.empty()) return 0;
    int total=0;
    for (size_t i=0;i<std::min(from.size(),to.size());++i) {
        const auto a=from[i],b=to[i];
        if (a.base==pose::Base::unknown || b.base==pose::Base::unknown || pose::matches(a,b)) continue;
        const int h=pose::height(a.base),k=pose::height(b.base);
        if (a.base!=b.base) total+=h<0 || k<0 ? 2 : std::max(1,std::abs(h-k));
        if (detail::away(a)!=detail::away(b) || (a.base==b.base && a.away!=b.away)) total+=2;
        total+=(a.bent!=b.bent)+(a.raised!=b.raised)+(a.inverted!=b.inverted);
        if (a.layer!=b.layer && a.layer!=pose::Layer::unspecified && b.layer!=pose::Layer::unspecified)
            ++total;
    }
    return total;
}

// The caller supplies eligible series heads after catalog, route, track and
// session checks. Return an index into that immutable set. No implicit loop.
template<class URNG>
std::optional<size_t> pick(Stage wanted,const std::vector<pose::Offer>& heads,
                           const pose::Formation& origin,const SceneKey& previous,URNG& rng) {
    if (wanted==Stage::unknown) return {};
    std::map<SceneKey,size_t> unique;
    for (size_t i=0;i<heads.size();++i) {
        auto [it,added]=unique.emplace(heads[i].key,i);
        if (!added) it->second=heads.size(); // ambiguous local ID
    }
    struct Group { std::vector<size_t> indices; std::vector<double> weights; double best{}; };
    std::map<std::string,Group> groups;
    std::optional<size_t> repeat;
    Stage selected=Stage::unknown;
    for (const auto& [key,index]:unique) {
        if (index==heads.size()) continue;
        const auto& offer=heads[index];
        if (!origin.empty() && origin.size()!=offer.slots.size()) continue;
        Tags verbs;
        const auto stage=detail::inspect(offer,&verbs);
        if (stage==Stage::unknown || stage<wanted || stage>selected ||
            (wanted==Stage::tease && stage!=wanted)) continue;
        if (key==previous) { repeat=index; continue; }
        if (stage!=selected) { selected=stage; groups.clear(); }
        const double weight=1.0/(1+cost(origin,offer.slots));
        for (const auto& name:verbs) {
            auto& group=groups[name];
            group.indices.push_back(index);
            group.weights.push_back(weight);
            group.best=std::max(group.best,weight);
        }
    }
    if (groups.empty()) return repeat;
    // Draw a verb, then a set. Adding many variants to a single verb must
    // not crowd out other actions. Every eligible set has a positive weight.
    auto draw=[&](const std::vector<double>& weights) {
        return weights.size()==1 ? size_t{0} :
            std::discrete_distribution<size_t>(weights.begin(),weights.end())(rng);
    };
    std::vector<double> weights;
    for (const auto& [_,group]:groups) weights.push_back(group.best);
    const auto& chosen=std::next(groups.begin(),draw(weights))->second;
    return chosen.indices[draw(chosen.weights)];
}
}
