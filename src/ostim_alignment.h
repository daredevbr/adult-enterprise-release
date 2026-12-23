// src/ostim_alignment.h — Per-(combo, sceneId, actorSlot) actor alignment offset persistence.
#pragma once

#include <algorithm>
#include <cctype>
#include <cmath>
#include <map>
#include <mutex>
#include <optional>
#include <string>
#include <vector>

#include "json_mini.h"

namespace ostim {

struct ActorAlign {
    float x             = 0.0f;  // meters (character/anchor local right)
    float y             = 0.0f;  // meters (character/anchor local forward)
    float z             = 0.0f;  // meters (world up)
    float rotDeg        = 0.0f;  // degrees yaw offset
    float scale         = 1.0f;  // relative scale multiplier
    int   sosBendOffset = 0;     // male genital bend offset (-10..+9 effective)

    bool isDefault() const {
        return std::fabs(x) < 1e-4f &&
               std::fabs(y) < 1e-4f &&
               std::fabs(z) < 1e-4f &&
               std::fabs(rotDeg) < 1e-3f &&
               std::fabs(scale - 1.0f) < 1e-4f &&
               sosBendOffset == 0;
    }
};

class AlignmentDB {
public:
    static std::string makeComboKey(const std::vector<bool>& actorIsFemale) {
        std::string s = std::to_string(actorIsFemale.size()) + "_";
        for (bool fem : actorIsFemale) {
            s.push_back(fem ? 'F' : 'M');
        }
        return s;
    }

    // A consumer gets the player's saved calibration, never the manual draft.
    void beginSession() {
        std::lock_guard<std::mutex> lock(mtx_);
        session_.emplace();
    }

    void endSession() {
        std::lock_guard<std::mutex> lock(mtx_);
        session_.reset();
    }

    bool load(const std::string& path) {
        JsonValue root;
        if (!loadJsonFile(path, root) || !root.isObject()) {
            return false;
        }
        std::lock_guard<std::mutex> lock(mtx_);
        entries_.clear();
        const JsonValue* combos = root.find("alignments");
        if (!combos || !combos->isObject()) combos = &root;

        for (const auto& comboKv : combos->asObject()) {
            if (!comboKv.second.isObject()) continue;
            const std::string combo = comboKv.first;
            for (const auto& sceneKv : comboKv.second.asObject()) {
                if (!sceneKv.second.isObject()) continue;
                const std::string scene = lowerCopy(sceneKv.first);
                for (const auto& slotKv : sceneKv.second.asObject()) {
                    if (!slotKv.second.isObject()) continue;
                    int slot = -1;
                    try {
                        slot = std::stoi(slotKv.first);
                    } catch (...) {
                        continue;
                    }
                    if (slot < 0) continue;
                    ActorAlign a{};
                    a.x             = slotKv.second["x"].asFloat(0.0f);
                    a.y             = slotKv.second["y"].asFloat(0.0f);
                    a.z             = slotKv.second["z"].asFloat(0.0f);
                    a.rotDeg        = slotKv.second["rotDeg"].asFloat(0.0f);
                    a.scale         = std::clamp(slotKv.second["scale"].asFloat(1.0f), 0.5f, 1.5f);
                    a.sosBendOffset = std::clamp(slotKv.second["sosBend"].asInt(0), -19, 19);
                    if (!a.isDefault()) {
                        entries_[combo][scene][slot] = a;
                    }
                }
            }
        }
        manual_ = {};
        if (session_) session_.emplace();
        return true;
    }

