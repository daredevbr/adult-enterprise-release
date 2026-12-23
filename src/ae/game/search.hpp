#pragma once
#include "ui_overlay.h"
#include <unordered_set>

namespace ae::game {
// Keep the same pack indices and the same search scope while changing origin.
// Cache one projection per commission, never a copy of every origin's catalog.
class SearchMenu {
    using View=ostim::ui::UiViewState;
    using Rows=decltype(View::allScenes);
    using Packs=decltype(View::availablePacks);
    Rows base,visible;
    Packs counts;
    std::string origin;

    void project(const Packs& packs,const std::unordered_set<std::string>& excluded) {
        visible=base;
        counts=packs;
        if (excluded.empty()) return;
        std::vector<int> index(base->size(),-1);
        int total=0;
        for (size_t i=0;i<base->size();++i)
            if (!excluded.contains((*base)[i].sceneId)) index[i]=total++;
        if (size_t(total)==base->size()) return;
        auto rows=std::make_shared<std::vector<ostim::ui::SceneEntryView>>();
        auto menu=std::make_shared<std::vector<ostim::ui::PackOptionView>>(*packs);
        rows->reserve(total);
        for (auto& pack:*menu) pack.sceneCount=0;
        menu->front().sceneCount=total;
        for (size_t i=0;i<base->size();++i) {
            if (index[i]<0) continue;
            auto& row=rows->emplace_back((*base)[i]);
            if (row.packIndex>0) ++(*menu)[row.packIndex].sceneCount;
            const auto next=size_t(row.seqNextIdx);
            row.seqNextIdx=next<index.size()?index[next]:-1;
        }
        ostim::ui::linkVisibleSequences(*rows);
        visible=std::move(rows);
        counts=std::move(menu);
    }
public:
    template<class Exclusions>
    bool apply(View& view,const Rows& rows,const Packs& packs,const std::string& from,Exclusions exclude) {
        const bool changed=base!=rows || origin!=from;
        if (changed) {
            base=rows;
            origin=from;
            project(packs,exclude());
        }
        view.scopedCatalog=true;
        view.catalogBase=base;
        view.allScenes=visible;
        view.availablePacks=counts;
        view.loadedSceneCount=static_cast<int>(visible->size());
        return changed;
    }
};
}
