#include "select.hpp"
#include <algorithm>
#include <cstdint>
#include <deque>
#include <tuple>
#include "scene_rules.hpp"

namespace ae {
namespace {
bool contains(const Tags& all, const Tags& required) {
    return std::includes(all.begin(), all.end(), required.begin(), required.end());
}

bool compatible(const Scene& scene, const SceneQuery& query, Pair actors) {
    if ((query.automatic && scene.restricted && !scene.transition) ||
        !rules::surface(scene.furniture, query.furniture) || query.blockedPacks.contains(scene.key.pack) ||
        !scene.speeds.contains(scene.preferred) || (query.slots && actors != *query.slots)) return false;
    for (auto& tag : query.forbidden)
        if (scene.tags.contains(tag) || scene.actorTags[0].contains(tag) ||
            scene.actorTags[1].contains(tag)) return false;
    for (int i : {0, 1}) {
        auto& sex=query.participantSex[actors[i]];
        if (!rules::sex(scene.intendedSex[i],sex)) return false;
        if (!contains(scene.actorTags[i], query.participantTags[actors[i]])) return false;
    }
    return true;
}

bool matches(const Scene& scene, const SceneQuery& query, Pair actors) {
    if (scene.transition || !compatible(scene,query,actors) || !contains(scene.tags,query.required))
        return false;
    if (!query.sceneId.empty() && query.sceneId!=scene.key.name) return false;
    for (int speed : query.speeds) if (!scene.speeds.contains(speed)) return false;
    if (query.action.empty()) return !query.sceneId.empty() && !query.automatic;
    for (auto& a : scene.actions) {
        if (rules::action(a.type) == rules::action(query.action) && a.performer >= 0 && a.performer < 2 &&
            a.target >= 0 && a.target < 2 && actors[a.performer] == query.performer &&
            actors[a.target] == query.target) return true;
    }
    return false;
}

// Only transitions may mediate an edge. Never cross into another pack or play an unrelated scene.
using Routes = std::map<std::string,std::vector<SceneKey>>;
Routes reachable(const CatalogSnapshot& catalog, const PlaybackPlan& previous, const SceneQuery& query) {
    Routes result;
    if (catalog.id!=previous.catalog || previous.scene.transition ||
        (previous.actors!=Pair{0,1} && previous.actors!=Pair{1,0})) return result;
    std::map<std::string,const Scene*> lookup;
    for (auto& node:catalog.scenes)
        if (node.key.pack==previous.scene.key.pack) lookup.emplace(node.key.name,&node);
    auto source=lookup.find(previous.scene.key.name);
    if (source==lookup.end() || !compatible(*source->second,query,previous.actors)) return result;
    struct Step { const Scene* node; std::vector<SceneKey> path; };
    std::deque<Step> pending{{source->second,{}}};
    Tags visited{source->first};
    while (!pending.empty()) {
        auto [node,path]=std::move(pending.front());
        pending.pop_front();
        for (auto& id:node->routes) {
            auto it=lookup.find(id);
            if (it==lookup.end()) continue;
            const auto& step=*it->second;
            if (!step.transition) { result.try_emplace(id,path); continue; }
            if (path.size()>=16 || !visited.insert(id).second ||
                !compatible(step,query,previous.actors)) continue;
            auto via=path;
            via.push_back(step.key);
            pending.push_back({&step,std::move(via)});
        }
    }
    return result;
}
}

Selection select(const CatalogSnapshot& catalog, const SceneQuery& query, const std::set<Group>& recent,
                 const PlaybackPlan* previous, const std::string& endMarker) {
    if (catalog.id.empty()) return {{}, 0, "catalog_unavailable"};
    using Rank = std::tuple<bool, int64_t, SceneKey, Pair>;
    std::optional<Rank> best;
    std::set<Group> groups;
    Selection result;
    const auto routes = previous ? reachable(catalog,*previous,query) : Routes{};
    for (const auto& scene : catalog.scenes) {
        if (previous && (previous->catalog != catalog.id || previous->scene.key.pack != scene.key.pack ||
                         !routes.contains(scene.key.name))) continue;
        for (auto actors : {Pair{0, 1}, Pair{1, 0}}) {
            if ((previous && previous->actors != actors) || !matches(scene, query, actors)) continue;
            if (!endMarker.empty()) {
                bool found = false;
                for (auto& t : scene.speeds.at(scene.preferred).tracks)
                    for (auto& marker : t.markers) found |= marker.name == endMarker;
                if (!found) continue;
            }
            Group group{scene.key.pack, {}};
            for (auto& [_, speed] : scene.speeds)
                group.matrix.push_back({speed.tracks[0].stem, speed.tracks[1].stem});
            groups.insert(group);
            int64_t score = 0;
            for (auto& [tag, weight] : query.preferences)
                if (scene.tags.contains(tag)) score += weight;
            Rank rank{recent.contains(group), -score, scene.key, actors};
            if (!best || rank < *best) {
                best = rank;
                if (previous) result.via=routes.at(scene.key.name);
                result.plan = PlaybackPlan{catalog.id, scene, actors, std::move(group)};
            }
        }
    }
    result.groups = groups.size();
    if (!best) result.reason = "no_match";
    return result;
}
}
