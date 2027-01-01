#pragma once
// Which decade's gauges a car has (gt2view/period_gauges.h): the year from the disc's catalogue, or from the list of the GT4 and our own cars.
#include <algorithm>
#include <cstdint>
#include <string>
#include <string_view>
#include <unordered_map>
#include <utility>

#include "game/career/garage.h"
#include "gt2formats/car_info.h"
#include "gt2formats/gt_menu.h"
#include "gt2view/period_gauges.h"

namespace gt2game {

inline std::unordered_map<uint32_t, int> periodStyles, decadeStyles; // by car id, filled by the menus: the gauges, and those of the decade alone

inline bool OfVolkswagen(const std::string& name) {
    for (const char* make : {"Audi", "AUDI", "Volkswagen", "VOLKSWAGEN", "VW", "Seat", "SEAT", "Skoda", "SKODA"})
        if (name.starts_with(make)) return true;
    return false;
}

// The disc's cars without a year in their name: the 90s, as nearly all of the game's cars, but for these. 0 = the gauges of the game (BMW E46).
inline int YearOf(const std::string& id, int year) {
    if (year) return year;
    static const std::unordered_map<std::string, int> known{{"ld6cn", 1966}, {"t22gn", 1968}, {"brm1r", 1965}, {"ilstn", 1974}, {"ioeun", 1971}, {"buc1n", 1987}, {"bu41n", 1983},
        {"bu42n", 1984}, {"n23sr", 1982}, {"h2m2n", 1985}, {"gb0cn", 0}, {"gbc3n", 0}, {"gbc8n", 0}, {"gb28n", 0}};
    const auto found = known.find(id);
    return found == known.end() ? 1995 : found->second;
}

// The year at the end of a name ("... '95"); 0 = none.
inline int YearInName(const std::string& name) {
    const size_t at = name.rfind('\'');
    if (at == std::string::npos || at + 2 >= name.size() || name[at + 1] < '0' || name[at + 1] > '9' || name[at + 2] < '0' || name[at + 2] > '9') return 0;
    const int year = (name[at + 1] - '0') * 10 + name[at + 2] - '0';
    return year < 30 ? 2000 + year : 1900 + year;
}

// The cars whose own cluster is drawn (gt2view::period::OfModel): THE models that really had it (1 to 1), their racing cars left out. The first line that fits the
// car's name in small letters decides: every word of `with` (split at |) is in it, none of `without`; `$` = the end of the name. A new cluster needs its lines here and nothing else in the game.
struct ModelGauges { int style; const char *with, *without; };
inline constexpr ModelGauges kModelGauges[] = {
    {gt2view::period::kP106Y, "peugeot 106|s16", ""}, {gt2view::period::kP106W, "peugeot 106|rallye", ""}, {gt2view::period::kP106D, "peugeot 106", ""}, {gt2view::period::kP106W, "citroen saxo", ""}, // "rallye" before "rally"
    {gt2view::period::kCobra, "mustang|gt '9", "race"}, {gt2view::period::kLegacy, "legacy|gt '93", "race"}, // before " gt '", they are no racing cars
    {0, "race car", ""}, {0, "jgtc", ""}, {0, "d1gp", ""}, {0, "rally", ""}, {0, "touring car", ""}, {0, "matsukiyo", ""}, {0, "lm edition", ""}, {0, " lm$", ""}, {0, " gt$", ""}, {0, " gt '", ""}, {0, " gt1", ""}, {0, "s2000 r1", ""}, {0, " drag", ""}, {0, "pacecar", ""}, {0, "gt-one", ""}, {0, "r390", ""}, {0, "pennzoil", ""}, {0, "cusco", ""}, {0, "cup car", ""},
    {gt2view::period::kCivicR, "civic|type r", "(ep)|race"}, {gt2view::period::kCivicR, "civic|type-r", "race"},
    {gt2view::period::kCivicEg, "civic|(eg)", ""}, {gt2view::period::kCivicEg, "civic eg", ""}, {gt2view::period::kCivicEg, "civic|'93", ""}, {gt2view::period::kCivicEg, "civic|'91", "crx"}, {gt2view::period::kCivicEg, "del sol", "lm edition"},
    {gt2view::period::kCivic, "civic sedan", ""}, {gt2view::period::kCivic, "civic 3 door", ""}, {gt2view::period::kCivic, "civic ferio", ""}, {gt2view::period::kCivic, "civic 1.4i", ""},
    {gt2view::period::kEvo7, "lancer evolution vii", ""}, {gt2view::period::kEvo7, "lancer evolution ix", ""}, {gt2view::period::kEvoRed, "evolution vi|makinen", ""}, {gt2view::period::kEvo6, "lancer evolution vi", ""}, {gt2view::period::kEvo4, "lancer evolution v", ""}, {gt2view::period::kEvo4, "lancer evolution iv", ""}, {gt2view::period::kEvo4, "lancer evolutioniv", ""}, // the order matters: vi is in vii
    {gt2view::period::kSupra, "supra", "'88|'90|'91"}, {gt2view::period::kIbiza, "seat ibiza", ""},
    {gt2view::period::kGolf1, "golf i gti", ""}, {gt2view::period::kGolf5, "golf v gti", ""}, {gt2view::period::kP205, "peugeot 205", ""}, {gt2view::period::kC5, "(c5)", ""},
    {gt2view::period::kAe86D, "gt-apex (ae86)", "shuichi"}, {gt2view::period::kAe86, "ae86", ""}, {gt2view::period::kAe86, "corolla levin '8", ""}, {gt2view::period::kAe86, "corolla trueno '8", ""},
    {gt2view::period::kAlfa156, "alfa 156", ""}, {gt2view::period::kAlfa156, "alfa romeo 156", ""},
    {gt2view::period::kAlfa, "alfa romeo 147", ""}, {gt2view::period::kAlfa, "alfa romeo gt 3.2", ""},
    {gt2view::period::kLexus, "lexus is", ""}, {gt2view::period::kLexus, "toyota altezza", ""}, // the same car under both names
    {gt2view::period::kBenz, "190 e", ""}, {gt2view::period::kSlk, "slk", "slk 55|race"}, {gt2view::period::kClk, "clk", "race|gtr"}, {gt2view::period::kEKlSport, "e 55 amg '0", ""}, {gt2view::period::kPorsche, "ruf ", "3400"},
    {gt2view::period::kMini, "rover mini", ""},
    {gt2view::period::kR34, "r34", "25gt|er34|gran turismo"}, {gt2view::period::kR33, "r33|gt-r", ""}, {gt2view::period::kR32, "r32|skyline", ""}, // the saloons and the R33 GTS had others
    {gt2view::period::kS2000, "s2000", ""},
    {gt2view::period::kS14, "(s14)", ""}, {gt2view::period::kS14, "240sx k's", ""}, {gt2view::period::kS14, "240sx q's", ""}, {gt2view::period::kS14, "270r", ""}, // the 270R is an S14
    {gt2view::period::kS13, "silvia|'88", "s14|s15"}, {gt2view::period::kS13, "silvia|'91", ""}, {gt2view::period::kS13, "240sx fastback", ""}, {gt2view::period::kS13, "nissan 240sx '96", ""}, {gt2view::period::kS13, "180sx", ""}, {gt2view::period::kS13, "sileighty", ""},
    {gt2view::period::kZ33Sport, "nismo|(z33)", ""}, {gt2view::period::kZ33, "(z33)", ""}, {gt2view::period::kZ33, "350z", ""}, {gt2view::period::kZ31, "(z31)", ""}, {gt2view::period::kFc, "rx-7|(fc", ""}, {gt2view::period::kFc, "rx-7|gt-x", ""}, {gt2view::period::kFc, "rx-7|infini iii", ""}, {gt2view::period::kFc, "savanna rx-7", "'83|'78"}, {gt2view::period::kFd, "rx-7", "gt-turbo"},
    {gt2view::period::kMx5, "mx-5|(nb", ""}, {gt2view::period::kMx5, "mx-5|1.6", "'89|'90|'91|'92|'93"}, {gt2view::period::kMx5, "mx-5|1.8", "'93|'95"}, {gt2view::period::kMx5, "mazdaspeed mx-5", ""}, {gt2view::period::kMx5Na, "mx-5", ""},
    {gt2view::period::kNsx, "nsx", ""},
    {gt2view::period::kP206, "peugeot 206", ""}, {gt2view::period::kP306, "peugeot 306", ""}, {gt2view::period::kGalant, "galant", "gto|'70|'89"}, {gt2view::period::kGalant, "legnum", ""}, {gt2view::period::kLegacy, "legacy b4|'98", ""}, {gt2view::period::kLegacy, "legacy b4|blitzen", ""}, {gt2view::period::kLegacy, "legacy|gt-b '98", ""}, {gt2view::period::kFto, "fto", "taeivon|super touring"}, {gt2view::period::kRx8, "rx-8", ""},
    {gt2view::period::kCamaro, "camaro", "'69|'67|'70|'88"}, {gt2view::period::kCobra, "mustang", "'6|'7|'04|'05"}, {gt2view::period::kViper, "viper", "gts-r|gtsr|taisan"}, {gt2view::period::kClio2, "clio sport", "trophy"}, {gt2view::period::kClio2, "clio renault sport", "trophy"}, {gt2view::period::kTt, "audi tt", "abt|tt-r"}, {gt2view::period::kEscort, "escort rs", ""}, {gt2view::period::kSierra, "sierra", ""},
    {gt2view::period::kGolf2, "golf ii ", ""}, {gt2view::period::kGolf2, "golf mk2", ""}, {gt2view::period::kAudi, "audi 80", ""}, {gt2view::period::kAudi, "audi 90", ""}, {gt2view::period::kAudiWhite, "audi s2", ""}, {gt2view::period::kAudiWhite, "audi rs2", ""},
    {gt2view::period::kDc5, "integra|(dc5)", ""}, {gt2view::period::kDc5, "integra type-r '01", ""}, {gt2view::period::kDc2, "integra|type r", "delta"}, {gt2view::period::kDc2, "integra|type-r", "delta"}, {gt2view::period::kDc2White, "integra", "delta|integrale|jaguar"}, {gt2view::period::kPre4, "prelude|'91", ""}, {gt2view::period::kPre4, "prelude|'93", ""}, {gt2view::period::kPre4, "prelude|'94", ""}, {gt2view::period::kPre4, "honda prelude$", ""}, {gt2view::period::kPre5, "prelude", ""},
    {gt2view::period::kA70, "supra|'88", ""}, {gt2view::period::kA70, "supra|'90", ""}, {gt2view::period::kA70, "supra|'91", ""}, {gt2view::period::kJzxSport, "chaser|sports x30", ""}, {gt2view::period::kJzx, "chaser", ""},
    {gt2view::period::kT23, "celica|'99", ""}, {gt2view::period::kT23, "celica|(zzt231)", ""}, {gt2view::period::kT20, "celica|(st20", ""}, {gt2view::period::kT20, "celica '96", ""}, {gt2view::period::kT20, "celica '97", ""}, {gt2view::period::kT20, "celica gt-four '95", ""}, {gt2view::period::kT18White, "celica gt-r '91", ""}, {gt2view::period::kT18White, "celica|(st183", ""}, {gt2view::period::kT18, "celica gt-four rc", ""}, {gt2view::period::kT18, "celica gt-four '91", ""},
    {gt2view::period::kMr2Turbo, "mr2 gt-s", ""}, {gt2view::period::kMr2, "mr2 g-limited", ""}, {gt2view::period::kClio, "clio 16v", ""}, {gt2view::period::kZ32, "300zx", "z31|gts"}, {gt2view::period::kZ32, "fairlady z|'94", ""},
    {gt2view::period::kE39, "bmw m5 e39", ""}, {gt2view::period::kE30M, "bmw m3 e30", ""}, {gt2view::period::kE38, "bmw 528i", ""}, {gt2view::period::kE38, "bmw 530d", ""}, {gt2view::period::kE38, "bmw 540i", ""}, {gt2view::period::kE38, "bmw 750i", ""}, {gt2view::period::kE38, "bmw 740i", ""},
    {gt2view::period::kE36, "bmw|compact", ""}, {gt2view::period::kE36, "bmw|e36", ""}, {gt2view::period::kE46, "bmw 31", ""}, {gt2view::period::kE46, "bmw 32", ""}, {gt2view::period::kE46, "bmw 33", "'05"}, {gt2view::period::kE46, "bmw m3 ", "e30"},
    {gt2view::period::kGolf4R, "golf iv r32", ""}, {gt2view::period::kGolf4, "golf iv ", ""}, {gt2view::period::kGolf4, "golf 2.3 v5", ""}, {gt2view::period::kGolf4, "golf v6", ""}, {gt2view::period::kGolf4, "golf gti", ""}, // those of the disc without a number are the fourth, too
    {gt2view::period::kImpreza2, "impreza|type-ii)", ""}, {gt2view::period::kImpreza, "impreza|type-i)", ""}, {gt2view::period::kImpreza, "impreza wrx$", ""},
    {gt2view::period::kGc8Sti, "impreza|sti", ""}, {gt2view::period::kGc8, "impreza|wrx", ""},
};

// Every other car of these makes: the cluster of its make from about the same years; the style of its decade only where the years are far apart or no cluster
// of the make is drawn. The first line that fits the name and the year decides. Once a model gets its own drawing, it goes to the list above.
struct MakeGauges { int style, from, to; const char *with, *without; };
inline constexpr MakeGauges kMakeGauges[] = {
    {gt2view::period::kC4Digital, 1984, 1989, "corvette", "race"}, {gt2view::period::kC4, 1990, 1991, "corvette", "race"}, {gt2view::period::kC4White, 1992, 1996, "corvette", "race"},
    {gt2view::period::kGtoTurbo, 1994, 2001, "3000gt|vr-4", "trd|lm"}, {gt2view::period::kGtoTurbo, 1994, 2001, "3000gt|turbo", "trd|lm"}, {gt2view::period::kGtoTurbo, 1994, 2001, "3000gt| mr", "trd|lm"}, {gt2view::period::kGto, 1990, 2001, "3000gt", "trd|lm"}, // its own, here for the years
    {gt2view::period::kP306, 1990, 2006, "peugeot 406", ""}, {gt2view::period::kLegacy, 1990, 2002, "legacy", ""}, {gt2view::period::kClio2, 1999, 2006, "renault", "f1|race|trophy"}, {gt2view::period::kGolf2, 1983, 1994, "volkswagen", "beetle"},
    {gt2view::period::kAudiWhite, 1990, 2001, "audi s4", "race|lm"}, {gt2view::period::kTt, 1990, 2003, "audi a3", "race|lm"}, {gt2view::period::kTt, 1990, 2003, "audi s3", "race|lm"}, {gt2view::period::kTt, 1998, 2006, "audi rs", "race|lm"}, {gt2view::period::kAudi, 1984, 2001, "audi", "race|lm|tt"},
    {gt2view::period::kEscort, 1988, 1999, "ford|escort", "rally|race"}, {gt2view::period::kEscort, 1988, 1999, "ford|mondeo", "rally|race"}, {gt2view::period::kEscort, 1988, 1999, "ford|puma", "rally|race"}, {gt2view::period::kEscort, 1988, 1999, "ford|ford ka", "rally|race"}, {gt2view::period::kEscort, 1988, 1999, "ford|focus", "rally|race"}, {gt2view::period::kEscort, 1988, 1999, "ford|cougar", "rally|race"},
    {gt2view::period::kCobra, 1990, 2003, "taurus", ""}, {gt2view::period::kViper, 1992, 2003, "dodge", "race|gts-r|oreca"},
    {gt2view::period::kAlfa156, 1990, 2000, "alfa", ""}, {gt2view::period::kAlfa, 2001, 2010, "alfa", ""},
    {gt2view::period::kEvo4, 1990, 1998, "mitsubishi", "pontiac|taeivon"}, {gt2view::period::kEvo4, 1990, 1998, "lancer", "pontiac|taeivon"}, {gt2view::period::kEvo4, 1990, 1998, "galant", "pontiac|taeivon"}, {gt2view::period::kEvo4, 1990, 1998, "fto", "pontiac|taeivon"}, {gt2view::period::kEvo4, 1990, 1998, "3000gt", "pontiac|taeivon"}, {gt2view::period::kEvo4, 1990, 1998, "mirage", "pontiac|taeivon"}, {gt2view::period::kEvo6, 1999, 2000, "mitsubishi", "pontiac|taeivon"}, {gt2view::period::kEvo6, 1999, 2000, "lancer", "pontiac|taeivon"}, {gt2view::period::kEvo6, 1999, 2000, "galant", "pontiac|taeivon"}, {gt2view::period::kEvo6, 1999, 2000, "fto", "pontiac|taeivon"}, {gt2view::period::kEvo6, 1999, 2000, "3000gt", "pontiac|taeivon"}, {gt2view::period::kEvo6, 1999, 2000, "mirage", "pontiac|taeivon"}, {gt2view::period::kEvo7, 2001, 2006, "mitsubishi", "pontiac|taeivon"}, {gt2view::period::kEvo7, 2001, 2006, "lancer", "pontiac|taeivon"}, {gt2view::period::kEvo7, 2001, 2006, "galant", "pontiac|taeivon"}, {gt2view::period::kEvo7, 2001, 2006, "fto", "pontiac|taeivon"}, {gt2view::period::kEvo7, 2001, 2006, "3000gt", "pontiac|taeivon"}, {gt2view::period::kEvo7, 2001, 2006, "mirage", "pontiac|taeivon"},
    {gt2view::period::kP205, 1980, 1989, "peugeot", ""}, {gt2view::period::kGolf1P, 1974, 1992, "volkswagen", ""}, {gt2view::period::kC5, 1990, 2006, "corvette", ""}, {gt2view::period::kC5, 1990, 2006, "camaro", ""}, {gt2view::period::kC5, 1990, 2006, "chevrolet", ""},
    {gt2view::period::kP106W, 1990, 2006, "peugeot", ""}, {gt2view::period::kP106W, 1990, 2006, "citroen", ""}, {gt2view::period::kAe86, 1980, 1989, "toyota", ""},
    {gt2view::period::kIbiza, 1995, 2008, "seat ", "seater"}, {gt2view::period::kClio, 1988, 2001, "renault", "f1|race"}, {gt2view::period::kT18, 1988, 1989, "celica", ""},
    {gt2view::period::kSupra, 1990, 1997, "toyota", "ae86"}, {gt2view::period::kSupra, 1990, 1997, "celica", ""}, {gt2view::period::kSupra, 1990, 1997, "supra", ""}, {gt2view::period::kSupra, 1990, 1997, "chaser", ""}, {gt2view::period::kSupra, 1990, 1997, "tom's", ""},
    {gt2view::period::kLexus, 1989, 2010, "lexus", ""}, {gt2view::period::kLexus, 1990, 2006, "toyota", "ae86"}, {gt2view::period::kLexus, 1990, 2006, "celica", ""}, {gt2view::period::kLexus, 1990, 2006, "supra", ""},
    {gt2view::period::kLexus, 1990, 2006, "chaser", ""}, {gt2view::period::kLexus, 1990, 2006, "mr-s", ""}, {gt2view::period::kLexus, 1990, 2006, "tom's", ""},
    {gt2view::period::kBenz, 1980, 1995, "mercedes-benz 190", "motor"}, {gt2view::period::kBenz, 1980, 1999, "mercedes|(r129)", "motor"}, {gt2view::period::kEKlSport, 2000, 2010, "mercedes|5 amg", ""}, {gt2view::period::kEKl, 2000, 2010, "mercedes", ""}, {gt2view::period::kClk, 1993, 1999, "mercedes", ""}, {gt2view::period::kBenz, 1980, 1992, "mercedes", "motor"}, {gt2view::period::kBenzOld, 1970, 1979, "mercedes", ""},
    {gt2view::period::kPorsche, 1964, 2010, "ruf ", ""}, {gt2view::period::kPorsche, 1964, 2010, "porsche", ""},
    {gt2view::period::kE30, 1980, 1990, "bmw", ""}, {gt2view::period::kE36, 1991, 1997, "bmw", ""}, {gt2view::period::kE46, 1998, 2006, "bmw", ""},
    {gt2view::period::kGolf4, 1998, 2006, "volkswagen", ""}, {gt2view::period::kGolf4, 1995, 2006, "volkswagen|new beetle", ""}, {gt2view::period::kGolf4, 1995, 2006, "volkswagen|lupo", ""},
    {gt2view::period::kMini, 1959, 2006, "mini ", "pajero"},
    {gt2view::period::kR34, 1998, 2006, "r34", ""}, {gt2view::period::kR33, 1993, 1998, "r33", ""}, {gt2view::period::kR32, 1989, 1994, "r32", ""}, // the other versions of the same bodies
    {gt2view::period::kZ31, 1980, 1987, "nissan", ""}, {gt2view::period::kZ31, 1980, 1987, "skyline", ""},
    {gt2view::period::kS13, 1987, 1998, "silvia", "s15"}, {gt2view::period::kS13, 1987, 1998, "240sx", ""},
    {gt2view::period::kR34, 1998, 2006, "silvia", ""}, {gt2view::period::kR34, 1998, 2006, "skyline", ""}, {gt2view::period::kZ33, 1998, 2006, "fairlady", ""}, {gt2view::period::kZ33, 1998, 2006, "350z", ""}, {gt2view::period::kR34, 1998, 2006, "nissan gt-r", ""},
    {gt2view::period::kS13, 1987, 1992, "nissan", ""}, {gt2view::period::kR33, 1993, 2006, "nissan", ""}, {gt2view::period::kR33, 1993, 2006, "nismo", ""}, {gt2view::period::kR33, 1993, 2006, "skyline", ""},
    {gt2view::period::kR33, 1993, 2006, "stagea", ""}, {gt2view::period::kS13, 1987, 1992, "300zx", ""}, {gt2view::period::kR33, 1993, 2006, "300zx", ""},
    {gt2view::period::kS2000, 1999, 2008, "integra", "jaguar"}, {gt2view::period::kS2000, 1999, 2008, "type r", "jaguar"}, {gt2view::period::kS2000, 1999, 2008, "type-r", "jaguar"}, {gt2view::period::kS2000, 1999, 2008, "rsx", ""}, {gt2view::period::kS2000, 1999, 2008, "hsc", ""},
    {gt2view::period::kCivicR, 1993, 1998, "integra|type r", ""}, {gt2view::period::kCivicR, 1993, 1998, "integra|type-r", ""}, {gt2view::period::kS2000, 1999, 2008, "honda", ""},
    {gt2view::period::kCivicEg, 1988, 1995, "honda", ""}, {gt2view::period::kCivicEg, 1988, 1995, "acura", ""}, {gt2view::period::kCivic, 1995, 1998, "honda", ""}, {gt2view::period::kCivic, 1995, 1998, "acura", ""}, {gt2view::period::kCivic, 1995, 1998, "mugen", ""}, {gt2view::period::kCivic, 1995, 1998, "spoon", ""},
    {gt2view::period::kNsx, 1987, 2006, "honda", ""}, {gt2view::period::kNsx, 1987, 2006, "acura", ""}, {gt2view::period::kNsx, 1987, 2006, "mugen", ""}, {gt2view::period::kNsx, 1987, 2006, "spoon", ""},
    {gt2view::period::kFc, 1982, 1988, "mazda|rx-7", ""}, {gt2view::period::kFd, 1989, 2006, "mazda|rx-", ""}, {gt2view::period::kFd, 1989, 2006, "cosmo", ""},
    {gt2view::period::kMx5Na, 1987, 1997, "mazda", ""}, {gt2view::period::kMx5, 1998, 2006, "mazda", ""}, {gt2view::period::kMx5Na, 1987, 1997, "autozam", ""}, {gt2view::period::kMx5Na, 1987, 1997, "eunos", ""},
    {gt2view::period::kGc8, 1989, 1999, "subaru", ""}, {gt2view::period::kImpreza, 2000, 2002, "subaru", ""}, {gt2view::period::kImpreza2, 2003, 2008, "subaru", ""},
    {gt2view::period::kGc8, 1989, 1999, "impreza", ""}, {gt2view::period::kGc8, 1989, 1999, "legacy", ""},
};

inline int ModelStyleOf(std::string name, int year = 0) { // with a year: its make's, when the model has none of its own
    for (char& c : name) if (c >= 'A' && c <= 'Z') c += 'a' - 'A';
    name += '$';
    const auto count = [&](std::string_view words, int& all) { // how many of them are in the name
        int found = 0; all = 0;
        while (!words.empty()) {
            const size_t end = std::min(words.find('|'), words.size());
            all++, found += name.find(words.substr(0, end)) != std::string::npos;
            words.remove_prefix(std::min(end + 1, words.size()));
        }
        return found;
    };
    for (const ModelGauges& m : kModelGauges) { int with = 0, without = 0; if (count(m.with, with) == with && !count(m.without, without)) return m.style; } // a racing car: 0
    for (const MakeGauges& m : kMakeGauges) { int with = 0, without = 0; if (year >= m.from && year <= m.to && count(m.with, with) == with && !count(m.without, without)) return m.style; }
    return 0;
}

inline void LearnPeriods(const gt2::career::CareerData& data, const gt2::MenuPages& pages) {
    if (!periodStyles.empty()) return;
    for (uint32_t i = 0; i < gt2::CarCatalogueCount(data.tables); i++) {
        const auto row = gt2::CarCatalogueAt(data.tables, i);
        const int at = data.cars.IndexOf(row.spec.carId);
        if (at < 0) continue;
        const std::string name = data.cars.BaseAt(size_t(at)).name;
        const int listed = gt2view::period::Year(row.year), year = YearOf(gt2::UnpackCarId(row.spec.carId), listed ? listed : YearInName(name)), model = ModelStyleOf(name, year);
        const int decade = decadeStyles[row.spec.carId] = gt2view::period::StyleOf(year, OfVolkswagen(name));
        periodStyles[row.spec.carId] = model ? model : decade;
    }
    for (const auto& s : pages.ShowroomCars()) {
        const int model = ModelStyleOf(s.make + " " + s.name, s.year);
        const int decade = decadeStyles[s.id] = gt2view::period::StyleOf(s.year, OfVolkswagen(s.name) || OfVolkswagen(s.make));
        periodStyles[s.id] = model ? model : decade;
    }
}

inline int StyleIn(const std::unordered_map<uint32_t, int>& styles, const std::string& id) { // a racing modification has the gauges of its road car
    if (id.size() != 5) return 0;
    auto found = styles.find(gt2::PackCarId(id));
    if (found == styles.end()) found = styles.find(gt2::PackCarId(id.substr(0, 4) + "n"));
    return found == styles.end() ? 0 : found->second;
}
inline int PeriodStyleOf(const std::string& id) { return StyleIn(periodStyles, id); }
inline int DecadeStyleOf(const std::string& id) { return StyleIn(decadeStyles, id); }

// Which gauges a car can choose from in the pause menu: its own or its make's, those of its decade, those of 2000. Equal ones stand there once.
// Some models were sold with two clusters: the other one. The numbers are in the settings' file.
enum GaugeKind { kGaugesOwn, kGaugesDecade, kGaugesModern, kGaugesOther, kGaugesThird, kGaugesFourth, kGaugesFifth, kGaugesSixth, kGaugeKinds };
inline int OtherStyle(int style, int which = 0) { // the second .. the sixth set
    using namespace gt2view::period;
    static constexpr int kPairs[][6] = {{kP106Y, kP106W}, {kP106W, kP106Y}, {kP106D, kP106W}, {kAe86D, kAe86}, {kAe86, kAe86D}, {kEvo4, kEvoWide}, {kEvo6, kEvoWide}, {kEvoRed, kEvoWide}, {kSupra, kSupraRace, kSupraWhite}, {kGolf1, kGolf1W, kGolf1G, kGolf1P}, {kGolf1P, kGolf1, kGolf1W, kGolf1G}, {kP205, kP205R}, {kFd, kFdRed}, {kE39, kE39Day, kE34M, kE34, kE28M, kE28}, {kE30M, kE30Night, kE30, kE30Yellow, kE30Blue, kE28M}, {kE30, kE30Night, kE30Yellow, kE30Blue, kE30M, kE28}, {kE38, kE38Day, kE38Amber, kE34, kE28, kE28Diesel}, {kZ33, kZ33Sport, kZ33Blue, kZ33Net, kZ33White, kZ33Cyan}, {kZ33Sport, kZ33, kZ33Blue, kZ33Net, kZ33White, kZ33Cyan},
        {kBenz, kBenzWhite, kBenzLime, kBenzNight, kBenzWood, kBenzOld}, {kBenzOld, kBenzWood, kBenz, kBenzNight}, {kSlk, kSlkBlack, kSlkRed}, {kClk, kClkBlue, kClkWhite}, {kEKl, kEKlBlack, kEKlSport}, {kEKlSport, kEKl, kEKlBlack},
        {kT18, kT18White}, {kT18White, kT18}, {kT20, kT20Red, kT20Night, kT20Blue}, {kT23, kT23Amber, kT23Blue, kT23Thin, kT23Red}, {kZ32, kZ32Cream}, {kMr2, kMr2Turbo, kMr2Chrome}, {kMr2Turbo, kMr2, kMr2Chrome},
        {kA70, kA70Sport, kA70Night}, {kJzx, kJzxRed, kJzxWhite, kJzxSport}, {kJzxSport, kJzx, kJzxRed, kJzxWhite}, {kDc2, kDc2Silver, kDc2White, kDc2Red}, {kDc2White, kDc2Red, kDc2, kDc2Silver}, {kDc5, kDc5Red},
        {kPre4, kPre3, kPre3Night, kPre5, kPre5Blue, kPre5Sky}, {kPre5, kPre5Blue, kPre5Sky, kPre4, kPre3, kPre3Night},
        {kGto, kGtoNight, kGtoWhite, kGtoTurbo}, {kGtoTurbo, kGtoWhite, kGto, kGtoNight}, {kC4Digital, kC4, kC4White, kC4Red, kC4Amber}, {kC4, kC4Digital, kC4White, kC4Red, kC4Amber}, {kC4White, kC4Red, kC4Amber, kC4, kC4Digital}, {kEscort, kEscortNight, kSierra}, {kAudi, kAudiWhite, kTt}, {kAudiWhite, kAudi, kTt}, {kTt, kAudi, kAudiWhite}, {kP206, kP306}, {kP306, kP206}, {kClio2, kClio}, {kClio, kClio2}, {kGolf2, kGolf1, kGolf1W, kGolf1G, kGolf1P}, {kViper, kCobra, kCamaro}, {kCobra, kCamaro, kViper}, {kCamaro, kCobra, kViper}, {kGalant, kEvo6, kFto}, {kFto, kGalant, kEvo4}};
    for (const auto& p : kPairs) if (p[0] == style) return p[1 + which] ? p[1 + which] : style;
    return style;
}
inline int GaugeStyleOf(const std::string& id, int kind) { return kind >= kGaugesOther ? OtherStyle(PeriodStyleOf(id), kind - kGaugesOther) : kind == kGaugesModern ? 0 : kind == kGaugesDecade ? DecadeStyleOf(id) : PeriodStyleOf(id); }
inline bool HasGaugeKind(const std::string& id, int kind) {
    for (int k = 0; k < kind; k++) if (GaugeStyleOf(id, k) == GaugeStyleOf(id, kind)) return false;
    return true;
}

} // namespace gt2game
