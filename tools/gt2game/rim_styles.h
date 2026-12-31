#pragma once
// What the wheel shop sells: GT4's 222 rims, sorted by eye into styles and finishes. One letter a rim, in the order of the
// pack's list (make_gt4_rims.py). GT2's flat pictures behind them in the list are no longer sold; cars that wear them keep them.
#include <array>
#include <cstddef>
#include <string_view>

namespace gt2game::rim_styles {
struct Kind { char code; const char* name; };
constexpr std::array<Kind, 8> kStyles{{{'3', "3-spoke"}, {'5', "5-spoke"}, {'6', "6-spoke"}, {'7', "7 & 8-spoke"}, {'N', "Multi-spoke"}, {'T', "Twin-spoke"}, {'M', "Mesh"}, {'D', "Disc & classic"}}};
constexpr std::array<Kind, 6> kFinishes{{{'S', "Silver"}, {'W', "White"}, {'K', "Black"}, {'G', "Gold & bronze"}, {'C', "Polished"}, {'R', "Coloured"}}};
constexpr std::string_view kStyleOf =
    "MMMMMMMMMMMNMMMMNMMN6N655D75M5MM55557T3N73T77NN5N7NNN55M7765N67N57N7377777"
    "3T756676N555TNTT555DD5ND5TN65MT55T5655TN5TN555575TN55DTDD55553666D355M6566"
    "665665557NNTT566T5T75NT567TTT556T675T5T5666656TTT3333T63T67775356665555336";
constexpr std::string_view kFinishOf =
    "SGSGSSSSSSSSSSSCCCCCKSSSWSSSWWGSGSWKSKSWWWWWWWWWWWKRWWWSKRWSWWWSKSSKSSKRSR"
    "SKKSSSSSSCWWKWSKSSSWWWWSSSSSSSSSSSSSSSSWGSGCCKKSSWCCKGSCCCCSCSSSSRSSSSWWWR"
    "GGSSGCGCSSGSSSSKSKSWWWWWWWWSSWWWWWGGGKKSSGSGSGKSSSKKKSWWWWGKSSCSGGSGWRSRRG";
static_assert(kStyleOf.size() == 222 && kFinishOf.size() == 222);

template <size_t N> constexpr const char* Name(const std::array<Kind, N>& kinds, std::string_view table, size_t rim) {
    if (rim < table.size())
        for (const auto& k : kinds) if (k.code == table[rim]) return k.name;
    return "";
}
} // namespace gt2game::rim_styles
