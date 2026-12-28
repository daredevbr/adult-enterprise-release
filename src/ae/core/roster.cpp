#include "roster.hpp"
#include <algorithm>
#include <limits>

namespace ae::roster {
namespace {
bool customer(Role role) {
    return role==Role::Client || role==Role::Audience;
}
bool plays(Role role) {
    return role==Role::Lead || role==Role::Partner || role==Role::Client;
}
bool overlap(Actor a,Actor b) {
    return a.a==b.a && a.b==b.b;
}

Issue inspect(Program program,const Frame& f) {
    if (!f.surveyed || !f.supported) return Issue::Unsupported;
    for (const auto& o:f.obstacles) {
        if (o.reason!=Block::Ambient && o.reason!=Block::Protected && o.reason!=Block::Reserved)
            return Issue::Invalid;
        if (!o.actor.valid() && (o.actor!=Actor{} || !o.spot || o.reason!=Block::Reserved))
            return Issue::Invalid;
    }
    size_t leads{},partners{},observers{},clients{},audience{};
    Id party{};
    for (const auto& entry:f.people) {
        const auto& p=entry.part;
        if (!p.actor.valid()) return Issue::Invalid;
        if (!entry.adult || !entry.eligible) return Issue::Ineligible;
        if (!entry.accepted) return Issue::Declined;
        for (const auto& o:f.obstacles)
            if (overlap(o.actor,p.actor) || (p.spot && o.spot==p.spot)) return Issue::Busy;
        for (const auto& prev:f.people) {
            if (&prev==&entry) break;
            if (overlap(prev.part.actor,p.actor) || (p.spot && prev.part.spot==p.spot) ||
                (p.track && prev.part.track==p.track)) return Issue::Duplicate;
        }
        if (customer(p.role)) {
            if (!p.party || (party && p.party!=party)) return Issue::Ineligible;
            party=p.party;
        } else if (p.party) return Issue::Invalid;
        if (plays(p.role)!=bool(p.track)) return Issue::Unsupported;
        switch (p.role) {
            case Role::Lead: ++leads; break;
            case Role::Partner: ++partners; break;
            case Role::Client: ++clients; break;
            case Role::Audience: ++audience; break;
            case Role::Observer: ++observers; break;
            default: return Issue::Invalid;
        }
    }
    if (leads!=1) return Issue::Invalid;
    switch (program) {
        case Program::Show:
            if (audience>=2 && !clients && !partners && !observers) return Issue::None;
            break;
        case Program::Ensemble:
            if (clients>=2 && !audience && !partners && !observers) return Issue::None;
            break;
        case Program::Personal:
            if (!clients && !audience && ((partners==1 && observers<=1) ||
                (partners==2 && !observers))) return Issue::None;
            break;
    }
    return Issue::Unsupported;
}
}

Issue Roster::gate(Stamp s) const {
    if (state==State::Closed || state==State::Empty) return Issue::Closed;
    return s==current ? Issue::None : Issue::Stale;
}
size_t Roster::customers() const {
    if (!active()) return 0;
    return std::count_if(held.begin(),held.end(),[](const Part& p){return customer(p.role);});
}
Issue Roster::open(Program use,const Frame& f) {
    if (state!=State::Empty) return closed() ? Issue::Closed : Issue::Busy;
    const auto s=f.stamp;
    if (!s.client || !s.generation || !s.ticket || s.revision!=1) return Issue::Invalid;
    if (const auto issue=inspect(use,f); issue!=Issue::None) return issue;
    current=s;
    program=use;
    held.reserve(f.people.size());
    returns.reserve(f.people.size());
    for (const auto& r:f.people) held.push_back(r.part);
    state=State::Waiting;
    return Issue::None;
}
void Roster::close() {
    returns.insert(returns.end(),held.rbegin(),held.rend());
    held.clear();
    state=returns.empty() ? State::Closed : State::Returning;
}
Issue Roster::check(const Frame& f) {
    if (const auto error=gate(f.stamp); error!=Issue::None) return error;
    if (state==State::Returning) return Issue::Waiting;
    auto issue=inspect(program,f);
    if (issue==Issue::None && (held.size()!=f.people.size() ||
        std::any_of(f.people.begin(),f.people.end(),[&](const Reading& r) {
            return std::find(held.begin(),held.end(),r.part)==held.end();
        }))) issue=Issue::Changed;
    if (issue!=Issue::None) { close(); return issue; }
    for (const auto& r:f.people) if (!r.confirmed) {
        state=State::Waiting;
        return Issue::Waiting;
    }
    state=State::Active;
    return Issue::None;
}
Issue Roster::withdraw(Stamp s,std::span<const Actor> gone) {
    if (const auto error=gate(s); error!=Issue::None) return error;
    if (state==State::Returning) return Issue::Waiting;
    if (gone.empty()) return Issue::Invalid;
    auto leaving=[&](const Part& p) {
        return std::find(gone.begin(),gone.end(),p.actor)!=gone.end();
    };
    if (size_t(std::count_if(held.begin(),held.end(),leaving))!=gone.size()) {
        close();
        return Issue::Changed;
    }
    // The caller must make a new choice for a private encounter. No observer
    // or ambient visitor can become a replacement for a missing participant.
    if (program==Program::Personal || held.size()-gone.size()<3 ||
        std::any_of(held.begin(),held.end(),[&](const Part& p){return leaving(p) && !customer(p.role);}) ||
        current.revision==std::numeric_limits<Id>::max()) {
        close();
        return Issue::Unsupported;
    }
    ++current.revision;
    for (auto i=held.rbegin(); i!=held.rend(); ++i) if (leaving(*i)) returns.push_back(*i);
    std::erase_if(held,leaving);
    state=State::Returning;
    return Issue::None;
}
Issue Roster::stop(Stamp s) {
    if (const auto error=gate(s); error!=Issue::None) return error;
    close();
    return Issue::None;
}
Issue Roster::restored(Stamp s,Part part,bool success) {
    if (const auto error=gate(s); error!=Issue::None) return error;
    auto pos=std::find(returns.begin(),returns.end(),part);
    if (pos==returns.end()) return Issue::Stale;
    returns.erase(pos);
    if (!success) {
        failed=true;
        close();
        return Issue::RestoreFailed;
    }
    if (returns.empty()) state=held.empty() ? State::Closed : State::Waiting;
    return Issue::None;
}
void Roster::changeGeneration(Id generation) {
    if (state==State::Empty || closed() || generation==current.generation) return;
    // Prior identities and reservations have no meaning in the next save.
    held.clear();
    returns.clear();
    state=State::Closed;
    failed=true;
}
}
