#pragma once
#include <map>
#include <string>

namespace ae {
// Graph keys only. A colon cannot occur in a local Windows stem. No graph
// key is ever interpreted as a path. Qualify collisions, preserve unique IDs.
class SceneIds {
    std::map<std::string,std::map<std::string,size_t>> stems;
public:
    void add(const std::string& pack,const std::string& stem) {
        ++stems[stem][pack];
    }
    std::string resolve(const std::string& pack,const std::string& stem) const {
        if (stem.find(':')!=std::string::npos) return {};
        const auto it=stems.find(stem);
        if (it==stems.end()) return stem;
        const auto& variants=it->second;
        if (variants.size()==1) return variants.begin()->second==1?stem:std::string{};
        const auto match=variants.find(pack);
        if (match==variants.end() || match->second!=1) return {};
        return qualified(pack,stem);
    }
    static std::string qualified(const std::string& pack,const std::string& stem) {
        static constexpr char hex[]="0123456789abcdef";
        std::string out=stem+":";
        for (unsigned char c:pack) {
            out+=hex[c>>4];
            out+=hex[c&15];
        }
        return out;
    }
};
}
