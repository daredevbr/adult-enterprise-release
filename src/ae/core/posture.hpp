#pragma once
#include "select.hpp"
#include <compare>
#include <optional>
#include <string_view>

namespace ae::pose {
// Positions follow playback slots. A query never permutes the participants.
enum class Base {
    unknown, standing, kneeling, sitting, squatting, back, front, side, fours,
    suspended, inverted, handstand, bottom, crab
};
enum class Layer { unspecified, top, bottom };
struct Posture {
    Base base{};
    bool away{}, bent{}, raised{}, inverted{};
    Layer layer{};
    auto operator<=>(const Posture&) const = default;
};
using Formation=std::vector<Posture>;
using Keys=std::vector<SceneKey>;

// A missing layer is compatible with either explicit layer in the other pose.
bool matches(Posture a,Posture b);
// Suggest nearby positions and studio shortcuts from the offered set.
int height(Base base);
std::vector<Posture> adjacent(Posture from,std::vector<Posture> available);
Posture read(const std::vector<std::string>& labels);
std::string verb(std::string_view label);

// Only a display classification. Never used by the selector or runtime ABI.
enum class Activity { kiss, hug, caress, manual, oral, vaginal, anal, self, toys,
                      contact, finish, other };
struct Motion {
    std::string action;
    int from{},to{};
    Activity tagged=Activity::other;
    auto operator<=>(const Motion&) const = default;
};
struct Offer {
    SceneKey key;
    Formation slots;
    std::vector<Motion> actions;
    bool idle{},restricted{};
    int stage{};
};
// Menu categories never affect the provider, random selection or playback.
// A scene has a single primary activity even when its tags mention both actors.
Motion menuMotion(Motion motion);
Activity activity(const Motion& motion);
Activity fromTags(const std::vector<std::string>& tags);
bool precedes(const Motion& candidate,const Motion& current);
struct Variation {
    Motion gesture;
    bool undo{};
};
// The caller must also verify the authored edge, the cast and its tracks.
std::optional<Variation> variation(const Offer& from,const Offer& to,std::string_view hint={});
struct Options {
    Keys rest;
    std::map<Motion,Keys> groups;
    bool operator==(const Options&) const = default;
};
struct Menu {
    Options current;
    std::map<Formation,Options> alternatives;
    std::vector<std::vector<Formation>> moves;
    size_t incomplete{};
    // A folded clip is reachable directly from its playable representative.
    std::map<SceneKey,SceneKey> variantOf;
};

// Offers must already pass the session's catalog, route, surface, actor and
// track checks. Allow explicit requests for manual-only scenes, never autoplay.
Menu build(const Formation& origin,const std::vector<Offer>& eligible);
bool canStart(const Offer& offer);
}
