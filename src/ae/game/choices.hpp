#pragma once
#include "ae/game/activity_labels.hpp"
#include <algorithm>
#include <cstdio>
#include <cstdint>
#include <memory>

namespace ae::game {
// Published once per scene, actor assignment, language or catalog change.
// The renderer gets no GraphTable, game entity handle or game native.
struct Choice {
    std::string destinationId,label,iconPath;
    bool isTransition{};
    enum Kind { Route, Open, Direct, Back, Unavailable, Speed, Camera,
                FavoriteToggle, FavoritePlay, FavoriteRemove, Previous, Next } kind=Route;
    size_t page{};
    enum Section { Other, Pose, Interactions, Sequence, Standard, Installed, Paths, Favorites } section=Other;
    std::string detail,roles;
    int column=-1, band=-1, value=-1;
    bool active{};
    int formation=-1;
    const char* marker=nullptr;
    bool starred{};
    bool climaxRoute{};
};
using Rows=std::vector<Choice>;
// Match explicit navigation labels, never scene names, icons or activity
// categories. A regular next part is still owned by the sequence controls.
inline bool climaxLabel(std::string_view text) {
    std::string key;
    for (unsigned char c:text) {
        if (c<=' ') continue;
        key+=c>='A' && c<='Z'?char(c+32):char(c);
    }
    return key=="climax" || key=="clímax" || key=="next(climax)" ||
           key=="próximo(clímax)" || key=="internalclimax" || key=="externalclimax" ||
           key=="$ostim_nav_climax" || key=="$ostim_nav_climax_a0" || key=="$ostim_nav_climax_a1";
}
struct FavoriteMenu {
    struct Row {
        std::string name,pack;
        int stages{};
        bool available{};
        std::string destinationId;
    };
    std::vector<Row> rows;
    bool canMark{},marked{},session{};
    uint64_t revision{};
};
struct Choices {
    struct Page { std::string title; Rows rows; bool pairs{},review{}; int target=-1; };
    struct Actor { std::string name,posture; bool away{},known{}; };
    struct Rate { int index; float multiplier; };
    std::vector<Page> pages{{}};
    std::vector<Actor> actors;
    std::vector<pose::Formation> formations;
    size_t pins{},speedPage{},cameraPage{},combinationPage{};
    size_t favoritePage{},managePage{};
    uint64_t favoriteRevision{};
    std::weak_ptr<const Choices> favoriteRefresh;
    bool portuguese{};
    bool hasActions{};
    int part=1,parts=1;
};

struct SequenceInfo {
    int part=1,parts=1;
    std::string head,previous,next;
};

inline std::string clipped(std::string_view value,size_t limit) {
    std::string text;
    for (unsigned char c:value) {
        if ((c&0xc0)!=0x80) {
            if (!limit) return text+"…";
            --limit;
        }
        text+=c<32 || c==127?' ':char(c);
    }
    return text;
}

inline std::string stance(pose::Posture p,bool pt) {
    using B=pose::Base;
    std::string s;
    switch (p.base) {
        case B::standing: s=pt?"Em pé":"Standing"; break;
        case B::kneeling: s=pt?"De joelhos":"Kneeling"; break;
        case B::sitting: s=pt?"Sentado":"Seated"; break;
        case B::squatting: s=pt?"Agachado":"Squatting"; break;
        case B::back: s=pt?"De barriga para cima":"On back"; break;
        case B::front: s=pt?"De bruços":"Face down"; break;
        case B::side: s=pt?"De lado":"On side"; break;
        case B::fours: s=pt?"De quatro":"On all fours"; break;
        case B::suspended: s=pt?"Suspenso":"Suspended"; break;
        case B::inverted: s=pt?"Invertido":"Inverted"; break;
        case B::handstand: s=pt?"Parada de mãos":"Handstand"; break;
        case B::bottom: s=pt?"Deitado embaixo":"Lying below"; break;
        case B::crab: s=pt?"Ponte invertida":"Crab"; break;
        default: s=pt?"Posição":"Position"; break;
    }
    if (p.bent) s+=pt?" · inclinado":" · bent";
    if (p.away) s+=pt?" · de costas":" · facing away";
    if (p.raised && p.base!=B::suspended) s+=pt?" · suspenso":" · raised";
    if (p.inverted && p.base!=B::inverted) s+=pt?" · invertido":" · inverted";
    if (p.layer==pose::Layer::top) s+=pt?" · por cima":" · on top";
    if (p.layer==pose::Layer::bottom) s+=pt?" · por baixo":" · below";
    return s;
}

inline std::string roles(const pose::Motion& a) {
    auto s="P"+std::to_string(a.from+1);
    if (a.to!=a.from) s+=" → P"+std::to_string(a.to+1);
    return s;
}

inline std::string poseLabel(pose::Posture before,pose::Posture after,bool pt) {
    auto turned=before;
    turned.away=!before.away;
    if (pose::matches(turned,after)) return pt?"Virar":"Turn";
    using B=pose::Base;
    const bool away=before.base==B::front || (before.base!=B::back && before.away);
    if (before.base!=after.base && !after.bent && !after.raised && !after.inverted &&
        after.layer==pose::Layer::unspecified) {
        if (after.base==B::back && !after.away) return pt?"Deitar de costas":"Lie on back";
        if (after.base==B::front && !after.away) return pt?"Deitar de bruços":"Lie face down";
        if (away==after.away) {
            if (after.base==B::standing) return pt?"Levantar":"Stand up";
            if (after.base==B::kneeling) return pt?"Ajoelhar":"Kneel";
            if (after.base==B::sitting) return pt?"Sentar":"Sit";
            if (after.base==B::squatting) return pt?"Agachar":"Squat";
            if (after.base==B::fours) return pt?"De quatro":"All fours";
        }
    }
    return stance(after,pt);
}

inline std::string slotText(const pose::Formation& target,size_t i,bool pt) {
    auto position=target[i];
    if (target.size()!=2) return stance(position,pt);
    const bool right=(i==0)!=position.away;
    position.away=false;
    return stance(position,pt)+(right?" →":" ←");
}

inline std::string rateLabel(float value,bool pt) {
    char buf[48];
    std::snprintf(buf,sizeof(buf),"%.2f",value);
    std::string label=buf;
    while (label.size()>1 && label.back()=='0') label.pop_back();
    if (label.back()==',' || label.back()=='.') label.pop_back();
    std::replace(label.begin(),label.end(),pt?'.':',',pt?',':'.');
    return label+"×";
}

inline const char* lensLabel(int lens,bool pt) {
    if (lens==1) return pt?"Órbita":"Orbit";
    if (lens==2) return pt?"Livre":"Free";
    return "Normal";
}

struct ChoiceLabel {
    std::string name;
    bool automaticRest{},base{};
    std::string creator,packTitle;
    bool restricted{};
};
using Labels=std::map<SceneKey,ChoiceLabel>;

class ChoiceBuilder {
    const Labels& labels;
    bool pt;
    std::shared_ptr<Choices> tree=std::make_shared<Choices>();
    std::string current;
    std::set<std::string> starred;
    std::map<SceneKey,pose::Motion> primary;
    // Render in player order. Matching, clip keys and commands stay in pack order.
    std::vector<size_t> display;
    pose::Formation displayed(const pose::Formation& target) const {
        pose::Formation result;
        for (auto slot:display) result.push_back(target.at(slot));
        return result;
    }

