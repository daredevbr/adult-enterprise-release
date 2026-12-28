#pragma once
#include "ae/runtime/service.hpp"

namespace ae::game {
// Only the two adult story character keys are constant. The game supplies the
// current model for each key (VISE 0.9.8, vise_game.hpp, PersChar).
struct StoryActor {
    uint32_t persChar;
    bool male;
};
inline constexpr StoryActor man{0x072B3FF4u,true};
inline constexpr StoryActor woman{0xD058819Fu,false};
// VISE 1.1.0, ped_catalog_data.hpp. The driver is a different model.
inline constexpr uint64_t clubOwnerModel=0x1AC332332A7E7C3FULL;

inline bool distinctPair(AeActor active,AeActor partner) noexcept {
    return runtime::present(active) && runtime::present(partner) &&
           !runtime::sameRef(active,partner) && active.model!=partner.model &&
           active.model!=UINT64_MAX && partner.model!=UINT64_MAX;
}

// The two directed gestures are authored with the male actor in slot 0.
// This changes only the initial track order, never the identities on the ticket.
constexpr bool playerLeads(bool gesture,bool guestMale,bool playerMale) noexcept {
    return gesture && !guestMale && playerMale;
}
}
