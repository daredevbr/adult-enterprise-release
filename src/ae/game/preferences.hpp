#pragma once
#include "config.h"

namespace ae::game {
// Live settings may contain unrelated changes awaiting "Save INI".
// An appearance choice writes only its fields over the last committed values.
class Preferences {
    ostim::OStimConfig stored;
public:
    void loaded(const ostim::OStimConfig& config) { stored=config; }

    bool save(const ostim::OStimConfig& config) {
        if (!config.saveToIni()) return false;
        stored=config;
        return true;
    }

    bool remember(ostim::OStimConfig& live,bool enabled,bool inScene) {
        auto next=stored;
        next.rememberAppearance=enabled;
        if (enabled && !inScene) {
            next.defaultFemale=live.defaultFemale;
            next.defaultMale=live.defaultMale;
        }
        if (!save(next)) return false;
        live.rememberAppearance=enabled;
        return true;
    }

    bool appearance(ostim::OStimConfig& live,bool inScene,const ostim::FemaleAppearance* female,
                    const ostim::MaleAppearance* male) {
        if (inScene && !live.rememberAppearance) return true;
        auto next=stored;
        if (female) {
            next.defaultFemale=*female;
            next.defaultFemale.clamp();
        }
        if (male) {
            next.defaultMale=*male;
            next.defaultMale.clamp();
        }
        if (live.rememberAppearance && !save(next)) return false;
        if (female) live.defaultFemale=next.defaultFemale;
        if (male) live.defaultMale=next.defaultMale;
        return true;
    }
};
}
