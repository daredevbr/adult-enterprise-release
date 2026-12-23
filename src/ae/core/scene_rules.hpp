#pragma once
#include <string_view>

namespace ae::rules {
constexpr std::string_view gestureId(bool kiss) {
    return kiss ? "ostim2pstandingkissmf" : "ostim2pstandinghugmf";
}
constexpr std::string_view action(std::string_view verb) {
    return verb=="kissing" ? "kiss" : verb;
}
constexpr bool sex(std::string_view intended, std::string_view actual) {
    return intended.empty() || actual.empty() || intended==actual;
}
constexpr bool surface(std::string_view type, std::string_view support) {
    if (type==support) return true;
    if (support=="bench") return type=="chair";
    if (support=="bed") return type=="doublebed" || type=="singlebed" || type=="bedroll";
    return (support=="singlebed" || support=="doublebed") && type=="bed";
}
}
