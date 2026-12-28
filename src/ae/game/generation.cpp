#include "generation.hpp"
#define WIN32_LEAN_AND_MEAN
#define NOMINMAX
#include <windows.h>
#include <bit>
#include <cstddef>

namespace ae::game {
uint64_t Generation::readWith(Query query) {
    vise_gameui_api_v1 ui{};
    if (!query || !query(&ui,sizeof(ui)) ||
        ui.size<offsetof(vise_gameui_api_v1,save_data_get)+sizeof(ui.save_data_get) ||
        ui.version!=VISE_GAMEUI_API_VERSION || !ui.ctx || !ui.available || !ui.save_data_get) return 0;
    char data[4096];
    uint64_t generation{};
    uint32_t count{};
    int32_t present=-1;
    auto result=ui.save_data_get(ui.ctx,"AdultEnterprise",&generation,data,sizeof(data),&count,&present);
    if (result!=VISE_OK || count>sizeof(data) || (present!=0 && present!=1)) return 0;
    return generation;
}

Generation::Query Generation::resolve() {
    // Resolve the service in the already loaded module. No retained plugin pointers across reloads.
    auto core=GetModuleHandleW(L"vise_core.dll");
    return core ? std::bit_cast<Query>(GetProcAddress(core,"vise_core_get_gameui_api")) : nullptr;
}
uint64_t Generation::read() { return readWith(resolve()); }
bool Generation::promptsWith(Query get,vise_gameui_api_v1& ui) {
    ui={};
    return get && get(&ui,sizeof(ui)) &&
           ui.size>=offsetof(vise_gameui_api_v1,group_close)+sizeof(ui.group_close) &&
           ui.version==VISE_GAMEUI_API_VERSION && ui.available && ui.ctx &&
           ui.group_show && ui.group_poll && ui.group_close;
}
bool Generation::interfaceForPrompts(vise_gameui_api_v1& ui) {
    return promptsWith(resolve(),ui);
}
}
