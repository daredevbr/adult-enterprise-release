#pragma once
#include "ae/core/playlist.hpp"
#include "ae/game/scene.hpp"

namespace ae::game::lists {
using Graph=ostim::GraphTable;
using Node=ostim::SceneNode;

inline SceneKey local(const Node& node) {
    return {node.modpack,ostim::strutil::toLower(node.fileStem)};
}

// A new pack may turn a unique graph key into a qualified key or vice versa.
// Never fall back to a different package that happens to own the local stem.
inline const Node* resolve(const Graph& graph,const SceneKey& key) {
    if (!content::stem(key.name)) return nullptr;
    auto* n=graph.findNode(key.name);
    if (!n) n=graph.findNode(SceneIds::qualified(ostim::strutil::toLower(key.pack),key.name));
    return n && !n->isTransition && local(*n)==key ? n : nullptr;
}

inline playlist::Series series(const Graph& graph,const Cast& cast,const Node& selected) {
    if (selected.isTransition || selected.seqLen<0 ||
        size_t(selected.seqLen)>playlist::maxStages) return {};
    const Node* n=selected.seqPos ? graph.findNode(selected.seqHead) : &selected;
    bool included=false;
    playlist::Series result;
    for (int i=1;i<=std::max(1,selected.seqLen);++i) {
        if (!n || n->isTransition || n->seqUnresolved || !cast.accepts(graph,n) ||
            n->seqLen!=selected.seqLen || n->seqHead!=selected.seqHead ||
            n->seqPos!=(selected.seqLen ? i : 0)) return {};
        auto key=local(*n);
        if (resolve(graph,key)!=n) return {};
        included|=(n==&selected);
        result.push_back(std::move(key));
        if (n->seqNext.empty()!=(i>=selected.seqLen)) return {};
        if (i<selected.seqLen) n=graph.findNode(n->seqNext);
    }
    return included ? result : playlist::Series{};
}

// Each list item is checked as a complete chain before playback. Files
// themselves are requested by the common session path only on entering a step.
inline const Node* checked(const Graph& graph,const Cast& cast,const playlist::Entry& item) {
    if (!playlist::valid(item)) return nullptr;
    const auto* n=resolve(graph,item.stages.front());
    return n && series(graph,cast,*n)==item.stages ? n : nullptr;
}
inline bool canReach(const Graph& graph,const Cast& cast,const Node* src,const Node* dst) {
    if (!src || !dst || src->isTransition || dst->isTransition || !cast.accepts(graph,dst)) return false;
    if (src==dst || src->navigations.empty()) return true;
    const auto route=graph.findRoute(src,dst);
    auto allows=[&](const Node* step) { return cast.accepts(graph,step); };
    return std::all_of(route.begin(),route.end(),allows) ||
           !graph.findRoute(src,dst,Graph::routeDepth,allows).empty();
}
}
