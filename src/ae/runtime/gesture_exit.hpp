#pragma once
#include "timeouts.hpp"
#include <algorithm>
#include <cstdint>

namespace ae::runtime {
// The final sample (weight=1) still belongs to the caller. Only a subsequent
// acknowledgement from both tracks may hand the pair back to the game.
struct ExitStep {
    uint32_t elapsed{};
    float weight{};
    bool verify{};
};
enum class ExitAck { Applied, Waiting, Lost, Cancel };
struct GestureExit {
    static constexpr uint32_t duration=300;
    static constexpr uint32_t maxStep=50;
    uint32_t progress{};
    uint64_t previous{},accepted{},started{};
    uint32_t gameClock{};
    bool gameTime{},complete{};

    template<class Env>
    void begin(const Env& env) {
        previous=accepted=started=env.now;
        gameClock=env.gameMs;
        gameTime=env.gameTime;
    }

    template<class Env,class Apply>
    ExitAck advance(const Env& env,Apply apply) {
        if (complete) return ExitAck::Applied;
        if (env.now-accepted>timeouts::gestureSample ||
            env.now-started>timeouts::gestureExit) return ExitAck::Lost;
        const uint64_t wall=env.now-previous;
        const uint64_t elapsed=env.gameTime ? uint32_t(env.gameMs-gameClock) : wall;
        const bool continuous=gameTime==env.gameTime && wall<=250 && elapsed<=250;
        previous=env.now;
        gameClock=env.gameMs;
        gameTime=env.gameTime;
        const bool verify=progress==duration;
        if (!verify && (!continuous || !elapsed)) return ExitAck::Waiting;
        const auto next=std::min(duration,progress+std::min(maxStep,uint32_t(elapsed)));
        const float f=float(next)/float(duration);
        const auto result=apply(ExitStep{next,f*f*(3-2*f),verify});
        if (result!=ExitAck::Applied) return result;
        progress=next;
        accepted=env.now;
        complete=verify;
        return complete ? ExitAck::Applied : ExitAck::Waiting;
    }
};
}
