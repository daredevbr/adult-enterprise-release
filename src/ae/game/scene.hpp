#pragma once
#include "ae/core/scene_rules.hpp"
#include "ostim_graph.h"
#include "oanim.h"
#include <array>

namespace ae::game {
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
inline bool tracks(const ostim::GraphTable& graph,const ostim::SceneNode& n,int speed,
                   ostim::OAnimCache* cache=nullptr) {
    if (speed<0 || size_t(speed)>=n.speeds.size() || n.actors.size()!=2) return false;
    auto rate=n.speeds[speed].playbackSpeed;
    if (!std::isfinite(rate) || rate<=0) return false;
    for (int i:{0,1}) {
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
            if (node->noRandomSelection || !tracks(graph,*node,node->defaultSpeed)) continue;
            PairSex roles{node->actors[0].intendedSex=="male",node->actors[1].intendedSex=="male"};
            if (compatible(node,roles,"none")) {
                result.floor=true;
                break;
            }
        }
        return result;
    }
};
}
