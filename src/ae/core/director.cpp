#include "director.hpp"
#include <algorithm>
#include <cmath>
#include <tuple>

namespace ae {
Frame Director::advance(Coordinator& c, double now, bool focused, bool held, const std::string& effective) {
    auto* s = c.active();
    if (!s || s->state != State::Playing || s->pending) {
        frame = {};
        return frame;
    }
    auto& plan = s->start.plans.at(s->confirmed-1);
    auto& speed = plan.scene.speeds.at(plan.scene.preferred);
    if (frame.session != s->id || frame.segment != s->confirmed) {
        frame = {s->id, s->confirmed};
        frame.control = s->start.mode == "hybrid" ? "directed" : s->start.mode;
        pendingControl.clear();
        entering = true;
        releasing = held;
        frozen = false;
        last = now;
        position = 0;
    }
    double dt = now - last;
    last = now;
    if (!focused || s->paused) releasing = true;
    bool stop = !focused || s->paused;
    if (stop || frozen || dt < 0 || dt > .15) dt = 0;
    frozen = stop;
    if (!stop && !held) releasing = false;
    if (!stop && !pendingControl.empty() && effective == pendingControl) {
        c.notify("mode_changed", effective);
        frame.control = effective;
        pendingControl.clear();
        releasing = held;
    }
    frame.acceptsInput = !releasing && focused && !s->paused && effective == frame.control &&
                         frame.control == "interactive" && pendingControl.empty();
    if (stop) return frame;
    const double duration = speed.tracks[0].seconds;
    double next = position + dt * s->rate * speed.rate / duration;
    if (!std::isfinite(next) || next - position > 8) {
        c.fail("apply_failed", now);
        return {};
    }
    using Hit = std::tuple<double, Id, int, size_t>;
    std::vector<Hit> hits;
    for (Id cycle = Id(position); cycle <= Id(next); ++cycle) {
        for (int slot : {0,1}) {
            auto& track = speed.tracks[slot];
            for (size_t i=0; i<track.markers.size(); ++i) {
                double at = double(cycle) + track.markers[i].time / track.seconds;
                if ((at > position || (entering && at == 0)) && at <= next)
                    hits.emplace_back(at, cycle, slot, i);
            }
        }
    }
    entering = false;
    std::sort(hits.begin(), hits.end());
    for (auto [at, cycle, slot, index] : hits) {
        auto& name = speed.tracks[slot].markers[index].name;
        c.notify("marker", name, plan.actors[slot], cycle, index);
        if (s->start.finish == Start::Sequence && name == s->start.ends.at(s->confirmed-1)) {
            next = at;
            c.segmentEnd(now);
            break;
        }
        if (name == "handoff" && s->start.mode == "hybrid" && pendingControl.empty()) {
            pendingControl = frame.control == "directed" ? "interactive" : "directed";
            frame.acceptsInput = false;
        }
    }
    position = next;
    frame.phase = next - std::floor(next);
    for (int i : {0,1}) frame.localSeconds[i] = frame.phase * speed.tracks[i].seconds;
    auto desired = frame;
    if (!pendingControl.empty()) desired.control = pendingControl;
    return desired;
}
}
