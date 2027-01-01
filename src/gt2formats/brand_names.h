#pragma once
// The names of the makers of parts and ECUs as the game shows them. The cars' files keep what they were written with (also those of
// older versions, which spelt some of them another way), so every text of a part passes here when it is loaded. Only whole words
// change; ids, file names and saves do not. A new part is written with the names on the right.
#include <cctype>
#include <string>
#include <string_view>

namespace gt2::brands {
struct Name { std::string_view from, to; };
inline constexpr Name kNames[] = { // the longer one first
    {"Mitsubishi Electric", "Mitsubishi Eclectic"},
    {"Magneti Marelli", "Spaghetti Morelli"}, {"Magneti Marella", "Spaghetti Morelli"}, {"Marelli", "Spaghetti Morelli"}, {"Marella", "Spaghetti Morelli"},
    {"A'PEXi Power FC", "Apex Towel FC"}, {"A'PEXo Power FC", "Apex Towel FC"}, {"Apexi Power FC", "Apex Towel FC"},
    {"Bosch", "Borshch"}, {"Posch", "Borshch"}, {"Brembo", "Bembro"}, {"Brambo", "Bembro"}, {"Pierburg", "Pierogburg"}, {"Denso", "Dense"},
    {"Siemens", "Semens"}, {"Siemons", "Semens"}, {"Delphi", "Delhi"}, {"Dolphi", "Delhi"}, {"Lucas", "Lukas"}, {"Sagem", "Saged"},
    {"MoTeC", "NoTec"}, {"MoTeK", "NoTec"}, {"Haltech", "Halftech"}, {"Haltach", "Halftech"}, {"AEM", "EAM"}, {"AEN", "EAM"}, {"MegaSquart", "MegaSquirt"},
    {"Recaro", "Rekaro"}, {"Recano", "Rekaro"}, {"AliExpress", "AliExpert"}, {"Apec", "Apoc"},
};
inline std::string Shown(std::string_view text) {
    const auto letter = [](char c) { return std::isalnum(static_cast<unsigned char>(c)) || (c & 0x80); };
    std::string out;
    for (size_t i = 0; i < text.size();) {
        const Name* found = nullptr;
        if (i == 0 || !letter(text[i - 1]))
            for (const Name& n : kNames)
                if (text.substr(i).starts_with(n.from) && (i + n.from.size() == text.size() || !letter(text[i + n.from.size()]))) { found = &n; break; }
        if (found) out += found->to, i += found->from.size();
        else out += text[i++];
    }
    return out;
}

// The ECU of this maker plugs into them in life, too: the 350Z and the R32 GTS-t.
inline constexpr std::string_view kHalftechCars[] = {"z0185", "z0278", "z0881", "z1053", "z0308", "z0912"};

// The ECU a car left the factory with, where its part did not say who made it. `name` and `text` as Shown() gives them.
inline void NameFactoryEcu(std::string& name, std::string& text) {
    constexpr Name kFront[] = {{"EDC15", "Borshch "}, {"EDC16", "Borshch "}, {"ME7.", "Borshch "}, {"Motronic", "Borshch "},
                               {"MSS50", "Semens "}, {"MSS52", "Semens "}, {"Simtec", "Semens "}};
    for (const Name& n : kFront) if (name.starts_with(n.from)) { name.insert(0, n.to); return; }
    constexpr Name kWhole[] = {{"Stock ECU with Custom EcuFlash Map", "Stock Dense ECU with Custom EcuFlash Map"},
                               {"Stock ECU with Tephro Custom Code", "Mitsubishi Eclectic ECU with Tephro Code"},
                               {"Stock ECU with ECMLink V3", "Mitsubishi Eclectic ECU with ECMLink V3"}};
    for (const Name& n : kWhole) if (name == n.from) { name = n.to; return; }
    constexpr struct { std::string_view name, from, to; } kTexts[] = {
        {"MHT N55 Stage 1 Flash", "Remap for the N55.", "Remap for the Borshch ECU of the N55."},
        {"MHT Stage 1 Flash", "The B58 loves a remap.", "The Borshch ECU of the B58 loves a remap."},
        {"CORB Accessport", "Opens the maps", "Remaps the stock Dense ECU. Opens the maps"}};
    for (const auto& t : kTexts) if (name == t.name && text.starts_with(t.from)) { text.replace(0, t.from.size(), t.to); return; }
}
} // namespace gt2::brands