    size_t page(const std::string& title) {
        tree->pages.push_back({title,{}});
        return tree->pages.size()-1;
    }
    void add(size_t p,Choice row) { tree->pages.at(p).rows.push_back(std::move(row)); }
    Choice link(const std::string& text,size_t target) const {
        return {{},text,{},false,Choice::Open,target};
    }
    void back(size_t p) {
        add(p,{{},pt?"Voltar":"Back",{},false,Choice::Back});
    }
    Choice direct(const std::string& text,const SceneKey& key) const {
        Choice row{key.name,text,{},false,Choice::Direct};
        row.active=current==key.name;
        row.starred=starred.contains(key.name);
        return row;
    }
    std::string count(size_t n,const char* single,const char* many) const {
        return std::to_string(n)+" "+(n==1?single:many);
    }
    std::string clips(size_t n) const {
        return count(n,pt?"animação":"animation",pt?"animações":"animations");
    }
    // Numeric portions sort by value without converting arbitrary pack text
    // to integers. Keys remain exact, even when titles or credits coincide.
    static int compare(std::string_view a,std::string_view b) {
        auto digit=[](char c){return c>='0' && c<='9';};
        auto lower=[](unsigned char c){return c>='A' && c<='Z'?c+32:int(c);};
        while (!a.empty() && !b.empty()) {
            if (digit(a.front()) && digit(b.front())) {
                auto number=[&](std::string_view& s) {
                    size_t i=0;
                    while (i<s.size() && digit(s[i])) ++i;
                    auto n=s.substr(0,i);
                    s.remove_prefix(i);
                    while (!n.empty() && n.front()=='0') n.remove_prefix(1);
                    return n;
                };
                auto left=number(a),right=number(b);
                if (left.size()!=right.size()) return left.size()<right.size()?-1:1;
                if (auto diff=left.compare(right)) return diff;
            } else {
                if (int diff=lower(a.front())-lower(b.front())) return diff;
                a.remove_prefix(1);
                b.remove_prefix(1);
            }
        }
        return int(!a.empty())-int(!b.empty());
    }
    Choice variants(const std::string& text,pose::Keys keys,Choice::Section section) {
        auto source=[&](const SceneKey& k)->const std::string& {
            const auto& m=labels.at(k);
            if (!m.creator.empty()) return m.creator;
            return m.packTitle.empty()?k.pack:m.packTitle;
        };
        std::sort(keys.begin(),keys.end(),[&](const auto& a,const auto& b){
            if (int diff=compare(source(a),source(b))) return diff<0;
            if (int diff=compare(labels.at(a).name,labels.at(b).name)) return diff<0;
            return a<b;
        });
        const auto target=page(text);
        auto group=link(text,target);
        group.detail=clips(keys.size());
        std::map<std::pair<std::string,std::string>,int> seen;
        for (const auto& key:keys) {
            const auto& name=labels.at(key).name;
            auto clip=direct(clipped(name.empty()?key.name:name,38),key);
            clip.section=section;
            clip.roles=roles(primary.at(key));
            clip.detail=clipped(source(key),21);
            const int ordinal=++seen[{clip.detail,clip.label}];
            if (ordinal>1) clip.label+=" ("+std::to_string(ordinal)+")";
            group.active|=clip.active;
            add(target,std::move(clip));
        }
        back(target);
        return group;
    }
    void grid(Rows& rows,int width=2) {
        int i=0;
        for (auto& row:rows) {
            row.column=i%width;
            row.band=i/width;
            ++i;
            add(0,std::move(row));
        }
    }
    static bool first(const pose::Motion& m) {
        return m.action=="kiss" || m.action=="handjob";
    }
    static bool isReturn(std::string_view label) {
        // The tag and its translation both occur in third-party exports.
        std::string word;
        for (unsigned char c:label)
            if (c>' ' && c!='.' && c!='_' && c!='$' && c!='-')
                word+=c>='A' && c<='Z'?char(c+32):char(c);
        if (word.starts_with("ostimnav")) word.erase(0,8);
        return word=="back" || word=="goback" || word=="return" || word=="voltar" ||
               word=="return…" || word=="voltar…";
    }
    void options(const pose::Menu& menu) {
        // Each playable base contributes once, regardless of how many
        // directed actions are present or in which order the pack lists them.
        for (const auto& [motion,keys]:menu.current.groups) for (const auto& key:keys) {
            if (menu.variantOf.contains(key)) continue;
            const auto [it,fresh]=primary.try_emplace(key,motion);
            if (!fresh && pose::precedes(motion,it->second)) it->second=motion;
        }
        for (const auto& [variant,head]:menu.variantOf)
            if (current==variant.name) { current=head.name; break; }
        std::map<pose::Activity,std::array<pose::Keys,2>> groups;
        for (auto& [key,motion]:primary) {
            auto type=pose::activity(motion);
            if (type==pose::Activity::other) type=pose::Activity::caress;
            groups[type][labels.at(key).base?0:1].push_back(key);
        }
        Rows standard,installed;
        for (auto& [activity,keys]:groups) {
            const auto title=categoryLabel(activity,pt);
            auto& [base,extra]=keys;
            if (!base.empty()) {
                const bool one=base.size()==1;
                auto row=one?direct(title,base.front()):variants(title,std::move(base),Choice::Standard);
                row.section=Choice::Standard;
                if (one) row.roles=roles(primary.at(base.front()));
                standard.push_back(std::move(row));
            }
            if (!extra.empty()) {
                auto row=variants(title,std::move(extra),Choice::Installed);
                row.section=Choice::Installed;
                installed.push_back(std::move(row));
            }
        }
        // Neutral hubs are pose destinations, not animations.
        tree->hasActions|=!standard.empty() || !installed.empty();
        grid(standard);
        grid(installed);
    }
    Choice move(const pose::Options& choices) const {
        for (bool bundled:{true,false}) for (const auto& key:choices.rest) {
            const auto& meta=labels.at(key);
            if (meta.automaticRest && meta.base==bundled) return direct({},key);
        }
        // Prefer every real rest before falling back to a still frame.
        if (!choices.rest.empty()) return direct({},choices.rest.front());
        for (bool restricted:{false,true}) for (bool bundled:{true,false})
            for (bool priority:{true,false}) for (auto& [motion,keys]:choices.groups) {
                if (first(motion)!=priority) continue;
                for (const auto& key:keys) {
                    const auto& meta=labels.at(key);
                    if (meta.base==bundled && meta.restricted==restricted) return direct({},key);
                }
            }
        return {};
    }
    // The shortcut and the complete picker share the same real destination.
    using Target=const pose::Formation*;
    using Targets=std::vector<Target>;
    std::map<pose::Formation,Choice> destinations;

