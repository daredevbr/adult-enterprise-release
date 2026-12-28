#pragma once
#include <ae/onlygram.h>
#include <array>
#include <string>
#include <vector>

// Cooperative script fibers only. The UI is owned by AE, data by each client.
// The core contains no VISE, input polling or game calls.
namespace ae::og {
using U32=uint32_t;
using Id=uint64_t;
constexpr U32 capacity=16;
struct Row {
    U32 id{}, flags{};
    std::string label,detail;
    bool operator==(const Row&) const=default;
};
struct Bubble {
    bool outgoing{};
    std::string text;
    bool operator==(const Bubble&) const=default;
};
struct Page {
    std::string name,preview,title,subtitle,body,hint;
    std::vector<Row> rows;
    std::vector<Bubble> bubbles;
    U32 selected{},lang{},flags{},progress{};
    Id revision{};
    bool operator==(const Page&) const=default;
};
struct Entry {
    Id handle{},updated{};
    Page page;
    AeOgEvent pending{};
    bool backKey{};
    std::string shortcut;
    U32 iconRevision{};
    std::vector<uint8_t> pixels;
    bool visible() const { return handle && !(page.flags&AE_OG_SUSPEND); }
    bool inInbox() const { return visible() && !(page.flags&AE_OG_NO_THREAD); }
    bool enabled() const { return visible() && (page.flags&AE_OG_UNLOCKED) && !shortcut.empty(); }
};
struct Frame {
    bool phone{},foreign{},offline{},legacy{};
    U32 launch{},shortcut{},key{};
};
struct Router {
    std::array<Entry,capacity> slots{};
    Id generation{}, serial{},visit{},exitSince{};
    U32 owner{},origin{},cursor{},exit{},neutral{};
    bool shown{},phone{},held{},legacy{},offline{},focus{};
    bool captured() const { return shown && !legacy && !offline; }
    Entry* find(Id handle);
    void reset(Id next) noexcept;
    void remove(Id handle) noexcept;
    void post(U32 kind) noexcept;
    void clear(bool lost) noexcept;
    void open(U32 channel,U32 source) noexcept;
    void inbox() noexcept;
    void step(const Frame& f);
    void back(U32 mode,Id now) noexcept;
    void navigate(U32 key,Id now);
    int present(Id handle,const AeOgView& view,AeOgEvent& event);
    int leave(Id handle,Id token,Id revision,U32 mode);
};
Router& router() noexcept;
bool blocksScene() noexcept;
void forget(Id handle) noexcept;
void reset(Id generation) noexcept;
}
extern "C" __declspec(dllexport) int32_t AdultEnterpriseGetOnlygram(uint32_t major,uint32_t bytes,AeOnlygram* out);
