#pragma once
#include "choices.hpp"
#include <array>

// This is a projection of an immutable menu. Each button keeps the original
// row ID even when the two speed controls are inserted between other rows.
namespace ae::game {
struct SceneLayout {
    static constexpr int Rates=100,Options=101;
    static constexpr int pageLines=15,rootLines=17;
    struct Band {
        int group{},sourceBand{-1};
        std::array<int,3> ids{-1,-1,-1};
        int width{1};
        int first() const { for (int n:ids) if (n>=0) return n; return -1; }
    };
    struct At { int line{},col{}; };
    std::vector<Band> lines;
    std::vector<At> where;
    std::vector<int> actions;
    int nav{},limit{};
    bool root{};

    SceneLayout(const Choices& menu,size_t page,bool scoped,bool lists,bool studio) {
        const auto& items=menu.pages.at(page).rows;
        nav=int(items.size());
        where.resize(items.size());
        root=!page;
        limit=root?rootLines:pageLines;
        auto append=[&](int group,int band,int col,int index) {
            if (lines.empty() || band<0 || lines.back().group!=group || lines.back().sourceBand!=band ||
                lines.back().ids[col]>=0) lines.push_back({group,band});
            auto& line=lines.back();
            line.ids[col]=index;
            line.width=std::max(line.width,col+1);
            // Explicit grid rows keep two columns even with one button.
            if ((root && group==Choice::Other && band>=0) || group==Choice::Pose ||
                group==Choice::Sequence || group==Choice::Standard || group==Choice::Installed ||
                group==Choice::Favorites || group==Choice::Interactions || group==Options)
                line.width=2;
            where[size_t(index)]={int(lines.size())-1,col};
        };
        auto pair=[&](int group,int a,int b=-1) {
            int band=int(lines.size());
            int col=0;
            for (int command:{a,b}) if (command>=0) {
                int index=int(where.size());
                actions.push_back(command);
                where.emplace_back();
                append(group,band,col++,index);
            }
        };
        auto add=[&](int i) {
            const auto& item=items[size_t(i)];
            append(root?int(item.section):int(Choice::Other),item.band,std::clamp(item.column,0,2),i);
        };
        for (int i=0;i<nav;++i) add(i);
        if (root) {
            // The saved animations entry belongs to the immutable choice tree.
            // Continue its grid with the two actions owned by the overlay.
            auto favorite=[&](int action) {
                const int index=int(where.size());
                const bool right=!lines.empty() && lines.back().group==Choice::Favorites &&
                                 lines.back().ids[1]<0;
                actions.push_back(action);
                where.emplace_back();
                append(Choice::Favorites,right?lines.back().sourceBand:int(lines.size()),right?1:0,index);
            };
            if (lists) favorite(12);
            favorite(7);
            pair(Rates,0,11);
            pair(Options,8,5);
            pair(Options,9,1);
            pair(Options,6,studio?14:4);
            if (studio) pair(Options,15,4);
            pair(Options,2,scoped?-1:3);
            pair(Options,10);
        }
    }

    int action(int id) const {
        return id>=nav && size_t(id-nav)<actions.size()?actions[size_t(id-nav)]:-1;
    }
    int item(int key) const {
        auto it=std::find(actions.begin(),actions.end(),key);
        return it==actions.end()?0:nav+int(it-actions.begin());
    }
    void clamp(int& cursor,int& scroll) const {
        if (where.empty()) { cursor=scroll=0; return; }
        cursor=std::clamp(cursor,0,int(where.size())-1);
        int line=where[cursor].line;
        scroll=std::clamp(scroll,std::max(0,line-limit+1),std::min(line,std::max(0,int(lines.size())-limit)));
    }
    void move(int& cursor,int& scroll,int dx,int dy) const {
        clamp(cursor,scroll);
        if (where.empty()) return;
        auto here=where[cursor];
        if (dy) {
            const int n=int(lines.size());
            const auto& row=lines[(here.line+n+dy)%n];
            cursor=row.ids[here.col]>=0?row.ids[here.col]:row.first();
        } else if (dx) {
            const auto& row=lines[here.line];
            for (int col=here.col+dx;col>=0 && col<row.width;col+=dx) {
                if (row.ids[col]>=0) { cursor=row.ids[col]; break; }
            }
        }
        clamp(cursor,scroll);
    }
};
}