    Choice combination(const pose::Formation& target,const pose::Options& actions) {
        auto row=move(actions);
        const auto index=static_cast<int>(tree->formations.size());
        tree->formations.push_back(displayed(target));
        const auto& visible=tree->formations.back();
        row.section=Choice::Pose;
        if (target.size()<=2) {
            row.label=slotText(visible,0,pt);
            if (target.size()==2) row.detail=slotText(visible,1,pt);
        } else {
            row.label=std::to_string(index+1)+"  ";
            for (size_t j=0;j<target.size();++j)
                row.label+=(j?" + ":"")+stance(visible[j],pt);
        }
        row.formation=index;
        return row;
    }
    size_t picker(const std::string& title,const Targets& entries) {
        auto p=page(title);
        tree->pages[p].pairs=tree->actors.size()==2;
        for (auto t:entries) {
            if (t->size()>2) {
                for (size_t j=0;j<t->size();++j) {
                    Choice person{{},tree->actors[j].name,{},false,Choice::Unavailable};
                    person.detail=stance(t->at(display[j]),pt);
                    add(p,std::move(person));
                }
            }
            add(p,destinations.at(*t));
        }
        back(p);
        return p;
    }
    Choice step(const std::string& title,const pose::Formation& origin,size_t i,const Targets& entries,
                bool review) {
        // Prefer the same partners in exactly the same positions. If a partner
        // has to move too, show the proposed combinations before any change.
        Targets exact,compatible;
        for (auto target:entries) {
            bool unchanged=true,matching=true;
            for (size_t j=0;j<origin.size();++j) if (j!=i) {
                unchanged&=origin[j]==(*target)[j];
                matching&=pose::matches(origin[j],(*target)[j]);
            }
            if (unchanged) exact.push_back(target);
            if (matching) compatible.push_back(target);
        }
        // Unspecified layers may match both top and bottom. Let the player
        // decide instead of using the first match in catalog order.
        const auto& single=exact.empty()?compatible:exact;
        if (single.size()==1 && !review) {
            auto row=destinations.at(*single.front());
            row.formation=-1;
            row.label=title;
            row.detail.clear();
            return row;
        }
        if (!single.empty()) return link(title,picker(pt?"Escolha a posição":"Choose a position",single));
        return link(title,picker(pt?"Mudança conjunta":"Group change",entries));
    }
    void poses(const pose::Formation& origin,const pose::Menu& menu) {
        if (menu.alternatives.empty()) return;
        Targets all;
        for (auto& entry:menu.alternatives) all.push_back(&entry.first);
        // Sort the shared list by participant, following the same progression
        // as the quick controls. Unranked positions sort after the floor.
        std::sort(all.begin(),all.end(),[&](Target a,Target b) {
            for (auto slot:display) {
                const auto x=a->at(slot),y=b->at(slot);
                if (x==y) continue;
                const int hx=pose::height(x.base),hy=pose::height(y.base);
                if (hx==hy) return x<y;
                if (hx<0 || hy<0) return hx>=0;
                return hx<hy;
            }
            return false;
        });
        for (auto t:all) destinations.emplace(*t,combination(*t,menu.alternatives.at(*t)));
        const bool compact=origin.size()<=2;
        constexpr size_t limit=4;
        std::vector<Rows> columns(origin.size());
        for (size_t col=0;compact && col<display.size();++col) {
            const size_t i=display[col];
            auto& buttons=columns[col];
            std::map<pose::Posture,Targets> grouped;
            std::vector<pose::Posture> available;
            for (auto& target:menu.moves[i]) {
                auto& group=grouped[target[i]];
                if (group.empty()) available.push_back(target[i]);
                group.push_back(&target);
            }
            auto nearby=pose::adjacent(origin[i],std::move(available));
            // Reserve one shortcut per downward step before filling the
            // compact grid with alternate orientations of the same step.
            if (nearby.size()>limit) {
                using B=pose::Base;
                auto place=nearby.begin();
                auto prefer=[&](B base) {
                    const auto it=std::find_if(place,nearby.end(),[&](auto p){return p.base==base;});
                    if (it==nearby.end()) return;
                    std::rotate(place,it,it+1);
                    ++place;
                };
                if (origin[i].base==B::kneeling) {
                    prefer(B::squatting);
                    prefer(B::sitting);
                    prefer(B::fours);
                }
                if (origin[i].base==B::squatting || origin[i].base==B::fours) {
                    if (origin[i].base==B::squatting) prefer(B::fours);
                    prefer(origin[i].away?B::front:B::back);
                }
            }
            std::set<pose::Base> named;
            for (auto position:nearby) {
                auto title=poseLabel(origin[i],position,pt);
                // When both directions are offered, use the same orientation
                // labels as the picker. From prone, both could say "All fours".
                auto mirror=position;
                mirror.away=!mirror.away;
                if (origin[i].base!=position.base && grouped.contains(mirror))
                    title=slotText(displayed(*grouped.at(position).front()),col,pt);
                // A qualified posture can be the only route to the next step.
                // Keep its verb on the panel and show the full proposal before
                // applying it. Other variants keep their descriptive labels.
                const bool first=named.insert(position.base).second;
                const bool review=compact && first && origin[i].base!=position.base &&
                    (position.layer!=pose::Layer::unspecified || position.bent || position.raised ||
                     position.inverted || clipped(title,16)!=title);
                if (review) title=poseLabel({},{position.base},pt);
                if (buttons.size()==limit) break;
                if (clipped(title,16)!=title || std::any_of(buttons.begin(),buttons.end(),
                    [&](const Choice& button){return button.label==title;})) continue;
                auto row=step(title,origin,i,grouped.at(position),review);
                const int a=pose::height(origin[i].base),b=pose::height(position.base);
                if (a>=0 && b>=0 && a!=b) row.marker=b>a?"↓":"↑";
                else if (position.away!=origin[i].away) row.marker="↔";
                buttons.push_back(std::move(row));
            }
        }
        for (size_t line=0;line<limit;++line) for (size_t i=0;i<columns.size();++i) {
            if (line>=columns[i].size()) continue;
            auto& row=columns[i][line];
            row.column=int(i);
            row.band=int(line);
            row.section=Choice::Pose;
            add(0,std::move(row));
        }
        if (compact) tree->pins=tree->pages[0].rows.size();
        // No pagination by step or by participant. Every distinct offered
        // formation, including the shortcuts, is selectable here exactly once.
        auto title=pt?"Mais poses":"More poses";
        tree->combinationPage=picker(title,all);
        auto row=link(title,tree->combinationPage);
        row.section=Choice::Pose;
        row.detail=origin.size()==1?count(all.size(),"pose","poses"):
            count(all.size(),pt?"combinação":"combination",pt?"combinações":"combinations");
        add(0,std::move(row));
    }
    Choice favorites(const FavoriteMenu& menu) {
        const auto title=pt?"Favoritos":"Favorites";
        const auto n=menu.rows.size();
        const auto p=page(menu.session?std::string(title)+(pt?" · Só nesta sessão":" · This session only"):title);
        tree->favoritePage=p;
        tree->favoriteRevision=menu.revision;
        auto button=link(pt?"Animações favoritas":"Favorite animations",p);
        button.detail=std::to_string(n);
        button.active=menu.marked;
        button.section=Choice::Favorites;
        button.column=button.band=0;

        const auto label=menu.marked?(pt?"Desmarcar cena atual":"Unmark current scene"):
                                     (pt?"Marcar cena atual":"Mark current scene");
        Choice toggle{{},label,{},false,menu.canMark?Choice::FavoriteToggle:Choice::Unavailable};
        toggle.active=menu.marked;
        if (!menu.canMark) toggle.detail=pt?"Indisponível":"Unavailable";
        add(p,std::move(toggle));
        if (!n) {
            add(p,{{},pt?"Nenhum favorito ainda":"No favorites yet",{},false,Choice::Unavailable});
        } else {
            for (size_t i=0;i<n;++i) {
                const auto& item=menu.rows[i];
                const auto name=std::to_string(i+1)+"  "+clipped(item.name,35);
                Choice row{{},name,{},false,item.available?Choice::FavoritePlay:Choice::Unavailable};
                row.value=row.band=int(i);
                row.column=0;
                row.active=item.available && !item.destinationId.empty() && item.destinationId==current;
                row.starred=true;
                row.detail=clipped(item.pack,24);
                if (item.stages>1) {
                    if (!row.detail.empty()) row.detail+=" · ";
                    row.detail+=std::to_string(item.stages)+(pt?" partes":" parts");
                }
                add(p,std::move(row));
                Choice remove{{},pt?"Retirar":"Remove",{},false,Choice::FavoriteRemove};
                remove.column=1;
                remove.value=remove.band=int(i);
                add(p,std::move(remove));
            }
        }
        back(p);
        return button;
    }
    void sequence(const SequenceInfo& info) {
        if (info.parts<=1 || info.part<1 || info.part>info.parts) return;
        tree->part=info.part;
        tree->parts=info.parts;
        auto part=[&](const std::string& id,bool forward) {
            if (id.empty()) return;
            Choice row{id,forward?(pt?"Avançar":"Next"):(pt?"Retroceder":"Previous"),{},false,
                       forward?Choice::Next:Choice::Previous};
            row.section=Choice::Sequence;
            row.value=forward?1:-1;
            row.band=0;
            row.column=forward?1:0;
            add(0,std::move(row));
            tree->hasActions=true;
        };
        if (info.part>1) part(info.previous,false);
        if (info.part<info.parts) part(info.next,true);
    }
    void controls(const std::vector<Choices::Rate>& rates,bool studio) {
        if (!rates.empty()) {
            tree->speedPage=page(pt?"Velocidade":"Speed");
            for (const auto& rate:rates) {
                Choice row{{},rateLabel(rate.multiplier,pt),{},false,Choice::Speed};
                row.value=rate.index;
                row.detail=(pt?"Faixa ":"Track ")+std::to_string(rate.index+1);
                add(tree->speedPage,std::move(row));
            }
            back(tree->speedPage);
        }
        if (studio) {
            tree->cameraPage=page(pt?"Câmera":"Camera");
            for (int i=0;i<3;++i) {
                Choice row{{},lensLabel(i,pt),{},false,Choice::Camera};
                row.value=i;
                add(tree->cameraPage,std::move(row));
            }
            back(tree->cameraPage);
        }
    }
public:
    ChoiceBuilder(const Labels& lookup,bool portuguese):labels(lookup),pt(portuguese) {}

