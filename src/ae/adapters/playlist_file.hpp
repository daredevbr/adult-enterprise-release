#pragma once
#include "ae/core/playlist.hpp"
#include "ae/game/content.hpp"
#include "ae/adapters/preference_file.hpp"
#include "json_mini.h"
#include <algorithm>
#include <cmath>

namespace ae::adapters {
// Explicitly saved local preference. No scene paths, handles, participants,
// account identifiers, in-flight cursor or automatic launch on load.
class PlaylistFile {
    friend class FavoriteFile; // Share bounded UTF-8 reads and key checks, never the list state.
    using Json=ostim::JsonValue;
    using Library=playlist::Library;
    using Path=std::filesystem::path;
    static constexpr size_t maxBytes=1024*1024;
    Path file;
    std::optional<std::string> baseline;
    bool ready{};

    static bool text(const std::string& s) {
        return !s.empty() && s.size()<=255 &&
            std::none_of(s.begin(),s.end(),[](unsigned char c){ return c<32 || c==127; }) &&
            MultiByteToWideChar(CP_UTF8,MB_ERR_INVALID_CHARS,s.data(),int(s.size()),nullptr,0)>0;
    }

    static bool read(const Path& path,std::optional<std::string>& value) {
        namespace fs=std::filesystem;
        if (!path.is_absolute() || !content::local(path.parent_path())) return false;
        std::error_code ec;
        auto info=fs::symlink_status(path,ec);
        if (info.type()==fs::file_type::not_found) { value.reset(); return true; }
        if (ec || !fs::is_regular_file(info) || !content::ordinary(path) ||
            fs::hard_link_count(path,ec)!=1 || ec) return false;
        const auto count=fs::file_size(path,ec);
        if (ec || count>maxBytes) return false;
        std::ifstream input(path,std::ios::binary);
        value.emplace(size_t(count),'\0');
        return input.read(value->data(),std::streamsize(count)) &&
               input.peek()==std::char_traits<char>::eof() && !input.bad();
    }

    static bool decode(const std::string& data,Library& out) {
        Json root;
        if (!ostim::json_detail::Parser(data,true).parse(root,nullptr) ||
            !root.isObject() || root.size()!=2) return false;
        const auto& doc=std::as_const(root);
        const auto& version=doc["version"];
        const auto& lists=doc["lists"];
        if (!version.isNumber() || version.nVal!=1. || !lists.isArray() ||
            lists.size()!=out.size()) return false;
        size_t index=0;
        for (const auto& list:lists.asArray()) {
            if (!list.isArray() || list.size()>playlist::maxItems) return false;
            for (const auto& item:list.asArray()) {
                const auto& stages=item["stages"];
                const auto& cycles=item["cycles"];
                if (!item.isObject() || item.size()!=2 || !cycles.isNumber() ||
                    !(cycles.nVal>=1 && cycles.nVal<=playlist::maxCycles) ||
                    cycles.nVal!=std::floor(cycles.nVal) ||
                    !stages.isArray() || stages.size()>playlist::maxStages) return false;
                playlist::Entry entry{{},unsigned(cycles.nVal)};
                for (const auto& key:stages.asArray()) {
                    if (!key.isArray() || key.size()!=2) return false;
                    const auto& pack=key.aVal[0];
                    const auto& id=key.aVal[1];
                    if (!pack.isString() || !text(pack.sVal) || !id.isString() ||
                        !text(id.sVal) || !content::stem(id.sVal)) return false;
                    entry.stages.push_back({pack.sVal,id.sVal});
                }
                if (!playlist::edit(out[index],playlist::Edit::append,0,std::move(entry))) return false;
            }
            ++index;
        }
        return true;
    }

    static std::string encode(const Library& data) {
        Json lists=Json::array();
        for (auto& list:data) {
            Json items=Json::array();
            for (auto& entry:list) {
                Json stages=Json::array();
                for (auto& key:entry.stages)
                    stages.aVal.emplace_back(Json::Array{Json(key.pack),Json(key.name)});
                Json item=Json::object();
                item["cycles"]=entry.cycles;
                item["stages"]=std::move(stages);
                items.aVal.push_back(std::move(item));
            }
            lists.aVal.push_back(std::move(items));
        }
        Json root=Json::object();
        root["version"]=1;
        root["lists"]=std::move(lists);
        return ostim::dumpJson(root,-1)+"\n";
    }

public:
    bool load(const Path& directory,Library& data) {
        ready=false;
        file=directory/L"playlists.json";
        Library parsed;
        if (!read(file,baseline) || (baseline && !decode(*baseline,parsed))) return false;
        data=std::move(parsed);
        ready=true;
        return true;
    }
    bool writable() const { return ready; }
    bool save(const Library& data) {
        if (!ready) return false;
        auto next=encode(data);
        Library check;
        if (next.size()>maxBytes || !decode(next,check) || check!=data) return false;
        std::optional<std::string> current;
        if (!read(file,current) || current!=baseline) { ready=false; return false; }
        if (baseline==next) return true;
        if (!writePreferenceFile(file,[&](std::ostream& stream){
            stream.write(next.data(),std::streamsize(next.size()));
        },std::ios::binary)) return false;
        baseline=std::move(next);
        return true;
    }
};
}
