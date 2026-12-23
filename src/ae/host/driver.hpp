#pragma once
#include "ae/core/session.hpp"
#include "fence.hpp"

namespace ae {
struct Participant {
    Actor actor;
    bool human{}, adult{}, alive{}, available{};
    Id revision{};
    bool eligible() const { return human && adult && alive && available && revision; }
};
struct Anchor {
    Id owner{}, generation{};
    std::string id, furniture;
    bool available{};
};
struct World {
    Id generation{};
    Tags blockedPacks, forbidden;
    std::vector<Participant> people;
    std::vector<Anchor> anchors;
    bool blocked{}, manual{};
    const Participant* find(const Actor&) const;
    std::string validate(Id owner, const Actors&, const std::string& anchor,
                         const std::string& furniture) const;
};

// Ports run on the script thread. Only staged, pinned assets are eligible for publish.
struct Executor {
    virtual bool reserve(const Start&) = 0;
    virtual bool prepared(const PlaybackPlan&, int slot) = 0;
    virtual bool publish(const Start&, const Command&) = 0;
    virtual bool bound(const Command&, int slot) = 0;
    virtual bool restore(const World&, Id session) = 0;
    virtual void abandon(Id session) = 0; // internal references only, no world writes
    virtual ~Executor() = default;
};

class Driver {
    Id held{}, published{};
    std::array<Id, 2> revision{};
public:
    void step(Coordinator&, const World&, Executor&, const PoseFence&, double now);
};

// Store prior values only on first acquisition. Replaying release is harmless.
template<class T> class Lease {
    struct Change { Id session, generation, revision; T before, applied; };
    std::optional<Change> change;
public:
    bool set(Id owner, Id save, Id binding, T& value, T next) {
        if (!owner || !save || !binding) return false;
        if (change && (change->session != owner || change->generation != save ||
                       change->revision != binding || change->applied != value)) return false;
        if (!change) change = Change{owner, save, binding, value, next};
        change->applied = next;
        value = next;
        return true;
    }
    bool restore(Id owner, Id save, Id binding, T& value) {
        if (!change) return true;
        if (change->session != owner) return false;
        auto old = *change;
        change.reset();
        if (old.generation != save || old.revision != binding || value != old.applied) return false;
        value = old.before;
        return true;
    }
};
}
