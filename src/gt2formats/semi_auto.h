#pragma once
// Ours: what the driver of a car changes gear with. A car without a clutch pedal has a computer, or a box, that refuses a downshift the
// engine could not take, so it never ends in a money shift (tools/gt2game/gear_guard.h). The pages say "AUTOMATIC", and the shown name too.
// A NEW CAR that is an automatic or a paddle-shifted one: a line here. Not listed: a manual, if it is a road car (GearboxOf).
#include "gt2formats/car_info.h"
#include <string>
#include <unordered_map>

namespace gt2 {
enum class Gearbox { kUnknown, kManual, kSemi, kAutomatic };

inline Gearbox ListedGearbox(uint32_t carId) { // kUnknown: not in the lists
    static const std::unordered_map<uint32_t, Gearbox> cars = [] {
        std::unordered_map<uint32_t, Gearbox> out;
        // automated manuals; racing and rally cars with paddles; the clutchless Chaparrals
        for (const char* id : {"z0798", "z0812", "z0865", "z1047", "z0121", "z0454", "z0455", "z0056", "z0944", "z0953", "z1046", "s2irr", "z1068", "z1069"})
            out[PackCarId(id)] = Gearbox::kSemi;
        // automatics and CVTs: sold with nothing else, or this version of it is the automatic (its number of gears says so)
        for (const char* id : {
                 "z0079", "z0085", "z0089", "z0090", "z0125", "z0126", "z0132", "z0155", "z0157", "z0171", "z0198", "z0200", "z0209", "z0285", "z0306",
                 "z0319", "z0337", "z0339", "z0380", "z0424", "z0438", "z0439", "z0457", "z0458", "z0461", "z0464", "z0466", "z0469", "z0504", "z0527",
                 "z0544", "z0560", "z0561", "z0564", "z0574", "z0585", "z0590", "z0595", "z0599", "z0602", "z0603", "z0619", "z0662", "z0678", "z0715",
                 "z0752", "z0754", "z0815", "z0833", "z0834", "z0840", "z0860", "z0925", "z0926", "z0955", "z0956", "z1000", "z1031", "z1032", "z1033",
                 "z1037", "z1038", "z1071", "zbq7n", "ztc2n",
                 // the disc's
                 "acoen", "acosn", "bj15n", "bjk8n", "bjkrn", "bjxjn", "cc82n", "dcien", "gb74n", "gm32n", "gmc4n", "gme5n", "h28wn", "h2awn", "h2lon",
                 "h2mwn", "h2prn", "h2ztn", "hacwn", "n284n", "n2cun", "n2s4n", "s2pmn", "s2psn", "ssv4n", "ssvxn", "t292n", "t2a1n", "t2a3n", "t2lgn",
                 "t2lsn", "t2o3n", "t2prn", "t2s3n", "tchsn", "tm2sn", "uftan", "ulgxn", "uvw8n", "x2wfn"}) out[PackCarId(id)] = Gearbox::kAutomatic;
        return out;
    }();
    const auto at = cars.find(carId);
    return at == cars.end() ? Gearbox::kUnknown : at->second;
}

// The racing modification of a listed car of the disc ends in r: the same box, as far as its computer goes.
inline bool SemiAutomatic(uint32_t carId) {
    if (ListedGearbox(carId) != Gearbox::kUnknown) return true;
    std::string id = UnpackCarId(carId);
    if (id[0] == 'z' || id[4] != 'r') return false;
    id[4] = 'n';
    return ListedGearbox(PackCarId(id)) != Gearbox::kUnknown;
}

// Who changes the gears in a race, which the car alone decides: a listed automatic does it by itself, every other car leaves it to its driver.
// A gearbox of the shop (`fitted`) throws the automatic out. Fewer than 3 gears shift by themselves in every car, as on the disc.
inline bool ShiftsByHand(uint32_t carId, int gears, bool fitted) { return gears >= 3 && (fitted || ListedGearbox(carId) != Gearbox::kAutomatic); }

// For the pages. Racing cars, concept cars and a few whose box is not known say only how many gears they have.
inline Gearbox GearboxOf(uint32_t carId, const std::string& name) {
    if (const Gearbox g = ListedGearbox(carId); g != Gearbox::kUnknown) return g;
    const std::string id = UnpackCarId(carId);
    if (id[0] != 'z' && id[4] == 'r') return Gearbox::kUnknown;
    for (const char* other : {"dcchn", "dcptn", "dcphn", "um67n", "z0154", "z0219", "z0230", "z0283", "z0294", "z0295", "z0314", "z0326", "z0343", "z0346",
                              "z0406", "z0441", "z0448", "z0472", "z0495", "z0505", "z0550", "z0554", "z0566", "z0620", "z0677", "z0714", "z0749", "z0767", "z0818",
                              "z0895", "z0951", "z0978", "z0979", "z1030", "z1057", "z1074", "z1075", "z1076", "frf1n", "t2cdn", "uf90n", "ulpsn"})
        if (id == other) return Gearbox::kUnknown;
    for (const char* word : {"Race Car", "Rally", "Touring Car", "oncept", "JGTC", "D1GP", "Trial", "Cup Car", "LM", "GTR ", "GT-ONE", "GT1", "Le Mans", "GTR-", "GTS-R Team", "C5R", "Formula"})
        if (name.find(word) != std::string::npos) return Gearbox::kUnknown;
    return Gearbox::kManual;
}

// "Automatic" goes before the year, and before what stands in brackets: "Lexus GS300 Automatic '91".
inline std::string WithGearbox(uint32_t carId, const std::string& name, bool brief = false) {
    if (ListedGearbox(carId) != Gearbox::kAutomatic || name.empty() || name.find(" Automatic") != std::string::npos) return name;
    size_t at = name.find_last_not_of(' ') + 1;
    const std::string tail = name.substr(at);
    std::string head = name.substr(0, at), year;
    if (at > 4 && head[at - 3] == '\'') year = head.substr(at - 3), head.resize(head.find_last_not_of(' ', at - 4) + 1);
    std::string brackets;
    if (head.ends_with(')')) if (const size_t open = head.rfind('('); open != std::string::npos && open > 1) brackets = head.substr(open), head.resize(head.find_last_not_of(' ', open - 1) + 1);
    return head + (brief ? " AT" : " Automatic") + (brackets.empty() ? "" : " " + brackets) + (year.empty() ? "" : " " + year) + tail;
}

// The disc's lists and rules go by the name without it.
inline std::string PlainCarName(std::string name) {
    if (const size_t at = name.find(" Automatic"); at != std::string::npos) name.erase(at, 10);
    return name;
}

// The disc menu's own texts.
inline std::u16string WithGearbox(uint32_t carId, std::u16string name, bool brief = false) {
    std::string plain;
    for (const char16_t c : name) plain += c < 127 ? char(c) : '?';
    const std::string shown = WithGearbox(carId, plain);
    if (shown != plain) name.insert(shown.find(" Automatic"), brief ? u" AT" : u" Automatic");
    return name;
}

// A name too long for its place says AT; the lists cut it only after that.
inline bool BriefGearbox(std::string& name) {
    const size_t at = name.find(" Automatic");
    if (at == std::string::npos) return false;
    name.replace(at, 10, " AT");
    return true;
}
} // namespace gt2
