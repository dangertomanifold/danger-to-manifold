#pragma once
// Ours: the number of the mod's release, e.g. "144", shown on the disc picker and on the title. Nobody types it in: the
// release's .bat hands over its own file name in GT2_RELEASE (GRAJ-HAMOWNIA-144), so a release that only brings new data
// has its own number too. Without it the program's file name counts (gt2game-hamownia-144.exe).
#include <cstddef>
#include <string>
#include <string_view>

namespace gt2game {

// The digits after the last '-' of a file name, with or without a path and an extension; empty when there are none.
inline std::string ReleaseNumberIn(std::string_view name) {
    if (const size_t slash = name.find_last_of("/\\"); slash != std::string_view::npos) name.remove_prefix(slash + 1);
    const size_t dash = name.rfind('-');
    if (dash == std::string_view::npos) return {};
    name.remove_prefix(dash + 1);
    size_t digits = 0;
    while (digits < name.size() && name[digits] >= '0' && name[digits] <= '9') ++digits;
    if (digits == 0 || digits > 5 || (digits < name.size() && name[digits] != '.')) return {};
    return std::string(name.substr(0, digits));
}

inline std::string ReleaseNumber(const char* fromBat, const char* program) {
    std::string number = fromBat ? ReleaseNumberIn(fromBat) : std::string();
    if (number.empty() && program) number = ReleaseNumberIn(program);
    return number;
}

inline std::string releaseNumber; // of this run (main.cpp); empty = not a release of the mod, nothing is shown

} // namespace gt2game
