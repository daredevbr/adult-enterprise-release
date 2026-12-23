#include "catalog.hpp"
#include "json_mini.h"
#include <cmath>

namespace ae {
namespace {
using Json = ostim::JsonValue;

Offset offset(const Json& value) {
    return {value["x"].asNumber()/70, value["y"].asNumber()/70, value["z"].asNumber()/70,
            value["r"].asNumber(value["rot"].asNumber())};
}

Tags labels(const Json& items) {
    Tags out;
    for (auto& item : items.asArray()) if (item.isString()) out.insert(item.asString());
    return out;
}

int indexOf(const Json& value) {
    double n = value.asNumber(-1);
    return value.isNumber() && n >= 0 && n <= 255 && std::floor(n) == n ? int(n) : -1;
}
}

CatalogSnapshot decodeCatalog(const std::string& bytes) {
    Json root;
    if (!ostim::parseJson(bytes, root) || indexOf(root["schema"]) != 1 ||
        !root["scenes"].isArray() || !root["packs"].isObject()) return {};
    CatalogSnapshot result{root["catalogId"].asString(), {}};
    std::set<SceneKey> ids;
    const Json& packs = root["packs"];
    for (auto& row : root["scenes"].asArray()) {
        if (!row["actors"].isArray()) return {};
        if (row["actors"].size() != 2) continue; // v1 external clients
        Scene scene;
        scene.key = {row["packId"].asString(), row["sceneId"].asString()};
        if (scene.key.pack.empty() || scene.key.name.empty() || !ids.insert(scene.key).second) return {};
        scene.furniture = row["furniture"].asString();
        scene.tags = labels(row["tags"]);
        scene.routes = labels(row["routes"]);
        scene.transition = row["transition"].asBool(true);
        scene.restricted = row["noRandomSelection"].asBool(true);
        scene.offset = offset(row["offset"]);
        for (int i : {0, 1}) {
            auto& actor = row["actors"].asArray()[i];
            scene.offsets[i] = offset(actor["offset"]);
            scene.actorTags[i] = labels(actor["tags"]);
            scene.intendedSex[i] = actor["intendedSex"].asString();
            auto& sex = scene.intendedSex[i];
            for (auto& ch : sex) if (ch >= 'A' && ch <= 'Z') ch += 'a' - 'A';
        }
        for (auto& a : row["actions"].asArray())
            scene.actions.push_back({a["type"].asString(), indexOf(a.has("performer") ? a["performer"] : a["actor"]),
                                     indexOf(a["target"])});
        scene.preferred = indexOf(row["defaultSpeed"]);
        for (auto& speed : row["speeds"].asArray()) {
            int n = indexOf(speed["index"]);
            if (n < 0 || scene.speeds.contains(n) || speed["tracks"].asArray().size() != 2) return {};
            Speed& dst = scene.speeds[n];
            dst.rate = speed["rate"].asNumber();
            if (dst.rate <= 0) return {};
            for (int i : {0, 1}) {
                Track& t = dst.tracks[i];
                t.stem = speed["tracks"].asArray()[i]["resolved"].asString();
                auto& meta = packs[scene.key.pack]["clips"][t.stem]["meta"];
                t.seconds = meta["duration"].asNumber();
                if (t.stem.empty() || t.seconds <= 0) return {};
                for (auto& m : meta["annotations"].asArray()) {
                    double time = m["time"].asNumber(-1);
                    if (time < 0 || time > t.seconds) return {};
                    t.markers.push_back({time, m["text"].asString()});
                }
            }
        }
        if (!scene.speeds.contains(scene.preferred)) return {};
        result.scenes.push_back(std::move(scene));
    }
    return result;
}
}
