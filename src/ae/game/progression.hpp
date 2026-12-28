#pragma once
#include "ae/game/postures.hpp"

namespace ae::game::flow {
using lists::Graph;
using lists::Node;
using progression::Stage;

// Reuse the same package-local identity as a saved playlist. A jump to
// part N starts at part one; a visit to the next part is a continuation.
inline const Node* first(const Graph& graph,const Cast& cast,const Node& selected) {
    const auto series=lists::series(graph,cast,selected);
    return series.empty()?nullptr:lists::resolve(graph,series.front());
}

inline bool reachable(const Graph& graph,const Cast& cast,const Node* from,const playlist::Entry& entry) {
    if (!lists::checked(graph,cast,entry)) return false;
    for (const auto& key:entry.stages) {
        auto* to=lists::resolve(graph,key);
        if (!lists::canReach(graph,cast,from,to)) return false;
        from=to;
    }
    return true;
}

inline const Node* follow(const Graph& graph,const Cast& cast,const Node& n) {
    if (n.seqPos<=0 || n.seqPos>=n.seqLen || n.seqNext.empty() || n.seqUnresolved) return nullptr;
    const auto* next=graph.findNode(n.seqNext);
    if (!next || next->seqPos!=n.seqPos+1 || next->seqHead!=n.seqHead ||
        next->seqLen!=n.seqLen || next->seqUnresolved || next->isTransition ||
        !lists::canReach(graph,cast,&n,next)) return nullptr;
    return next;
}

// Progress is measured from the most advanced declared action in the set.
// A pack may change action during a linked sequence. Never break up that set.
inline Stage phase(const Graph& graph,const Node& n) {
    const auto* p=n.seqPos?graph.findNode(n.seqHead):&n;
    Stage high=Stage::unknown;
    for (int i=0;p && i<std::max(1,n.seqPos);++i) {
        auto item=describe(*p);
        item.stage=1;
        item.restricted=false; // an explicit choice may be manual-only
        auto stage=progression::classify(item);
        if (stage!=Stage::unknown && (high==Stage::unknown || stage>high)) high=stage;
        if (p==&n || p->seqNext.empty()) break;
        p=graph.findNode(p->seqNext);
    }
    return high;
}

struct Selection {
    const Node* node{};
    Stage stage=Stage::unknown;
};

template<class URNG>
Selection successor(const Graph& graph,const Cast& cast,const Node& current,URNG& draw) {
    if (cast.female.size()<2 || current.isTransition || !current.seqNext.empty() ||
        !cast.accepts(graph,&current)) return {};
    const auto now=phase(graph,current);
    auto wanted=now==Stage::unknown?Stage::tease:progression::next(now);
    const auto blocked=graph.routeExclusions(&current,[&](auto* n){return cast.accepts(graph,n);});
    const auto origin=formation(current);
    const auto* head=current.seqPos?graph.findNode(current.seqHead):&current;
    std::vector<pose::Offer> heads;
    for (auto* n:graph.getNodesFor(int(cast.female.size()),cast.support)) {
        if (n==head || n->isTransition || n->seqPos>1 || n->seqUnresolved || n->noRandomSelection ||
            blocked.contains(n->id) || !cast.accepts(graph,n)) continue;
        auto item=describe(*n);
        auto category=progression::classify(item);
        if (category==Stage::unknown || (now!=Stage::unknown && category<now)) continue;
        if (category==Stage::tease) {
            if (!introduction(graph,cast,*n)) continue;
        } else if (n->seqPos) {
            const auto chain=lists::series(graph,cast,*n);
            if (chain.empty()) continue;
            const auto* step=n;
            for (size_t i=1;i<chain.size();++i) {
                step=follow(graph,cast,*step);
                if (!step || step->noRandomSelection) { step=nullptr; break; }
            }
            if (!step) continue;
        }
        heads.push_back(std::move(item));
    }
    auto index=progression::pick(wanted,heads,origin,{},draw);
    // At the last available category keep varying sets, never jump back
    // to the opener. Do not restart a singleton when there is no alternative.
    if (!index && now!=Stage::unknown)
        index=progression::pick(now,heads,origin,{},draw);
    if (!index) return {};
    const auto& chosen=heads[*index];
    return {graph.findNode(chosen.key.name),progression::classify(chosen)};
}
}
