#pragma once
#include "ae/adapters/playlist_file.hpp"
#include "ae/game/choice_view.hpp"
#include "ae/game/list_view.hpp"
#include "ae/game/playlist.hpp"

namespace ae::game::lists {
// Script-owned controller. The overlay can only return a command citing a
// previously published immutable sheet. All launch callbacks run on script.
class Editor {
    adapters::PlaylistFile file;
    playlist::Library library;
    size_t slot{};
    bool dirty{};
    Snapshot shown;
    MenuContext display,bound;
    playlist::Cursor cursor;
    double missing{};
    playlist::List& list() { return library[slot]; }
    static bool same(const MenuContext& a,const MenuContext& b) {
        return a.ticket==b.ticket && a.participants==b.participants && a.cast==b.cast;
    }
    bool compatible(const Graph& graph,const MenuContext& live) {
        for (auto& item:list()) if (!checked(graph,live.cast,item)) return false;
        return true;
    }
    template<class Launch>
    bool launch(const Graph& graph,const MenuContext& live,Launch go) {
        const auto* key=cursor.target(list());
        if (!key) return false;
        const auto* next=resolve(graph,*key);
        if (!canReach(graph,live.cast,live.origin,next) || !go(next)) return false;
        bound=live;
        bound.origin=next;
        missing=0.;
        shown.reset();
        return true;
    }
public:
    bool load(const std::filesystem::path& directory) {
        if (playing() || dirty) return false;
        shown.reset();
        return file.load(directory,library);
    }
    bool playing() const { return cursor.active(); }
    void end() {
        cursor.stop();
        shown.reset();
        display={};
        bound={};
        missing=0.;
    }
    Snapshot publish(const Graph& graph,const MenuContext& live) {
        if (!live.origin) { shown.reset(); return {}; }
        if (shown && live==display) return shown;
        display=live;
        auto view=std::make_shared<Sheet>();
        view->slot=slot;
        view->dirty=dirty;
        view->writable=file.writable();
        view->playing=playing();
        view->paused=cursor.paused();
        view->item=cursor.item();
        view->stage=cursor.stage();
        view->canAdd=!view->playing && !live.waiting && !series(graph,live.cast,*live.origin).empty();
        for (const auto& item:list()) {
            auto* n=checked(graph,live.cast,item);
            const auto& id=item.stages.front();
            const auto& title=n && !n->displayName.empty()?n->displayName:id.name;
            view->lines.push_back({clipped(title,22)+" · "+clipped(id.pack,12),
                                   item.stages.size(),item.cycles,n!=nullptr});
        }
        return shown=std::move(view);
    }

    template<class Launch>
    Notice apply(const Snapshot& source,Command cmd,const std::string& searchId,
                 const Graph& graph,const MenuContext& live,Launch go) {
        using namespace playlist;
        if (!shown || source!=shown || !live.origin || live!=display) return Notice::none;
        if (playing() && cmd.op!=Op::stop && cmd.op!=Op::play) return Notice::none;
        shown.reset();
        switch (cmd.op) {
        case Op::slot:
            slot=(slot+(cmd.delta<0 ? slots-1 : 1))%slots;
            return Notice::none;
        case Op::save:
            if (!dirty) return Notice::none;
            if (!file.save(library)) return Notice::refused;
            dirty=false;
            return Notice::saved;
        case Op::play:
            if (playing()) {
                if (!same(live,bound) || live.origin!=bound.origin) {
                    end();
                    return Notice::stopped;
                }
                cursor.toggle();
                return Notice::none;
            }
            if (!compatible(graph,live) || !cursor.begin(list()) || !launch(graph,live,go)) {
                end();
                return Notice::invalid;
            }
            return Notice::none;
        case Op::stop:
            end();
            return Notice::none;
        case Op::add: {
            if (live.waiting && searchId.empty()) return Notice::invalid;
            if (list().size()>=maxItems) return Notice::full;
            const auto* n=searchId.empty()?live.origin:graph.findNode(searchId);
            if (!n || !edit(list(),Edit::append,0,{series(graph,live.cast,*n)})) return Notice::invalid;
            dirty=true;
            return Notice::added;
        }
        case Op::move: case Op::cycles: case Op::remove: {
            Edit change=Edit::erase;
            if (cmd.op==Op::move) change=cmd.delta<0?Edit::earlier:Edit::later;
            if (cmd.op==Op::cycles) change=cmd.delta<0?Edit::shorter:Edit::longer;
            if (edit(list(),change,size_t(cmd.row))) dirty=true;
            return Notice::none;
        }
        }
        return Notice::none;
    }

    // A transition belongs to the route, never to the duration of its target.
    // Focus loss and a user pause freeze progression. Mismatched actors or
    // manual intervention invalidate the rest of this run, not the library.
    template<class Launch>
    Notice advance(const Graph& graph,const MenuContext& live,bool inRoute,bool focus,
                   bool confirmed,double seconds,double fraction,Launch go) {
        if (!playing()) return Notice::none;
        if (!live.origin || live.origin!=bound.origin || !same(live,bound)) {
            end();
            return Notice::stopped;
        }
        if (!focus || cursor.paused() || inRoute) return Notice::none;
        if (!confirmed) {
            missing+=seconds;
            if (missing<2.) return Notice::none;
            end();
            return Notice::stopped;
        }
        missing=0.;
        using Result=playlist::Cursor::Result;
        switch (cursor.sample(list(),fraction,true)) {
        case Result::waiting: return Notice::none;
        case Result::change:
            if (launch(graph,live,go)) return Notice::none;
            break;
        case Result::complete:
            end();
            return Notice::complete;
        case Result::invalid: break;
        }
        end();
        return Notice::invalid;
    }
};
}