    bool save(const std::string& path) {
        std::lock_guard<std::mutex> lock(mtx_);
        auto& draft = active();
        auto updated = entries_;
        for (const auto& [combo, scenes] : draft.values) {
            for (const auto& [scene, slots] : scenes) {
                for (const auto& [slot, value] : slots) {
                    if (value.isDefault()) eraseSlot(updated, combo, scene, slot);
                    else updated[combo][scene][slot] = value;
                }
            }
        }

        JsonValue root = JsonValue::object();
        root["version"] = 1;
        JsonValue aligns = JsonValue::object();

        for (const auto& comboKv : updated) {
            JsonValue sceneObj = JsonValue::object();
            for (const auto& sceneKv : comboKv.second) {
                JsonValue slotObj = JsonValue::object();
                for (const auto& slotKv : sceneKv.second) {
                    const ActorAlign& a = slotKv.second;
                    if (a.isDefault()) continue;
                    JsonValue av = JsonValue::object();
                    av["x"]       = a.x;
                    av["y"]       = a.y;
                    av["z"]       = a.z;
                    av["rotDeg"]  = a.rotDeg;
                    av["scale"]   = a.scale;
                    av["sosBend"] = a.sosBendOffset;
                    slotObj[std::to_string(slotKv.first)] = std::move(av);
                }
                if (!slotObj.empty()) {
                    sceneObj[sceneKv.first] = std::move(slotObj);
                }
            }
            if (!sceneObj.empty()) {
                aligns[comboKv.first] = std::move(sceneObj);
            }
        }

        root["alignments"] = std::move(aligns);
        if (!saveJsonFile(path, root, 2)) return false;
        entries_ = std::move(updated);
        if (session_) {
            // Explicit saves supersede manual edits only for the slots just saved.
            for (const auto& [combo, scenes] : draft.values)
                for (const auto& [scene, slots] : scenes)
                    for (const auto& item : slots) eraseSlot(manual_.values, combo, scene, item.first);
            if (manual_.values.empty()) manual_.dirty = false;
        }
        draft = {};
        return true;
    }

    ActorAlign get(const std::string& combo, const std::string& sceneId, int slot) const {
        std::lock_guard<std::mutex> lock(mtx_);
        const auto scene = lowerCopy(sceneId);
        for (const auto* data : {&active().values, &entries_}) {
            if (const auto* slots = findScene(*data, combo, scene)) {
                auto it = slots->find(slot);
                if (it != slots->end()) return it->second;
            }
        }
        return {};
    }

    void set(const std::string& combo, const std::string& sceneId, int slot, ActorAlign a) {
        if (slot < 0) return;
        std::lock_guard<std::mutex> lock(mtx_);
        a.scale = std::clamp(a.scale, 0.5f, 1.5f);
        a.sosBendOffset = std::clamp(a.sosBendOffset, -19, 19);
        auto& draft = active();
        draft.values[combo][lowerCopy(sceneId)][slot] = a.isDefault() ? ActorAlign{} : a;
        draft.dirty = true;
    }

    void reset(const std::string& combo, const std::string& sceneId, int slot) {
        set(combo, sceneId, slot, {});
    }

    void resetScene(const std::string& combo, const std::string& sceneId) {
        std::lock_guard<std::mutex> lock(mtx_);
        const auto scene = lowerCopy(sceneId);
        auto& draft = active();
        const auto* saved = findScene(entries_, combo, scene);
        if (!saved && !findScene(draft.values, combo, scene)) return;
        auto& slots = draft.values[combo][scene];
        for (auto& item : slots) item.second = {};
        if (saved) for (const auto& item : *saved) slots[item.first] = {};
        draft.dirty = true;
    }

    bool dirty() const {
        std::lock_guard<std::mutex> lock(mtx_);
        return active().dirty;
    }

    void clearDirty() {
        std::lock_guard<std::mutex> lock(mtx_);
        active().dirty = false;
    }

private:
    using SlotMap  = std::map<int, ActorAlign>;
    using SceneMap = std::map<std::string, SlotMap>;
    using ComboMap = std::map<std::string, SceneMap>;

    struct Draft {
        ComboMap values; // Missing means inherit. A default value explicitly resets a saved slot.
        bool dirty = false;
    };
    mutable std::mutex mtx_;
    ComboMap entries_;
    Draft manual_;
    std::optional<Draft> session_;

    Draft& active() { return session_ ? *session_ : manual_; }
    const Draft& active() const { return session_ ? *session_ : manual_; }

    static const SlotMap* findScene(const ComboMap& data, const std::string& combo, const std::string& scene) {
        auto itC = data.find(combo);
        if (itC == data.end()) return nullptr;
        auto itS = itC->second.find(scene);
        return itS == itC->second.end() ? nullptr : &itS->second;
    }

    static std::string lowerCopy(std::string s) {
        for (char& c : s) {
            c = static_cast<char>(std::tolower(static_cast<unsigned char>(c)));
        }
        return s;
    }

    static void eraseSlot(ComboMap& data, const std::string& combo, const std::string& sceneLower, int slot) {
        auto itC = data.find(combo);
        if (itC == data.end()) return;
        auto itS = itC->second.find(sceneLower);
        if (itS == itC->second.end()) return;
        itS->second.erase(slot);
        if (itS->second.empty()) itC->second.erase(itS);
        if (itC->second.empty()) data.erase(itC);
    }
};

}  // namespace ostim
