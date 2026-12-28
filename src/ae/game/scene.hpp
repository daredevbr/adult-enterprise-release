#pragma once
#include "ae/core/scene_rules.hpp"
#include "ae/core/posture.hpp"
#include "ostim_graph.h"
#include "oanim.h"
#include <array>

namespace ae::game {
inline pose::Formation formation(const ostim::SceneNode& node) {
    pose::Formation slots;
    for (auto& actor:node.actors) slots.push_back(pose::read(actor.tags));
    return slots;
}

inline pose::Offer describe(const ostim::SceneNode& node) {
    pose::Offer item{{node.modpack,node.id},formation(node),{},node.isIdle(),node.noRandomSelection,node.seqPos};
    for (auto& a:node.actions) {
        if (a.explicitRoles) item.actions.push_back({pose::verb(a.type),a.performer,a.target});
    }
    // Never reinterpret missing, invalid or ambiguous actions as a neutral idle.
    if (node.incompleteActions || item.actions.size()!=node.actions.size())
        item.actions.push_back({{},-1,-1});
    return item;
}

using PairSex=std::array<bool,2>; // male by slot, after any explicit compatible swap
inline bool compatible(const ostim::SceneNode* n,PairSex male,const std::string& surface) {
    if (!n || !n->hasAnimation || n->actors.size()!=2 || n->speeds.empty() ||
        !ostim::strutil::furnitureMatches(n->furnitureType,surface)) return false;
    for (unsigned i:{0u,1u})
        if (!rules::sex(n->actors[i].intendedSex,male[i]?"male":"female")) return false;
    return true;
}
inline bool directed(const ostim::SceneNode* n,bool kiss,PairSex male) {
    if (!compatible(n,male,"none") || n->isTransition || n->id!=rules::gestureId(kiss)) return false;
    for (const auto& a:n->actions)
        if (rules::action(a.type)==(kiss?"kiss":"hug") && a.performer==0 && a.target==1 &&
            a.explicitRoles) return true;
    return false;
}
inline bool exactTracks(const ostim::GraphTable& graph,const ostim::SceneNode& n,int speed,
                        ostim::OAnimCache* cache=nullptr) {
    if (speed<0 || size_t(speed)>=n.speeds.size() || n.actors.empty()) return false;
    auto rate=n.speeds[speed].playbackSpeed;
    if (!std::isfinite(rate) || rate<=0) return false;
    for (int i=0;i<n.actorCount();++i) {
        auto& actor=n.actors[i];
        const auto& base=n.speeds[actor.singleSpeed?0:speed].anim;
        if (!content::stem(base)) return false;
        const auto expected=ostim::strutil::toLower(base)+"_"+
                            std::to_string(actor.animationIndex<0 ? i : actor.animationIndex);
        if (graph.animFileFor(n,speed,i)!=expected || !graph.hasAnimClip(expected)) return false;
        if (cache) {
            auto clip=cache->get(expected);
            if (!clip || !clip->valid() || !std::isfinite(clip->duration()) || clip->duration()<=0)
                return false;
        }
    }
    return true;
}
inline bool tracks(const ostim::GraphTable& graph,const ostim::SceneNode& n,int speed,
                   ostim::OAnimCache* cache=nullptr) {
    return n.actors.size()==2 && exactTracks(graph,n,speed,cache);
}













struct Cast {
    std::vector<bool> female;
    std::string support;
    Tags blocked;
    bool operator==(const Cast&) const = default;

    bool accepts(const ostim::GraphTable& graph,const ostim::SceneNode* node) const {
        if (!node || !node->hasAnimation || node->actors.size()!=female.size() ||
            blocked.contains(node->modpack) ||
            !ostim::strutil::furnitureMatches(node->furnitureType,support)) return false;
        for (size_t i=0;i<female.size();++i)
            if (!rules::sex(node->actors[i].intendedSex,female[i]?"female":"male")) return false;
        return exactTracks(graph,*node,node->defaultSpeed);
    }
};
}
