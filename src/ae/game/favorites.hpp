#pragma once
#include "ae/adapters/favorite_file.hpp"

namespace ae::game::favorites {
using Result=adapters::FavoriteFile::Result;

// Script-owned. No lookup at load time: unavailable packs keep their places.
// Resolve the complete entry against the current cast before playing it.
class Book {
    adapters::FavoriteFile file;
    playlist::List entries;
    bool unsaved{};

    Result commit(playlist::List next) {
        auto result=file.save(next);
        if (result!=Result::invalid) {
            entries=std::move(next);
            unsaved=result==Result::session;
        }
        return result;
    }
public:
    bool load(const std::filesystem::path& path) {
        if (unsaved) return false;
        return file.load(path,entries);
    }
    bool sessionOnly() const { return unsaved || !file.writable(); }
    bool writable() const { return file.writable(); }
    const playlist::List& items() const { return entries; }

    int indexOf(const playlist::Entry& entry) const {
        for (size_t i=0;i<entries.size();++i)
            if (entries[i].stages==entry.stages) return int(i);
        return -1;
    }
    Result erase(size_t row) {
        if (row>=entries.size()) return Result::invalid;
        auto next=entries;
        playlist::edit(next,playlist::Edit::erase,row);
        return commit(std::move(next));
    }
    Result toggle(const playlist::Entry& entry) {
        if (!adapters::FavoriteFile::valid(entry)) return Result::invalid;
        auto index=indexOf(entry);
        if (index>=0) return erase(size_t(index));
        if (entries.size()>=playlist::maxItems) return Result::invalid;
        auto next=entries;
        next.push_back({entry.stages});
        return commit(std::move(next));
    }
};
}
