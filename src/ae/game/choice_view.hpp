#pragma once
#include "ae/game/choices.hpp"
#include "ae/game/postures.hpp"
#include "ui_overlay.h"

namespace ae::game {
struct MenuContext {
    const ostim::SceneNode* origin{};
    Cast cast;
    std::vector<std::pair<uint64_t,uint64_t>> participants;
    std::vector<std::string> names;
    uint64_t ticket{};
    bool pt{};
    uint64_t studioSerial{};
    size_t playerSlot{};
    bool waiting{};
    bool operator==(const MenuContext&) const = default;
};

class ChoiceView {
    MenuContext last;
    decltype(ostim::ui::UiViewState::allScenes) rows;
    std::shared_ptr<const Choices> choices;
    std::set<std::string> targets,poseTargets,authored,markable;
    Rows routes;
    bool sameRoutes(const Rows& next) const {
        return std::equal(next.begin(),next.end(),routes.begin(),routes.end(),[](auto& a,auto& b){
            return a.destinationId==b.destinationId && a.label==b.label &&
                   a.iconPath==b.iconPath && a.isTransition==b.isTransition;
        });
    }
public:
    bool current(const MenuContext& live,const std::shared_ptr<const Choices>& published) const {
        return choices && published==choices && live==last && live.origin;
    }
    bool owns(const MenuContext& live,const ostim::ui::UiCommand& cmd) const {
        if (!current(live,cmd.fromChoices)) return false;
        using Cmd=ostim::ui::UiCommandType;
        if (cmd.poseOnly) return cmd.type==Cmd::JUMP_TO_SCENE && poseTargets.contains(cmd.strArg);
        if (cmd.type==Cmd::SCENE_PART) {
            if (cmd.strArg.empty() || (cmd.intArg!=-1 && cmd.intArg!=1) || live.origin->isTransition)
                return false;
            const auto& root=choices->pages.at(0).rows;
            return std::any_of(root.begin(),root.end(),[&](const auto& r) {
                return r.section==Choice::Sequence && r.kind==(cmd.intArg<0?Choice::Previous:Choice::Next) &&
                       r.value==cmd.intArg && r.destinationId==cmd.strArg;
            });
        }
        if (cmd.type==Cmd::FAVORITE_TOGGLE || cmd.type==Cmd::FAVORITE_PLAY || cmd.type==Cmd::FAVORITE_REMOVE) {
            if (!choices->favoritePage || live.origin->isTransition) return false;
            const auto& list=choices->pages.at(choices->favoritePage).rows;
            if (cmd.type==Cmd::FAVORITE_TOGGLE)
                return cmd.intArg==0 && (cmd.strArg.empty()?list.front().kind==Choice::FavoriteToggle:
                                                            markable.contains(cmd.strArg));
            if (cmd.intArg<0 || !cmd.strArg.empty()) return false;
            const auto kind=cmd.type==Cmd::FAVORITE_REMOVE?Choice::FavoriteRemove:Choice::FavoritePlay;
            return std::any_of(list.begin(),list.end(),[&](const auto& r) {
                return r.kind==kind && r.value==cmd.intArg;
            });
        }
        if (cmd.type==Cmd::SPEED_SELECT || cmd.type==Cmd::CAMERA_SELECT) {
            const bool speed=cmd.type==Cmd::SPEED_SELECT;
            const auto p=speed?choices->speedPage:choices->cameraPage;
            if (!p || (!speed && (!live.studioSerial || live.studioSerial!=cmd.studioSerial))) return false;
            const auto& entries=choices->pages.at(p).rows;
            return std::any_of(entries.begin(),entries.end(),[&](const auto& r){
                return r.kind==(speed?Choice::Speed:Choice::Camera) && r.value==cmd.intArg;
            });
        }
        return (cmd.type==Cmd::JUMP_TO_SCENE && targets.contains(cmd.strArg)) ||
               (cmd.type==Cmd::NAVIGATE_SCENE && authored.contains(cmd.strArg));
    }

