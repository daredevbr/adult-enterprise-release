#pragma once
#include <array>
#include <map>
#include <optional>
#include <set>
#include <string>
#include <vector>

namespace ae {
using Pair = std::array<int, 2>; // slot -> participant index
using Tags = std::set<std::string>;
struct SceneKey {
    std::string pack, name;
    auto operator<=>(const SceneKey&) const = default;
};
struct Group {
    std::string pack;
    std::vector<std::array<std::string, 2>> matrix;
    auto operator<=>(const Group&) const = default;
};
struct Action { std::string type; int performer, target; };
struct Marker { double time; std::string name; };
struct Track {
    std::string stem;
    double seconds{};
    std::vector<Marker> markers;
};
struct Speed { double rate{}; std::array<Track, 2> tracks; };
struct Offset { double x{}, y{}, z{}, rotation{}; };
struct Scene {
    SceneKey key;
    std::string furniture;
    Tags tags, routes;
    std::vector<Action> actions;
    std::map<int, Speed> speeds;
    int preferred{};
    bool transition{}, restricted{};
    Offset offset;
    std::array<Offset, 2> offsets{};
    std::array<Tags, 2> actorTags;
    std::array<std::string, 2> intendedSex;
};
struct CatalogSnapshot {
    std::string id;
    std::vector<Scene> scenes;
};
struct SceneQuery {
    std::string action, furniture;
    int performer = 0, target = 1;
    Tags required, forbidden, blockedPacks;
    std::map<std::string, int> preferences;
    std::set<int> speeds;
    std::array<Tags, 2> participantTags;
    bool automatic = true;
    std::string sceneId; // explicit navigation. An action, when supplied, is still mandatory.
    std::array<std::string, 2> participantSex;
    std::optional<Pair> slots;
};
struct PlaybackPlan {
    std::string catalog;
    Scene scene;
    Pair actors{};
    Group group;
};
struct Selection {
    std::optional<PlaybackPlan> plan;
    size_t groups{};
    std::string reason;
    std::vector<SceneKey> via; // complete ordered transition path, excluding both endpoints
};
Selection select(const CatalogSnapshot&, const SceneQuery&, const std::set<Group>& recent = {},
                 const PlaybackPlan* previous = nullptr, const std::string& endMarker = {});
}
