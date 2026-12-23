#pragma once
#ifndef WIN32_LEAN_AND_MEAN
#define WIN32_LEAN_AND_MEAN
#endif
#ifndef NOMINMAX
#define NOMINMAX
#endif
#include <windows.h>
#include <filesystem>
#include <string_view>

namespace ae::content {
// Scene metadata can reference a clip stem, never an arbitrary file or alternate stream.
inline bool stem(std::string_view name) noexcept {
    return !name.empty() && name.size()<=255 && name.front()!=' ' && name.back()!=' ' &&
           name.back()!='.' && name.find_first_of("/\\:*?\"<>|")==name.npos &&
           name.find('\0')==name.npos && name.find_first_of("\r\n\t")==name.npos;
}
inline bool ordinary(const std::filesystem::path& path) {
    if (path.empty() || path.filename()==L"..") return false;
    const auto attrs=GetFileAttributesW(path.c_str());
    return attrs!=INVALID_FILE_ATTRIBUTES && !(attrs&FILE_ATTRIBUTE_REPARSE_POINT);
}
inline bool local(std::filesystem::path path) {
    if (path.empty()) return false;
    while (path.has_relative_path()) {
        if (!ordinary(path)) return false;
        path=path.parent_path();
    }
    return true;
}
}
