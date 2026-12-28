#include "onlygram.hpp"
#include "service.hpp"



#include <algorithm>
#include <cstring>
#include <utility>
#define WIN32_LEAN_AND_MEAN
#define NOMINMAX
#include <windows.h>

namespace ae::og {
namespace {
constexpr U32 appFlags=AE_OG_APP|AE_OG_NO_THREAD|AE_OG_PROGRESS;
constexpr U32 flags=AE_OG_UNREAD|AE_OG_LANGUAGE_KEY|AE_OG_UNLOCKED|AE_OG_SUSPEND|appFlags;
constexpr U32 rowFlags=AE_OG_BACK_ROW|AE_OG_MARKED|AE_OG_DISABLED;

bool copyText(std::string& dest,const char* source,size_t limit,bool required=false) {
    if (!source) return !required;
    const auto length=strnlen_s(source,limit+1);
    if (!length) return !required;
    if (length>limit || !MultiByteToWideChar(CP_UTF8,MB_ERR_INVALID_CHARS,source,
                                              static_cast<int>(length),nullptr,0)) return false;
    dest.assign(source,length);
    return std::none_of(dest.begin(),dest.end(),[](unsigned char c){
        return c<32 && c!='\n' && c!='\t' && c!='\r';
    });
}
bool copyPage(const AeOgView& v,Page& p) {
    const bool app=v.flags&AE_OG_APP;
    if (((v.flags&appFlags) && v.channel!=AE_OG_WI) ||
        (app && (!v.visit || !(v.flags&AE_OG_UNLOCKED) || v.bubbleCount)) ||
        ((v.flags&AE_OG_PROGRESS) ? (!app || v.reserved>100) : v.reserved!=0) ||
        (v.flags&~flags) || (v.language!=AE_LANG_EN && v.language!=AE_LANG_PT) ||
        v.rowCount>AE_OG_MAX_ROWS || v.bubbleCount>AE_OG_MAX_BUBBLES ||
        (v.rowCount && !v.rows) || (v.bubbleCount && !v.bubbles) ||
        (v.visit==0)!=(v.page==0) || (v.visit==0 && (v.rowCount || v.bubbleCount))) return false;
    if (!copyText(p.name,v.name,96,true) || !copyText(p.preview,v.preview,192) ||
        !copyText(p.title,v.title,128,v.visit!=0) || !copyText(p.subtitle,v.subtitle,192) ||
        !copyText(p.body,v.body,2048) || !copyText(p.hint,v.hint,96)) return false;
    p.selected=v.selected;
    p.revision=v.page;
    p.lang=v.language;
    p.flags=v.flags;
    p.progress=v.reserved;
    bool selected=v.rowCount==0 && !v.selected;
    p.rows.reserve(v.rowCount);
    for (U32 i=0;i<v.rowCount;++i) {
        const auto& r=v.rows[i];
        if (!r.id || (r.flags&~rowFlags) || std::any_of(p.rows.begin(),p.rows.end(),
                [&](const Row& prev){return prev.id==r.id;})) return false;
        Row row{r.id,r.flags};
        if (!copyText(row.label,r.label,192,true) || !copyText(row.detail,r.detail,192)) return false;
        selected|=r.id==v.selected;
        p.rows.push_back(std::move(row));
    }
    if (!selected) return false;
    p.bubbles.reserve(v.bubbleCount);
    for (U32 i=0;i<v.bubbleCount;++i) {
        const auto& b=v.bubbles[i];
        Bubble bubble{b.outgoing!=0};
        if (b.reserved || b.outgoing>1 || !copyText(bubble.text,b.text,1024,true)) return false;
        p.bubbles.push_back(std::move(bubble));
    }
    return true;
}

int32_t present(Id handle,const AeOgView* view,AeOgEvent* event) noexcept {
    if (!event) return AE2_INVALID;
    *event={};
    if (!handle || !view || view->size!=sizeof(AeOgView) || !view->channel ||
        view->channel>capacity) return AE2_INVALID;
    try { return router().present(handle,*view,*event); }
    catch (...) { return AE2_FAILED; }
}
int32_t leave(Id handle,Id token,Id revision,U32 mode) noexcept {
    if (!handle) return AE2_INVALID;
    try { return router().leave(handle,token,revision,mode); }
    catch (...) { return AE2_FAILED; }
}
int32_t withdraw(Id handle) noexcept {
    if (!handle) return AE2_INVALID;
    runtime::Environment env{};
    bool busy{};
    if (int rc=runtime::clientFrame(handle,env,busy)) return rc;
    forget(handle);
    return AE2_OK;
}
}
Router& router() noexcept { static Router instance; return instance; }
bool blocksScene() noexcept { return router().shown || router().phone; }
void forget(Id handle) noexcept { router().remove(handle); }
void reset(Id generation) noexcept { router().reset(generation); }

Entry* Router::find(Id handle) {
    if (handle) for (auto& e:slots) if (e.handle==handle) return &e;
    return nullptr;
}
void Router::reset(Id next) noexcept {
    const auto previous=serial;
    *this={};
    serial=previous;
    generation=next;
}
void Router::remove(Id handle) noexcept {
    auto* e=find(handle);
    if (!e) return;
    if (owner && &slots[owner-1]==e) clear(true);
    *e={};
}
void Router::post(U32 kind) noexcept {
    auto& e=slots[owner-1];
    e.backKey=false;
    e.pending={generation,visit,e.page.revision,++serial,kind,origin,
               kind==AE_OG_OPEN?0u:e.page.selected,0};
}
void Router::clear(bool lost) noexcept {
    if (owner) {
        post(lost?AE_OG_LOST:AE_OG_CLOSED);
        slots[owner-1].page.revision=0;
    }
    owner=origin=exit=neutral=0;
    visit=exitSince=0;
    shown=held=false;
}
void Router::open(U32 channel,U32 source) noexcept {
    if (!channel || channel>capacity) return;
    auto& e=slots[channel-1];
    if (e.pending.kind || !(source==AE_OG_SHORTCUT ? e.enabled() : e.inInbox())) return;
    owner=channel;
    origin=source;
    visit=++serial;
    neutral=2;
    shown=true;
    post(AE_OG_OPEN);
}
void Router::inbox() noexcept {
    shown=true;
    origin=AE_OG_INBOX;
    neutral=2;
    if (cursor && slots[cursor-1].inInbox()) return;
    cursor=0;
    for (U32 i=0;i<capacity;++i) if (slots[i].inInbox()) { cursor=i+1; break; }
}
void Router::back(U32 mode,Id now) noexcept {
    exit=mode;
    exitSince=now;
    neutral=2;
}
void Router::navigate(U32 key,Id now) {
    if (owner) {
        auto& e=slots[owner-1];
        if (!e.page.revision || e.pending.kind) return;
        const bool backKey=key==AE_OG_BACK;
        if (key==AE_OG_LANGUAGE && !(e.page.flags&AE_OG_LANGUAGE_KEY)) return;
        if (key==AE_OG_ACCEPT) for (const auto& row:e.page.rows) if (row.id==e.page.selected) {
            if (row.flags&AE_OG_DISABLED) return;
            if (row.flags&AE_OG_BACK_ROW) key=AE_OG_BACK;
        }
        post(key);
        e.backKey=backKey;
        return;
    }
    if (key==AE_OG_BACK || (key==AE_OG_ACCEPT && !cursor)) { back(AE_OG_EXIT,now); return; }
    if (key==AE_OG_ACCEPT) { open(cursor,AE_OG_INBOX); return; }
    if (key!=AE_OG_DOWN && key!=AE_OG_UP) return;
    do {
        cursor=(cursor+(key==AE_OG_DOWN?1u:capacity))%(capacity+1);
    } while (cursor && !slots[cursor-1].inInbox());
}
int Router::present(Id handle,const AeOgView& v,AeOgEvent& out) {
    runtime::Environment env{};
    bool busy{};
    if (int rc=runtime::clientFrame(handle,env,busy)) return rc;
    if (generation!=v.generation || generation!=env.generation) return AE2_STALE;
    if (legacy) return AE2_CONFLICT;
    if (offline) return AE2_UNAVAILABLE;
    auto& e=slots[v.channel-1];
    if ((e.handle && e.handle!=handle) || (!e.handle && find(handle))) return AE2_CONFLICT;
    const bool here=owner==v.channel;
    const bool terminal=e.pending.kind==AE_OG_LOST || e.pending.kind==AE_OG_CLOSED;
    if (terminal && (!v.visit || v.visit==e.pending.visit)) {
        out=std::exchange(e.pending,{});
        out.state=phone?AE_OG_PHONE_OPEN:0;



        e.updated=env.now;
        return AE2_OK;
    }
    if (v.visit && (!here || v.visit!=visit || v.page<e.page.revision)) return AE2_STALE;
    if (here && !v.visit && e.pending.kind!=AE_OG_OPEN && !(v.flags&AE_OG_SUSPEND))
        return AE2_STALE;
    Page page;
    if (!copyPage(v,page)) return AE2_INVALID;
    const bool switching=here && v.page && e.page.revision && ((page.flags^e.page.flags)&AE_OG_APP);
    // A client cannot silently change which action a sampled button means.
    if (here && v.page && v.page==e.page.revision) {
        if (switching || page.selected!=e.page.selected || page.rows.size()!=e.page.rows.size()) return AE2_STALE;
        for (size_t i=0;i<page.rows.size();++i)
            if (page.rows[i].id!=e.page.rows[i].id || page.rows[i].flags!=e.page.rows[i].flags)
                return AE2_STALE;
    }
    std::string label;
    if (auto* icon=v.shortcut) {
        if (!(v.flags&AE_OG_UNLOCKED) || !icon->revision || !icon->rgba ||
            icon->bytes!=AE_OG_ICON_BYTES || !copyText(label,icon->label,64,true)) return AE2_INVALID;
        if (icon->revision!=e.iconRevision) {
            std::vector<uint8_t> rgba(icon->rgba,icon->rgba+icon->bytes);
            e.pixels.swap(rgba);
            e.iconRevision=icon->revision;
        }
    } else {
        e.iconRevision=0;
        e.pixels.clear();
    }
    e.shortcut=std::move(label);
    e.handle=handle;
    e.updated=env.now;
    e.page=std::move(page);
    // A link changes applications within the same VISE overlay. Neither a
    // sampled Back nor a held Accept belongs to the newly opened application.
    if (switching && !exit) {
        neutral=2;
        e.pending={};
        e.backKey=false;
    }
    if (here && (!e.visible() || (origin==AE_OG_SHORTCUT && !e.enabled()) ||
        (origin==AE_OG_INBOX && !e.inInbox() && !(v.flags&AE_OG_APP)) || busy || !env.focused))
        clear(true);
    // A physical Back on a changing list still belongs to the last visible
    // screen. Never retarget it or preserve an old Accept on a "Back" row.
    const bool priorBack=e.backKey && e.pending.kind==AE_OG_BACK && here &&
                         e.pending.visit==v.visit && e.pending.generation==generation && !exit;
    if (e.pending.kind && e.pending.kind!=AE_OG_OPEN && e.pending.kind!=AE_OG_CLOSED &&
        e.pending.kind!=AE_OG_LOST && e.pending.page!=v.page && !priorBack) e.pending={};
    out=std::exchange(e.pending,{});



    e.backKey=false;
    out.generation=generation;
    if (owner==v.channel) {
        out.state|=AE_OG_VIEWING;
        if (exit) out.state|=AE_OG_RELEASING;
    }
    if (phone) out.state|=AE_OG_PHONE_OPEN;



    return AE2_OK;
}
int Router::leave(Id handle,Id token,Id revision,U32 mode) {
    runtime::Environment env{};
    bool busy{};
    if (int rc=runtime::clientFrame(handle,env,busy)) return rc;
    if (mode!=AE_OG_RETURN && mode!=AE_OG_EXIT) return AE2_INVALID;
    if (!owner || !token || !revision || visit!=token || slots[owner-1].handle!=handle ||
        revision!=slots[owner-1].page.revision) return AE2_STALE;
    if (exit || busy) return AE2_BUSY;
    back(mode,env.now);
    return AE2_OK;
}
void Router::step(const Frame& f) {
    runtime::Environment env{};
    bool busy{};
    const auto rc=runtime::clientFrame(0,env,busy);
    phone=f.phone;
    legacy=f.legacy;
    offline=f.offline;
    focus=env.focused;
    if (rc || generation!=env.generation || legacy || offline) {
        clear(true);
        return;
    }
    bool any=false,threads=false;
    for (auto& e:slots) {
        if (e.handle && env.now-e.updated>runtime::timeouts::page) remove(e.handle);
        any|=e.visible();
        threads|=e.inInbox();
    }
    if (!any || !phone || f.foreign || busy || !focus || (owner && !slots[owner-1].visible())) {
        clear(true);
        return;
    }
    // A stuck controller must not hold phone capture indefinitely. LOST
    // cancels the queued intention. CLOSED still requires physical release.
    if (exit && env.now-exitSince>=runtime::timeouts::releasePhone) {
        clear(true);
        return;
    }
    if (!shown) {
        if (f.launch==AE_OG_INBOX && threads) inbox();
        else if (f.launch==AE_OG_SHORTCUT) open(f.shortcut,AE_OG_SHORTCUT);
        if (shown) held=f.key!=0;
        return;
    }
    if (!owner && !threads) { clear(true); return; }
    if (!owner && cursor && !slots[cursor-1].inInbox()) inbox();
    if (f.key) {
        if (!held && !neutral && !exit) navigate(f.key,env.now);
        held=true;
        return;
    }
    held=false;
    if (neutral && !--neutral && exit) {
        const bool toInbox=threads && origin==AE_OG_INBOX && exit==AE_OG_RETURN &&
                           (!owner || !(slots[owner-1].page.flags&AE_OG_APP));
        clear(false);
        if (toInbox) inbox();
    }
}
}
extern "C" int32_t AdultEnterpriseGetOnlygram(uint32_t major,uint32_t bytes,AeOnlygram* out) {
    if (major!=AE_OG_MAJOR) return AE2_UNSUPPORTED;
    if (!out || bytes!=sizeof(AeOnlygram)) return AE2_INVALID;
    *out={AE_OG_MAJOR,sizeof(AeOnlygram),AE_RUNTIME_VERSION,0,ae::og::present,ae::og::leave,ae::og::withdraw};
    return AE2_OK;
}
