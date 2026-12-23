#include "driver.hpp"

namespace ae {
const Participant* World::find(const Actor& actor) const {
    for (const auto& person : people) if (person.actor == actor) return &person;
    return nullptr;
}

std::string World::validate(Id owner, const Actors& actors, const std::string& anchor,
                            const std::string& furniture) const {
    if (!distinct(actors)) return "invalid_actor";
    for (const auto& actor : actors) {
        auto person = find(actor);
        if (!person || !person->eligible()) return "invalid_actor";
    }
    if (blocked || manual) return "busy";
    if (furniture == "none" && anchor.empty()) return {};
    for (auto& a : anchors)
        if (a.available && a.owner == owner && a.generation == generation && !a.id.empty() &&
            a.id == anchor && a.furniture == furniture) return {};
    return "anchor_unavailable";
}

void Driver::step(Coordinator& c, const World& world, Executor& engine, const PoseFence& fence, double now) {
    const auto* session = c.active();
    if (!session || (held && held != session->id)) {
        if (held) engine.abandon(held);
        held = published = 0;
        if (!session) return;
    }
    auto& start = session->start;
    auto error = world.validate(start.client, start.actors, start.anchor, start.plans.front().scene.furniture);
    if (error.empty() && held)
        for (int i : {0, 1})
            if (revision[i] != world.find(start.actors[i])->revision) error = "invalid_actor";
    c.tick(world.generation, now, error.empty() ? "" : error == "invalid_actor" ? "actor_lost" : "world_blocked");
    if (!c.active()) {
        if (held) engine.abandon(held);
        held = published = 0;
        return;
    }
    if (!session->pending) {
        Command current{session->id, start.generation, published, session->confirmed, Effect::Apply};
        for (int i : {0, 1})
            if (!engine.bound(current, i)) return c.tick(world.generation, now, "actor_lost");
        return;
    }
    Command op = *session->pending;
    if (op.effect == Effect::Restore) {
        bool ok = !held || engine.restore(world, op.session);
        held = published = 0;
        return c.observe({op, ok ? "" : "restore_failed"}, now);
    }
    if (op.effect == Effect::Reserve) {
        held = op.session;
        for (int i : {0, 1}) revision[i] = world.find(start.actors[i])->revision;
        return c.observe({op, engine.reserve(start) ? "" : "apply_failed"}, now);
    }
    if (op.effect == Effect::Prepare) {
        for (int i : {0, 1})
            if (!engine.prepared(start.plans.at(op.segment-1), i))
                return c.observe({op, "clip_missing"}, now);
        return c.observe({op, {}}, now);
    }
    if (published != op.operation) {
        published = op.operation;
        if (!engine.publish(start, op)) return c.observe({op, "apply_failed"}, now);
    }
    for (int i : {0, 1})
        if (!engine.bound(op, i)) return c.tick(world.generation, now, "actor_lost");
    for (int i : {0, 1})
        if (fence.confirmed(i, op.operation)) c.observe({op, {}, i}, now);
}
}
