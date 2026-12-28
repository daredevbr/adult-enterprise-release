#pragma once
#include <cstdint>
#include <vise/game_ui.hpp>

namespace ae::game {
struct Generation {
    using Query = int (VISE_CALL*)(void*,uint32_t);
    static uint64_t readWith(Query query);
    static uint64_t read();
    static Query resolve();
    static bool promptsWith(Query query,vise_gameui_api_v1& ui);
    static bool interfaceForPrompts(vise_gameui_api_v1& ui);
};
}
