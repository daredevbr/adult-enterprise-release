// SPDX-License-Identifier: GPL-3.0-only
// Adult Enterprise, 2026-12-27. Lazy reader for the bounded 5.7 voice layout.
// Based on the native layout of charleskleinman/OStimGTA baf15f5f. See NOTICE.md.
#pragma once
#include "voice_bank.hpp"
#ifndef NOMINMAX
#define NOMINMAX
#endif
#include <windows.h>

namespace ae::game::voice {
class Files {
    static constexpr size_t maxPacks=32, maxFiles=128;
    static constexpr uint32_t maxWav=4u*1024u*1024u;
    static constexpr size_t maxPack=32u*1024u*1024u;
    static constexpr DWORD unsafe=FILE_ATTRIBUTE_REPARSE_POINT | FILE_ATTRIBUTE_DEVICE;
    static constexpr const wchar_t* branches[]{L"moan",L"moan_muffled",L"moan_intense",L"climax",L"kiss",L"laugh"};

    struct Handle {
        HANDLE value;
        ~Handle() { CloseHandle(value); }
    };
    struct Search {
        HANDLE value;
        ~Search() { FindClose(value); }
    };

    static uint64_t stamp(FILETIME time) {
        return (static_cast<uint64_t>(time.dwHighDateTime)<<32) | time.dwLowDateTime;
    }

    static bool folder(const std::wstring& path) {
        const auto a=GetFileAttributesW(path.c_str());
        return a!=INVALID_FILE_ATTRIBUTES && !(a&unsafe) && (a&FILE_ATTRIBUTE_DIRECTORY);
    }

    // Check the final object as well as the directory entries. A parent
    // changed to a junction after indexing may no longer lead to this file.
    static bool direct(HANDLE file,const std::wstring& path) {
        std::wstring final(32768,L'\0'), full(32768,L'\0');
        const DWORD n=GetFinalPathNameByHandleW(file,final.data(),static_cast<DWORD>(final.size()),0);
        const DWORD m=GetFullPathNameW(path.c_str(),static_cast<DWORD>(full.size()),full.data(),nullptr);
        if (!n || n>=final.size() || !m || m>=full.size()) return false;
        final.resize(n);
        full.resize(m);
        if (!full.starts_with(L"\\\\?\\")) full.insert(0,L"\\\\?\\");
        return CompareStringOrdinal(final.c_str(),-1,full.c_str(),-1,TRUE)==CSTR_EQUAL;
    }

    static bool read(const Wave& entry, Wave& loaded, bool custom, bool vocal) {
        const auto file=CreateFileW(entry.source.c_str(),GENERIC_READ,FILE_SHARE_READ,nullptr,OPEN_EXISTING,
                                    FILE_FLAG_OPEN_REPARSE_POINT | FILE_FLAG_SEQUENTIAL_SCAN,nullptr);
        if (file==INVALID_HANDLE_VALUE) return false;
        Handle handle{file};
        BY_HANDLE_FILE_INFORMATION info{};
        if (GetFileType(file)!=FILE_TYPE_DISK || !GetFileInformationByHandle(file,&info) ||
            (info.dwFileAttributes&(unsafe|FILE_ATTRIBUTE_DIRECTORY)) || info.nFileSizeHigh ||
            info.nFileSizeLow!=entry.bytes || stamp(info.ftLastWriteTime)!=entry.modified ||
            (custom && (info.nNumberOfLinks!=1 || !direct(file,entry.source)))) return false;
        std::vector<uint8_t> raw(entry.bytes);
        DWORD received{};
        return ReadFile(file,raw.data(),entry.bytes,&received,nullptr) && received==entry.bytes &&
               decode(raw,custom,vocal,loaded);
    }

    template<class Visit>
    static void enumerate(const std::wstring& root, const wchar_t* glob, Visit visit) {
        if (!folder(root)) return;
        WIN32_FIND_DATAW file{};
        const auto h=FindFirstFileW((root+glob).c_str(),&file);
        if (h==INVALID_HANDLE_VALUE) return;
        Search search{h};
        do {
            if (!(file.dwFileAttributes&unsafe) && !visit(file)) break;
        } while (FindNextFileW(h,&file));
    }

    struct Budget {
        size_t files{}, bytes{};
        bool exceeded() const { return files>maxFiles || bytes>maxPack; }
    };

