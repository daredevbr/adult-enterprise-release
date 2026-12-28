#pragma once
#include "session.hpp"
#include <span>

// Internal accounting for one session. No host operations, grants or rewards.
namespace ae::roster {
enum class Program { Show, Ensemble, Personal };
enum class Role { Lead, Partner, Client, Audience, Observer };
enum class Block { Ambient, Protected, Reserved };
enum class Issue {
    None, Busy, Stale, Invalid, Duplicate, Unsupported, Ineligible, Declined,
    Changed, Waiting, RestoreFailed, Closed
};

struct Stamp {
    Id client{}, generation{}, ticket{}, revision{};
    bool operator==(const Stamp&) const = default;
};
struct Part {
    Actor actor{};
    Role role{};
    Id spot{};  // Canonical position, not the model or the whole sofa. Zero if standing.
    Id party{}; // Verified by the client before the invitation. Only for customers.
    Id track{}; // Stable performer slot across clips. Zero for non-performers.
    bool operator==(const Part&) const = default;
};
struct Reading {
    Part part;
    bool adult{}, eligible{}, accepted{}, confirmed{};
};
struct Obstacle {
    Actor actor{};
    Id spot{};
    Block reason{};
};
struct Frame {
    Stamp stamp;
    bool surveyed{}, supported{};
    std::vector<Reading> people;
    std::vector<Obstacle> obstacles;
};

class Roster {
    enum class State { Empty, Waiting, Active, Returning, Closed } state=State::Empty;
    Program program{};
    Stamp current{};
    std::vector<Part> held, returns;
    bool failed{};
    Issue gate(Stamp) const;
    void close();
public:
    Roster()=default;
    Roster(const Roster&)=delete;
    Roster& operator=(const Roster&)=delete;

    // Only an observation matching the entire new formation can enable progress.
    Issue open(Program,const Frame&);
    Issue check(const Frame&);
    Issue withdraw(Stamp,std::span<const Actor>);
    Issue stop(Stamp);
    Issue restored(Stamp,Part,bool success);
    void changeGeneration(Id);
    Stamp stamp() const { return current; }
    bool active() const { return state==State::Active; }
    bool closed() const { return state==State::Closed; }
    bool restoreFailed() const { return failed; }
    size_t customers() const;
    std::span<const Part> pending() const { return returns; }
};
}