    void present(const ostim::GraphTable& graph,ostim::ui::UiViewState& view,MenuContext live,
                 const FavoriteMenu* saved=nullptr) {
        if (!view.sceneActive || view.actorCount<1) { *this={}; view.choices.reset(); return; }
        if (!live.origin || !view.allScenes) {
            // Keep the controls in their slots while the actual target is
            // pending. Do not expose its actions on the originating pose.
            if (last.origin || !choices || choices->pages.at(0).rows.size()!=size_t(view.actorCount) ||
                last.pt!=live.pt) {
                *this={};
                last.pt=live.pt;
                auto pending=std::make_shared<Choices>();
                pending->portuguese=live.pt;
                for (int i=1;i<=view.actorCount;++i)
                    pending->pages[0].rows.push_back({{},(live.pt?"Posição · P":"Position · P")+
                        std::to_string(i)+"  …",{},false,Choice::Unavailable});
                choices=std::move(pending);
            }
            view.choices=choices;
            return;
        }
        if (live.origin->isTransition) saved=nullptr;
        const bool changed=live!=last || rows!=view.allScenes || !sameRoutes(view.navItems);
        if (changed || bool(saved)!=bool(choices && choices->favoritePage) ||
            (saved && choices && saved->revision!=choices->favoriteRevision)) {
            std::weak_ptr<const Choices> refresh;
            if (!changed && saved && choices && choices->favoritePage) refresh=choices;
            routes=view.navItems;
            choices.reset();
            targets.clear();
            poseTargets.clear();
            authored.clear();
            markable.clear();
            last=std::move(live);
            rows=view.allScenes;
            const auto& n=*last.origin;
            std::vector<const ostim::SceneNode*> visible;
            visible.reserve(rows->size());
            for (auto& row:*rows)
                if (row.actorCount==n.actorCount()) visible.push_back(graph.findNode(row.sceneId));
            const auto menu=actionsFor(graph,n,last.cast,visible);
            Labels labels;
            auto collect=[&](const pose::Keys& keys) {
                for (auto& k:keys) {
                    auto* dst=graph.findNode(k.name);
                    if (!dst || dst->modpack!=k.pack) continue;
                    labels.try_emplace(k,dst->displayName.empty()?dst->fileStem:dst->displayName,
                                       dst->isIdle() && !dst->noRandomSelection,
                                       dst->isBasePack,dst->creator,dst->packTitle,dst->noRandomSelection);
                }
            };
            auto include=[&](const pose::Options& options) {
                collect(options.rest);
                for (auto& [_,keys]:options.groups) collect(keys);
            };
            include(menu.current);
            for (auto& [_,options]:menu.alternatives) include(options);
            std::vector<Choices::Rate> rates;
            for (int i=0;i<int(n.speeds.size());++i) if (exactTracks(graph,n,i))
                rates.push_back({i,n.speeds[i].playbackSpeed});
            choices=ChoiceBuilder(labels,last.pt).make(formation(n),last.names,menu,
                       last.waiting?Rows{}:menuRoutes(graph,last.cast,n,routes,last.pt),
                       last.waiting?SequenceInfo{}:sequenceInfo(graph,last.cast,n),
                       last.waiting?std::string{}:n.id,rates,last.studioSerial!=0,saved,std::move(refresh),last.playerSlot);
            if (choices) for (const auto& page:choices->pages) for (const auto& row:page.rows) {
                if (row.kind==Choice::Route) authored.insert(row.destinationId);
                if (row.kind!=Choice::Direct) continue;
                if (row.section==Choice::Pose) { poseTargets.insert(row.destinationId); continue; }
                targets.insert(row.destinationId);
                if (saved && &page!=&choices->pages.front() && row.section==Choice::Installed &&
                    (row.starred || saved->rows.size()<playlist::maxItems))
                    markable.insert(row.destinationId);
            }
        }
        view.choices=choices;
    }
};
}