    void scan(Pack& pack,const std::wstring& dir,const std::string& name,Budget* budget,bool vocal) {
        if (budget && budget->exceeded()) return;
        enumerate(dir,L"\\*.wav",[&](const WIN32_FIND_DATAW& fd) {
            if ((fd.dwFileAttributes&FILE_ATTRIBUTE_DIRECTORY) || fd.nFileSizeHigh ||
                fd.nFileSizeLow<44 || fd.nFileSizeLow>(budget ? maxWav : maxPack)) return true;
            const std::wstring_view leaf(fd.cFileName);
            if (leaf.size()<=4 || CompareStringOrdinal(fd.cFileName+leaf.size()-4,4,L".wav",4,TRUE)!=CSTR_EQUAL)
                return true;
            Wave entry{};
            entry.source=dir+L"\\"+fd.cFileName;
            entry.bytes=fd.nFileSizeLow;
            entry.modified=stamp(fd.ftLastWriteTime);
            if (budget) {
                ++budget->files;
                budget->bytes+=entry.bytes;
                if (budget->exceeded()) return false;
                pack.categories[name].clips.push_back(std::move(entry));
            } else {
                Wave loaded{};
                if (read(entry,loaded,false,vocal)) {
                    pack.categories[name].clips.push_back(std::move(loaded));
                    ++bank.total;
                }
            }
            return true;
        });
    }

    void scanActor(Pack& pack,const std::wstring& root,Budget* budget) {
        if (!folder(root)) return;
        for (auto branch:branches) {
            const std::wstring path=root+L"\\"+branch;
            if (!folder(path)) continue;
            std::string name;
            for (wchar_t c:std::wstring_view(branch)) name.push_back(static_cast<char>(c));
            if (name=="kiss" || name=="laugh") {
                scan(pack,path,name,budget,true);
            } else {
                scan(pack,path+L"\\female",name+"_f",budget,true);
                scan(pack,path+L"\\male",name+"_m",budget,true);
            }
        }
    }
public:
    Bank bank;
    Cache cache;

    Files()=default;
    Files(const Files&)=delete;
    Files& operator=(const Files&)=delete;

    void clear() {
        cache={};
        bank={};
    }

    void load(const std::wstring& sounds) {
        clear();
        if (!folder(sounds)) return;
        scanActor(bank.builtin,sounds+L"\\actor",nullptr);
        const auto fx=sounds+L"\\effects";
        if (folder(fx)) {
            for (const std::string name:{"thrust","suck","suck_stop","spank","hj"})
                scan(bank.builtin,fx+L"\\"+std::wstring(name.begin(),name.end()),name,nullptr,false);
        }
        const auto root=sounds+L"\\voices";
        enumerate(root,L"\\*",[&](const WIN32_FIND_DATAW& fd) {
            if (!(fd.dwFileAttributes&FILE_ATTRIBUTE_DIRECTORY)) return true;
            const std::wstring_view name(fd.cFileName);
            if (name.size()>48 || std::any_of(name.begin(),name.end(),[](wchar_t c){return c>127;}))
                return true;
            Pack pack;
            for (wchar_t c:name) pack.display.push_back(static_cast<char>(c));
            if (!allowedPack(pack.display)) return true;
            const auto key=lower(pack.display);
            Budget budget{};
            scanActor(pack,root+L"\\"+fd.cFileName,&budget);
            if (!budget.exceeded() && budget.files && bank.packs.emplace(key,std::move(pack)).second)
                bank.total+=budget.files;
            return bank.packs.size()<maxPacks;
        });
    }

    template<class Random>
    const Wave* select(std::string_view event,VoiceKind kind,bool female,std::string_view selected,
                       float& pitch,Random random) {
        const auto original=pitch;
        // Bound per-trigger work on corrupt archives. Once rejected a clip is
        // never retried until reload. Retain the original pitch on fallback.
        for (int n=0; n<=3; ++n) {
            pitch=original;
            auto* pool=kind==VoiceKind::none ? bank.builtin.find(event)
                : bank.resolve(kind,female,n<3 ? selected : "default",random(),pitch);
            auto* clip=pool ? pool->choose(random()) : nullptr;
            if (!clip) return nullptr;
            if (cache.prepare(*clip,[](const Wave& source,Wave& loaded) {
                return read(source,loaded,true,source.rate==0);
            })) return clip;
        }
        return nullptr;
    }
};
} // namespace ae::game::voice
