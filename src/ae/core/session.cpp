#include "session.hpp"
#include <utility>
#include <cmath>

namespace ae {
void Session::emit(std::string name, std::string detail, int slot, Id cycle, Id index) {
    if (events.size() == 64) events.pop_front();
    events.push_back({++lastSeq, std::move(name), confirmed, std::move(detail), slot, cycle, index});
}

Admission Coordinator::start(Start req, Id generation, double now) {
    if (!generation || req.generation != generation) return {0, "stale_save"};
    if (live || pendingReceipt(req.client)) return {0, "busy"};
    if (!req.client || !req.request || !distinct(req.actors)) return {0, "invalid_actor"};
    if (req.plans.empty()) return {0, "no_match"};
    if ((req.finish == Start::Sequence && req.plans.size() != req.ends.size()) ||
        (req.finish != Start::Sequence && req.plans.size() != 1)) return {0, "unsupported"};
    for (auto& plan : req.plans) {
        if (plan.catalog.empty() || plan.catalog != req.plans.front().catalog ||
            plan.actors != req.plans.front().actors ||
            (plan.actors != Pair{0,1} && plan.actors != Pair{1,0}) ||
            !plan.scene.speeds.contains(plan.scene.preferred)) return {0, "no_match"};
    }
    Session s{};
    s.id = ++serial;
    s.catalog = req.plans.front().catalog;
    s.start = std::move(req);
    live = std::move(s);
    issue(Effect::Reserve, 1, now);
    return {live->id, {}};
}

void Coordinator::issue(Effect effect, size_t segment, double now) {
    live->pending = Command{live->id, live->start.generation, ++operation, segment, effect};
    live->deadline = now + timeout;
    live->applied = {};
}

void Coordinator::close(std::string result, std::string reason, double now) {
    if (!live) return;
    auto priority = [](const std::string& r) {
        return r == "interrupted" ? 4 : r == "failed" ? 3 : r == "cancelled" ? 2 : 1;
    };
    if (live->state == State::Closing && priority(result) <= priority(live->result)) return;
    live->result = std::move(result);
    live->reason = std::move(reason);
    if (live->state == State::Closing) return;
    live->state = State::Closing;
    live->emit("closing");
    issue(Effect::Restore, live->confirmed, now);
}

void Coordinator::terminal(bool restored) {
    if (!restored && live->result != "interrupted") {
        live->result = "failed";
        live->reason = "restore_failed";
    }
    live->restored = restored;
    live->state = State::Terminal;
    live->pending.reset();
    live->emit("terminal");
    auto owner = live->start.client;
    live->start.plans.clear();
    receipts.insert_or_assign(owner, std::move(*live));
    live.reset();
}

void Coordinator::tick(Id generation, double now, std::string interruption) {
    if (!live) return;
    if (generation != live->start.generation) {
        close("interrupted", "save_changed", now);
        live->reason = "save_changed";
        terminal(false);
        return;
    }
    if (!interruption.empty()) close("interrupted", std::move(interruption), now);
    if (live->pending && now >= live->deadline) {
        if (live->state == State::Closing) terminal(false);
        else fail(live->confirmed ? "apply_failed" : "prepare_timeout", now);
    }
}

void Coordinator::observe(const Observation& obs, double now) {
    if (!live || live->pending != obs.command) return;
    tick(live->start.generation, now);
    if (!live || live->pending != obs.command) return;
    auto& op = obs.command;
    if (op.effect == Effect::Restore) return terminal(obs.failure.empty());
    if (!obs.failure.empty()) return fail(obs.failure, now);
    if (op.effect == Effect::Reserve) return issue(Effect::Prepare, op.segment, now);
    if (op.effect == Effect::Prepare) return issue(Effect::Apply, op.segment, now);
    if (obs.slot != 0 && obs.slot != 1) return;
    live->applied[obs.slot] = true;
    if (!live->applied[0] || !live->applied[1]) return;
    live->pending.reset();
    live->confirmed = op.segment;
    live->state = State::Playing;
    live->emit(op.segment == 1 ? "started" : "segment_started");
}

bool Coordinator::cancel(Id client, Id id, double now) {
    if (!live || live->id != id || live->start.client != client) return false;
    close("cancelled", "client_cancel", now);
    return true;
}

void Coordinator::exit(double now) {
    if (live && live->state == State::Playing && live->start.finish == Start::Voluntary)
        close("completed", "voluntary_end", now);
    else close("cancelled", "player_cancel", now);
}

void Coordinator::segmentEnd(double now, bool gesture) {
    if (!live || live->state != State::Playing || live->pending ||
        live->start.finish != (gesture ? Start::Gesture : Start::Sequence)) return;
    if (live->confirmed == live->start.plans.size()) close("completed", "sequence_end", now);
    else issue(Effect::Prepare, live->confirmed + 1, now);
}

bool Coordinator::control(Id client, Id id, size_t segment, const std::string& action, double value) {
    if (!live || live->id != id || client != live->start.client || live->pending ||
        live->state != State::Playing || segment != live->confirmed) return false;
    if (action == "pause" || action == "resume") live->paused = action == "pause";
    else if (action == "rate" && std::isfinite(value) && value >= .25 && value <= 4) live->rate = value;
    else return false;
    return true;
}

void Coordinator::fail(std::string reason, double now) {
    close("failed", std::move(reason), now);
}

void Coordinator::notify(std::string name, std::string detail, int slot, Id cycle, Id index) {
    if (live && live->state == State::Playing && !live->pending)
        live->emit(std::move(name), std::move(detail), slot, cycle, index);
}

const Session* Coordinator::status(Id owner, Id id) const {
    if (live && live->id == id && live->start.client == owner) return &*live;
    auto it = receipts.find(owner);
    return it != receipts.end() && it->second.id == id ? &it->second : nullptr;
}

bool Coordinator::acknowledge(Id client, Id id, Id seq) {
    auto receipt = status(client, id);
    if (!receipt || receipt->state != State::Terminal || receipt->lastSeq != seq) return false;
    return receipts.erase(client) != 0;
}
}
