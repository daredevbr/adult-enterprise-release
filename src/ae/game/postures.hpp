#pragma once
#include "ae/core/progression.hpp"
#include "ae/game/interactions.hpp"
#include "ae/game/playlist.hpp"
#include <limits>

namespace ae::game {
struct Draw {
    using result_type=uint64_t;
    static constexpr result_type min() { return 0; }
    static constexpr result_type max() { return std::numeric_limits<result_type>::max(); }
    result_type operator()() const { return ostim::rng::nextU64(); }
};

// A tender head may lead straight into another activity. Only use a complete
// introduction that remains a tease even if the player never touches a key.
inline bool introduction(const lists::Graph& graph,const Cast& cast,const lists::Node& node) {
    if (node.seqPos>1 || !progression::teaser(describe(node))) return false;
    const auto series=lists::series(graph,cast,node);
    if (series.empty()) return false;
    const auto* previous=&node;
    for (size_t i=1;i<series.size();++i) {
        const auto* step=lists::resolve(graph,series[i]);
        if (!lists::canReach(graph,cast,previous,step)) return false;
        auto action=describe(*step);
        action.stage=1; // inspect the actions, never offer this part as a head
        if (!progression::teaser(action)) return false;
        previous=step;
    }
    return true;
}

inline std::vector<const lists::Node*> openings(const lists::Graph& graph,const Cast& cast) {
    std::vector<const lists::Node*> entries;
    if (cast.female.size()<2) return entries;
    for (auto* n:graph.getNodesFor(int(cast.female.size()),cast.support))
        if (introduction(graph,cast,*n)) entries.push_back(n);
    return entries;
}

inline const lists::Node* chooseOpening(const lists::Graph& graph,const Cast& cast,
                                        const SceneKey& previous) {
    const auto candidates=openings(graph,cast);
    std::vector<pose::Offer> heads;
    heads.reserve(candidates.size());
    for (auto* n:candidates) heads.push_back(describe(*n));
    Draw draw;
    auto pick=progression::pick(progression::Stage::tease,heads,{},previous,draw);
    return pick?candidates[*pick]:nullptr;
}

// Repositioning an existing cast or using a solo scene is not a paired start.
inline std::vector<const ostim::SceneNode*> landings(const ostim::GraphTable& graph,const Cast& cast) {
    std::vector<const ostim::SceneNode*> entries;
    if (cast.female.empty()) return entries;
    for (auto* n:graph.getNodesFor(static_cast<int>(cast.female.size()),cast.support)) {
        if (n->noRandomSelection || n->seqPos>1 || !cast.accepts(graph,n)) continue;
        if (pose::canStart(describe(*n))) entries.push_back(n);
    }
    return entries;
}

// Once per loaded graph, never per probe. The two directed gestures have
// an exact contract. A floor entry for an interactive pair is independent.
struct SceneSupport {
    bool gestures{},floor{};
    static SceneSupport inspect(const ostim::GraphTable& graph,ostim::OAnimCache& cache) {
        auto usable=[&](bool kiss) {
            const auto* node=graph.findNode(std::string(rules::gestureId(kiss)));
            return directed(node,kiss,{true,false}) && tracks(graph,*node,node->defaultSpeed,&cache);
        };
        SceneSupport result{usable(false) && usable(true),false};
        for (const auto* node:graph.getNodesFor(2,"none")) {
            if (node->seqPos>1 || !progression::teaser(describe(*node))) continue;
            PairSex roles{node->actors[0].intendedSex=="male",node->actors[1].intendedSex=="male"};
            if (compatible(node,roles,"none") &&
                introduction(graph,{{!roles[0],!roles[1]},"none",{}},*node)) {
                result.floor=true;
                break;
            }
        }
        return result;
    }
};

// Bind both arrows to graph IDs, not local stems or menu positions. A complete
// series also has to pass every authored route in the direction of playback.
inline SequenceInfo sequenceInfo(const lists::Graph& graph,const Cast& cast,const lists::Node& selected) {
    if (selected.seqPos<=0 || selected.seqLen<2 || selected.seqPos>selected.seqLen) return {};
    const auto stages=lists::series(graph,cast,selected);
    if (stages.size()!=size_t(selected.seqLen)) return {};
    SequenceInfo result{selected.seqPos,selected.seqLen,selected.seqHead};
    const lists::Node* previous=nullptr;
    for (const auto& key:stages) {
        auto* step=lists::resolve(graph,key);
        if (!step || (previous && !lists::canReach(graph,cast,previous,step))) return {};
        if (step==&selected && previous && lists::canReach(graph,cast,step,previous))
            result.previous=previous->id;
        if (previous==&selected) result.next=step->id;
        previous=step;
    }
    return result;
}

// A visible search result and an authored route go through identical eligibility
// checks. A blocked intermediate step cannot be skipped by picking its endpoint.
inline pose::Menu actionsFor(const ostim::GraphTable& graph,const ostim::SceneNode& current,
                             const Cast& cast,const std::vector<const ostim::SceneNode*>& visible) {
    if (current.isTransition || current.actors.size()!=cast.female.size()) return {};
    auto accepts=[&](const auto* n){return cast.accepts(graph,n);};
    const auto excluded=graph.routeExclusions(&current,accepts);
    std::vector<pose::Offer> offers;
    offers.reserve(visible.size());
    for (auto* n:visible) {
        if (!n || n->isTransition || n->seqUnresolved || n->seqPos>1 ||
            excluded.contains(n->id) || !accepts(n)) continue;
        if ((n->seqPos || n->seqLen) && sequenceInfo(graph,cast,*n).parts==1) continue;
        offers.push_back(menuOffer(graph,*n));
    }
    auto menu=pose::build(formation(current),offers);
    interactions::fold(graph,cast,offers,menu);
    return menu;
}
}
