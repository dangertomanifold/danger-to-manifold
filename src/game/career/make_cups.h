#pragma once
// Ours: the makes' own cups (3 Series Cup, Golf Cup, Type-R Meeting...) name their cars one by one, and the disc cannot
// know the cars added since. A cup is read from its list: what every car on it has in common is what the cup asks for.
#include <algorithm>
#include <cctype>
#include <map>
#include <regex>
#include <string>
#include <vector>

namespace gt2::career {

// The families a car belongs to, from its name; empty for a car no cup is held for.
inline std::vector<std::string> CupFamilies(std::string name) {
    for (char& c : name) c = char(std::tolower(uint8_t(c)));
    struct Family { const char* tag; std::regex pattern; };
#define GT2_FAMILY(tag, text) Family{tag, std::regex(text, std::regex::optimize)}
    static const Family kFamilies[] = {
        GT2_FAMILY("storia", "storia"), GT2_FAMILY("mira", "\\bmira\\b|aihatsu mira"), GT2_FAMILY("midget", "aihatsu midget"),
        GT2_FAMILY("nsx", "\\bnsx|\\bsx type r"), GT2_FAMILY("s2000", "s2000"), GT2_FAMILY("civic", "civic(?! crx)"), GT2_FAMILY("beat", "\\bbeat\\b"),
        GT2_FAMILY("type-r", "(civic|integra|ntegra|accord|nsx|\\bsx).*type[- ]?r\\b"),
        GT2_FAMILY("az-1", "az-1"), GT2_FAMILY("rx-7", "rx-7"), GT2_FAMILY("roadster", "mx-5|miata|azda roadster|unos roadster"), GT2_FAMILY("demio", "demio"),
        GT2_FAMILY("mirage", "mirage"), GT2_FAMILY("evolution", "lancer evo"),
        GT2_FAMILY("silvia", "silvia|180sx|240sx|200sx|sileighty"), GT2_FAMILY("pulsar", "pulsar"), GT2_FAMILY("r34", "r34"),
        GT2_FAMILY("march", "issan (march|micra)"), GT2_FAMILY("gt-r", "(skyline|nismo|r32|r33|r34|issan).*gt-r|gt-r (autech|lm road)|nismo 400r"),
        GT2_FAMILY("impreza", "impreza|mpreza"), GT2_FAMILY("alcyone", "alcyone|\\bsvx\\b"), GT2_FAMILY("alto works", "alto works"), GT2_FAMILY("cappuccino", "cappuccino|capcino"),
        GT2_FAMILY("zz", "ommy ?kaira zz"), GT2_FAMILY("vitz", "vitz"), GT2_FAMILY("mr-s", "mr-s\\b"), GT2_FAMILY("altezza", "altezza|lexus is ?([23]00)?\\b"),
        GT2_FAMILY("starlet", "starlet"), GT2_FAMILY("celica", "celica"), GT2_FAMILY("db7", "db7"), GT2_FAMILY("tt", "udi (abt audi )?tt\\b"),
        GT2_FAMILY("3 series", "mw (3\\d\\d|m3\\b)"), GT2_FAMILY("elise", "otus.* elise"), GT2_FAMILY("elan", "otus elan"), GT2_FAMILY("slk", "\\bslk"),
        GT2_FAMILY("mgf", "\\bmgf"), GT2_FAMILY("mini", "over mini|^ *mini (cooper|one)"), GT2_FAMILY("tigra", "tigra"), GT2_FAMILY("tuscan", "tuscan"),
        GT2_FAMILY("beetle", "beetle"), GT2_FAMILY("golf", "\\bgolf\\b"), GT2_FAMILY("corvette", "corvette|^ *orvette"), GT2_FAMILY("neon", "\\bneon\\b"),
        GT2_FAMILY("viper", "viper"), GT2_FAMILY("ka", "ord ka\\b"), GT2_FAMILY("focus", "focus"), GT2_FAMILY("155 & 156", "\\b(alfa|lfa|alfa romeo) 15[56]\\b"),
        GT2_FAMILY("saxo", "saxo"), GT2_FAMILY("500", "iat 500"), GT2_FAMILY("delta", "delta"), GT2_FAMILY("106", "peugeot 106"), GT2_FAMILY("clio sport", "clio.*sport"),
    };
#undef GT2_FAMILY
    std::vector<std::string> out;
    for (const Family& f : kFamilies)
        if (std::regex_search(name, f.pattern)) out.push_back(f.tag);
    return out;
}

// What the cars of a list have in common; empty for a list that is not one of a make's cups. Nearly all of them is enough:
// a few names on the disc do not say what the car is (an "Acura NSX '93" among the Type Rs, a "Tommy kaira R" among the GT-Rs).
inline std::vector<std::string> CupTheme(const std::vector<std::string>& names) {
    std::map<std::string, size_t> count;
    for (const std::string& name : names)
        for (const std::string& family : CupFamilies(name)) count[family]++;
    std::vector<std::string> theme;
    for (const auto& [family, cars] : count)
        if (cars * 10 > names.size() * 7) theme.push_back(family);
    return theme;
}

inline bool CupRacer(const std::string& name) {
    static const std::regex kRacer("race car|rally|touring car|jgtc|d1gp|cup car|lm edition|concept|prototype", std::regex::icase | std::regex::optimize);
    return std::regex_search(name, kRacer);
}

inline bool CupTakes(const std::vector<std::string>& theme, const std::vector<std::string>& families) {
    return !theme.empty() && std::all_of(theme.begin(), theme.end(), [&](const std::string& t) { return std::find(families.begin(), families.end(), t) != families.end(); });
}

} // namespace gt2::career
