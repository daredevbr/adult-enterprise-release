#pragma once
#include <chrono>
#include <filesystem>
#include <fstream>
#include <string>
#include <thread>

namespace ae::adapters {
// On Windows, even after a successful close, another reader can briefly
// deny replacement. Retry only this final rename, never the writer.
template<class Rename>
bool replacePreference(Rename rename) {
    constexpr int accessDenied=5, sharingViolation=32;
    for (unsigned attempt=0;;++attempt) {
        const auto ec=rename();
        if (!ec) return true;
        if (attempt==2 || ec.category()!=std::system_category() ||
            (ec.value()!=accessDenied && ec.value()!=sharingViolation)) return false;
        if (!attempt) std::this_thread::yield();
        else std::this_thread::sleep_for(std::chrono::milliseconds(2));
    }
}

// Write next to the destination. Never open the player's last good file for
// truncation. Only clean the scratch directory exclusively created here.
template<class Writer,class Current>
bool writePreferenceFile(const std::filesystem::path& path,Writer write,
                         std::ios::openmode mode,Current current) {
    namespace fs=std::filesystem;
    if (path.empty() || !path.has_filename()) return false;
    auto folder=path;
    folder+=".saving-"+std::to_string(std::chrono::steady_clock::now().time_since_epoch().count());
    std::error_code ec;
    if (path.has_parent_path()) fs::create_directories(path.parent_path(),ec);
    if (ec || !fs::create_directory(folder,ec)) return false;
    struct Scratch {
        fs::path folder,file;
        ~Scratch() {
            std::error_code ignored;
            fs::remove(file,ignored);
            fs::remove(folder,ignored);
        }
    } scratch{folder,folder/"pending.tmp"};
    std::ofstream output(scratch.file,mode|std::ios::trunc);
    if (!output) return false;
    write(output);
    output.close();
    if (!output) return false;
    return replacePreference([&] {
        if (!current()) return std::make_error_code(std::errc::operation_canceled);
        fs::rename(scratch.file,path,ec);
        return ec;
    });
}

template<class Writer>
bool writePreferenceFile(const std::filesystem::path& path,Writer write,
                         std::ios::openmode mode=std::ios::out) {
    return writePreferenceFile(path,write,mode,[]{ return true; });
}
}
