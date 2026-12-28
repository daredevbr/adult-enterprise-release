#pragma once
#include "ae/adapters/playlist_file.hpp"

namespace ae::adapters {
// Favorites describe whole ordered choices. The catalog, current stage, cast
// and playlist repetition count are deliberately absent from the document.
class FavoriteFile {
    using Json=ostim::JsonValue;
    using Path=std::filesystem::path;
    Path file;
    std::optional<std::string> baseline;
    bool ready{};

    static bool decode(const std::string& data,playlist::List& out) {
        Json root;
        if (!ostim::json_detail::Parser(data,true).parse(root,nullptr) ||
            !root.isObject() || root.size()!=2) return false;
        const auto& doc=std::as_const(root);
        const auto& version=doc["version"];
        const auto& entries=doc["favorites"];
        if (!version.isNumber() || version.nVal!=1. || !entries.isArray() ||
            entries.size()>playlist::maxItems) return false;
        std::set<playlist::Series> seen;
        for (const auto& stages:entries.asArray()) {
            if (!stages.isArray() || stages.size()>playlist::maxStages) return false;
            playlist::Entry entry;
            for (const auto& key:stages.asArray()) {
                if (!key.isArray() || key.size()!=2 ||
                    !key.aVal[0].isString() || !key.aVal[1].isString()) return false;
                entry.stages.push_back({key.aVal[0].sVal,key.aVal[1].sVal});
            }
            if (!valid(entry)) return false;
            if (seen.insert(entry.stages).second) out.push_back(std::move(entry));
        }
        return true;
    }

    static std::string encode(const playlist::List& data) {
        Json entries=Json::array();
        for (const auto& entry:data) {
            Json stages=Json::array();
            for (const auto& key:entry.stages)
                stages.aVal.emplace_back(Json::Array{Json(key.pack),Json(key.name)});
            entries.aVal.push_back(std::move(stages));
        }
        Json root=Json::object();
        root["version"]=1;
        root["favorites"]=std::move(entries);
        return ostim::dumpJson(root,-1)+"\n";
    }

    bool unchanged() {
        std::optional<std::string> current;
        if (!PlaylistFile::read(file,current) || current!=baseline) ready=false;
        return ready;
    }
public:
    enum class Result { saved, session, invalid };

    static bool valid(const playlist::Entry& entry) {
        return playlist::valid(entry) &&
            std::all_of(entry.stages.begin(),entry.stages.end(),[](const auto& key) {
                return PlaylistFile::text(key.pack) && PlaylistFile::text(key.name) &&
                       content::stem(key.name);
            });
    }

    bool load(const Path& path,playlist::List& data) {
        ready=false;
        file=path;
        playlist::List parsed;
        if (path.filename()!=L"favorites.json" || !PlaylistFile::read(file,baseline) ||
            (baseline && !decode(*baseline,parsed))) return false;
        data=std::move(parsed);
        ready=true;
        return true;
    }
    bool writable() const { return ready; }

    Result save(const playlist::List& data) {
        if (data.size()>playlist::maxItems) return Result::invalid;
        const auto next=encode(data);
        playlist::List check;
        if (next.size()>PlaylistFile::maxBytes || !decode(next,check) || check!=data)
            return Result::invalid;
        if (!ready || !unchanged()) return Result::session;
        if (next==baseline) return Result::saved;

        // One writer per folder across sessions. Never wait on a second
        // writer or delete a pre-existing lock. Windows closes it on exit.
        auto lock=file;
        lock+=L".pending";
        struct Lease {
            HANDLE handle;
            ~Lease() { if (handle!=INVALID_HANDLE_VALUE) CloseHandle(handle); }
        } lease{CreateFileW(lock.c_str(),GENERIC_WRITE|DELETE,0,nullptr,CREATE_NEW,
                           FILE_ATTRIBUTE_TEMPORARY|FILE_FLAG_DELETE_ON_CLOSE,nullptr)};
        if (lease.handle==INVALID_HANDLE_VALUE) return Result::session;
        if (!writePreferenceFile(file,[&](std::ostream& stream) {
                stream.write(next.data(),std::streamsize(next.size()));
            },std::ios::binary,[&]{ return unchanged(); })) return Result::session;
        baseline=next;
        return Result::saved;
    }
};
}
