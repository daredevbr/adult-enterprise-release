#pragma once
#include "select.hpp"
#include <cstdint>
#include <deque>

namespace ae {
using Id = uint64_t;
struct Actor {
    Id a{}, b{}, model{};
    bool operator==(const Actor&) const = default;
    bool valid() const { return (a || b) && model; }
};
using Actors = std::array<Actor, 2>;
inline bool distinct(const Actors& actors) {
    return actors[0].valid() && actors[1].valid() &&
        (actors[0].a != actors[1].a || actors[0].b != actors[1].b);
}
struct Start {
    Id client{}, generation{}, request{};
    Actors actors;
    std::vector<PlaybackPlan> plans;
    std::string anchor;
    enum Finish { Voluntary, Sequence, Gesture } finish = Voluntary;
    std::array<std::string, 2> roles;
    std::string mode;
    std::vector<std::string> ends;
};
enum class State { Preparing, Playing, Closing, Terminal };
enum class Effect { Reserve, Prepare, Apply, Restore };
struct Command {
    Id session{}, generation{}, operation{};
    size_t segment{};
    Effect effect{};
    bool operator==(const Command&) const = default;
};
struct Observation {
    Command command;
    std::string failure;
    int slot = -1;
};
struct Event {
    Id seq;
    std::string name;
    size_t segment;
    std::string detail;
    int slot = -1;
    Id cycle{}, index{};
};
struct Session {
    Id id;
    Start start;
    std::string catalog;
    double rate = 1;
    bool paused{};
    State state = State::Preparing;
    size_t confirmed = 0;
    std::optional<Command> pending;
    double deadline{};
    std::array<bool, 2> applied{};
    std::string result, reason;
    bool restored{};
    std::deque<Event> events;
    Id lastSeq{};
    void emit(std::string name, std::string detail = {}, int slot = -1, Id cycle = 0, Id index = 0);
};
struct Admission { Id id{}; std::string reason; };
class Coordinator {
    std::optional<Session> live;
    std::map<Id, Session> receipts;
    Id serial{}, operation{};
    double timeout;
    void issue(Effect, size_t segment, double now);
    void close(std::string result, std::string reason, double now);
    void terminal(bool restored);
public:
    explicit Coordinator(double timeoutSec = 5) : timeout(timeoutSec) {}
    Admission start(Start, Id generation, double now);
    void observe(const Observation&, double now);
    void tick(Id generation, double now, std::string interruption = {});
    bool cancel(Id client, Id id, double now);
    void exit(double now);
    void segmentEnd(double now, bool gesture = false);
    bool control(Id client, Id id, size_t segment, const std::string& action, double value);
    void fail(std::string reason, double now);
    void notify(std::string name, std::string detail, int slot = -1, Id cycle = 0, Id index = 0);
    const Session* active() const { return live ? &*live : nullptr; }
    const Session* status(Id client, Id id) const;
    bool acknowledge(Id client, Id id, Id seq);
    void forget(Id client) { receipts.erase(client); }
    bool pendingReceipt(Id client) const { return receipts.contains(client); }
};
}
