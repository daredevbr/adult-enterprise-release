#pragma once
#include "ae/game/choices.hpp"
#include "ae/game/scene.hpp"

namespace ae::game {
// Resolve aliases and additional semantic tags just for the menu. Selection,
// progression and the client's contracted gestures keep the original actions.
inline pose::Offer menuOffer(const ostim::GraphTable& graph,const ostim::SceneNode& node) {
    auto offer=describe(node);
    size_t i=0;
    for (const auto& ref:node.actions) {
        if (!ref.explicitRoles) continue;
        auto& motion=offer.actions[i++];
        if (const auto* def=graph.findAction(ref.type)) {
            if (pose::activity(motion)==pose::Activity::other) {
                const auto id=pose::verb(def->id);
                if (!id.empty()) motion.action=id;
                motion.tagged=pose::fromTags(def->tags);
            }
        }
        motion=pose::menuMotion(std::move(motion));
    }
    return offer;
}

namespace interactions {
using Node=ostim::SceneNode;
using Graph=ostim::GraphTable;
using Changes=std::map<std::string,pose::Variation>;

inline bool usable(const Graph& graph,const Cast& cast,const ostim::NavOption& edge) {
    return std::all_of(edge.routeNodes.begin(),edge.routeNodes.end(),[&](const auto& id){
        return cast.accepts(graph,graph.findNode(id));
    });
}

// The same edge test drives both the folded list and the buttons. Never
// group clips by proximity, a filename stem, or a shared actor count.
template<class Lookup>
Changes links(const Graph& graph,const Cast& cast,const Node& src,const pose::Offer& from,Lookup lookup) {
    Changes result;
    if (src.isTransition || src.seqUnresolved || src.seqPos || from.actions.empty()) return result;
    std::set<pose::Motion> seen;
    for (const auto& edge:src.navigations) {
        const auto* to=lookup(edge.destination);
        if (!to || to->key==from.key || to->key.pack!=from.key.pack || to->stage ||
            to->slots!=from.slots || result.contains(edge.destination)) continue;
        const auto* dst=graph.findNode(edge.destination);
        if (!dst || dst->isTransition || dst->seqUnresolved || src.isBasePack!=dst->isBasePack ||
            src.furnitureType!=dst->furnitureType ||
            (!src.creator.empty() && !dst->creator.empty() && src.creator!=dst->creator)) continue;
        auto diff=pose::variation(from,*to,edge.descriptionKey);
        if (diff && interactionLabel(diff->gesture.action,false) && usable(graph,cast,edge) &&
            seen.insert(diff->gesture).second)
            result.emplace(edge.destination,std::move(*diff));
    }
    return result;
}

// Only consider playable heads on the current pose, keeping the authored
// steps of all series separate. A folded variant must be one button away.
// In a chain A -> B -> C the last clip may not disappear behind B.
inline void fold(const Graph& graph,const Cast& cast,const std::vector<pose::Offer>& offers,pose::Menu& menu) {
    std::map<std::string,const pose::Offer*> local;
    for (const auto& [_,keys]:menu.current.groups)
        for (const auto& k:keys) local.try_emplace(k.name,nullptr);
    for (const auto& o:offers)
        if (auto it=local.find(o.key.name);it!=local.end()) it->second=&o;
    auto lookup=[&](const std::string& id) {
        auto it=local.find(id);
        return it==local.end()?nullptr:it->second;
    };
    struct Head {
        const pose::Offer* offer;
        pose::Keys choices;
        size_t nameLength;
    };
    std::vector<Head> heads;
    for (const auto& [id,from]:local) {
        const auto* n=graph.findNode(id);
        if (!from || !n || n->navigations.empty()) continue;
        auto changes=links(graph,cast,*n,*from,lookup);
        Head head{from,{},n->fileStem.size()};
        for (auto& [target,change]:changes)
            if (!change.undo) head.choices.push_back(local.at(target)->key);
        if (!head.choices.empty()) heads.push_back(std::move(head));
    }
    // Prefer the most connected base and break ties independently of file
    // enumeration order. A gesture can never absorb its own representative.
    std::sort(heads.begin(),heads.end(),[](const Head& a,const Head& b){
        if (a.choices.size()!=b.choices.size()) return a.choices.size()>b.choices.size();
        if (a.nameLength!=b.nameLength) return a.nameLength<b.nameLength;
        return a.offer->key<b.offer->key;
    });
    std::set<SceneKey> kept;
    for (const auto& h:heads) {
        const auto& key=h.offer->key;
        if (menu.variantOf.contains(key)) continue;
        kept.insert(key);
        for (const auto& target:h.choices)
            if (!kept.contains(target)) menu.variantOf.try_emplace(target,key);
    }
}
}

// Interactions are always routes, never arbitrary jumps to siblings.
// Intersect with the current script snapshot, including its route vetoes.
inline Rows menuRoutes(const ostim::GraphTable& graph,const Cast& cast,const ostim::SceneNode& source,
                       const Rows& authored,bool pt) {
    Rows result;
    if (source.isTransition || authored.empty()) return result;
    std::map<std::string,pose::Offer> candidates;
    for (auto row:authored) {
        const auto* n=graph.findNode(row.destinationId);
        if (n) {
            if (n->isTransition || !cast.accepts(graph,n) || (n!=&source && n->seqPos>1)) continue;
            const auto edge=std::find_if(source.navigations.begin(),source.navigations.end(),[&](const auto& edge){
                return edge.destination==n->id && interactions::usable(graph,cast,edge);
            });
            if (edge==source.navigations.end()) continue;
            // The localized snapshot may have expanded the actor placeholder.
            row.climaxRoute=climaxLabel(edge->descriptionKey);
            if (!candidates.emplace(n->id,menuOffer(graph,*n)).second) continue;
        }
        result.push_back(std::move(row));
    }
    const auto changes=interactions::links(graph,cast,source,menuOffer(graph,source),[&](const auto& id){
        auto it=candidates.find(id);
        return it==candidates.end()?nullptr:&it->second;
    });
    for (auto& row:result) {
        const auto it=changes.find(row.destinationId);
        if (it==changes.end()) continue;
        const auto& change=it->second;
        row.section=Choice::Interactions;
        row.label=interactionLabel(change.gesture.action,pt);
        row.roles=roles(change.gesture);
        row.active=change.undo;
    }
    // A return to an idle hub only duplicates pose selection. An undo
    // identified above is a genuine interaction even when labelled "Back".
    std::erase_if(result,[&](const Choice& row) {
        const auto* n=graph.findNode(row.destinationId);
        return row.section!=Choice::Interactions && n && n->isIdle() && n->actions.empty();
    });
    return result;
}
}