    std::shared_ptr<const Choices> make(const pose::Formation& origin,
                  const std::vector<std::string>& names,const pose::Menu& menu,
                  const Rows& authored,const SequenceInfo& series,const std::string& playing={},
                  const std::vector<Choices::Rate>& rates={},bool studio=false,
                  const FavoriteMenu* saved=nullptr,std::weak_ptr<const Choices> refresh={},
                  size_t playerSlot=0) {
        if (origin.empty() || origin.size()!=menu.moves.size()) return {};
        tree->portuguese=pt;
        current=series.head.empty()?playing:series.head;
        if (saved) {
            tree->favoriteRefresh=std::move(refresh);
            for (auto& item:saved->rows) if (item.available && !item.destinationId.empty())
                starred.insert(item.destinationId);
        }
        if (playerSlot>=origin.size()) playerSlot=0;
        display.push_back(playerSlot);
        for (size_t i=0;i<origin.size();++i) if (i!=playerSlot) display.push_back(i);
        for (auto i:display) {
            const auto id="P"+std::to_string(i+1);
            auto name=i<names.size() && !names[i].empty()?clipped(names[i],17):id;
            if (name!=id && (origin.size()>2 || std::count(names.begin(),names.end(),names[i])>1))
                name=id+" "+name;
            const bool known=origin[i].base!=pose::Base::unknown;
            tree->actors.push_back({name,known?stance(origin[i],pt):(pt?"Pose não informada":"Pose not tagged"),
                                    origin[i].away,known});
        }
        poses(origin,menu);
        Rows interactions,routes;
        std::set<std::string> shown;
        for (auto row:authored) {
            if (row.destinationId.empty() || row.destinationId==series.previous ||
                row.destinationId==series.next || !shown.insert(row.destinationId).second) continue;
            if (row.section==Choice::Interactions) interactions.push_back(std::move(row));
            else if (!isReturn(row.label)) {
                row.section=Choice::Paths;
                routes.push_back(std::move(row));
            }
        }
        tree->hasActions=!interactions.empty();
        grid(interactions);
        sequence(series);
        options(menu);
        // Retain unmatched authored routes, including a self-route with an
        // explicit transition. Do not repeat actions already on the panel.
        if (!routes.empty()) {
            std::set<std::string> directIds;
            for (const auto& p:tree->pages) for (const auto& row:p.rows)
                if (row.kind==Choice::Direct) directIds.insert(row.destinationId);
            for (const auto& [child,_]:menu.variantOf) directIds.insert(child.name);
            std::erase_if(routes,[&](const Choice& row){
                return row.destinationId!=playing && directIds.contains(row.destinationId);
            });
        }
        // Promote a single remaining finish in place. Preserve the authored
        // command and every intermediate transition, including self-routes.
        // Distinct endings stay under the original pack route picker.
        const auto finish=[](const Choice& row) {
            return row.kind==Choice::Route && (row.climaxRoute || climaxLabel(row.label));
        };
        const bool shortcut=std::count_if(routes.begin(),routes.end(),finish)==1;
        if (shortcut) {
            auto it=std::find_if(routes.begin(),routes.end(),finish);
            auto row=std::move(*it);
            routes.erase(it);
            row.label=pt?"Clímax":"Climax";
            row.section=Choice::Other;
            row.column=row.band=0;
            row.detail.clear();
            add(0,std::move(row));
        }
        if (!routes.empty()) {
            auto title=pt?"Rotas do pacote":"Pack routes";
            const auto p=page(title);
            auto row=link(title,p);
            row.section=Choice::Paths;
            row.detail=std::to_string(routes.size());
            if (shortcut) {
                row.section=Choice::Other;
                row.column=1;
                row.band=0;
            }
            add(0,std::move(row));
            tree->pages[p].rows=std::move(routes);
            back(p);
        }
        if (saved) add(0,favorites(*saved));
        controls(rates,studio);
        return tree;
    }
};
}
