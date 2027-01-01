// The makers' names of the parts: every text of a cars' file as the shop shows it. Usage: gt2brandnamechecks [gt4_expansion.json ...]
#include <cstdio>
#include <fstream>
#include <iterator>
#include <string>

#include "gt2formats/brand_names.h"
#include "gt2formats/json.h"

int main(int argc, char** argv) {
    namespace brands = gt2::brands;
    int bad = 0;
    const auto check = [&](const std::string& got, const std::string& want) { if (got != want) std::printf("'%s', not '%s'\n", got.c_str(), want.c_str()), bad++; };
    check(brands::Shown("Posch ME7.5 Custom Code"), "Borshch ME7.5 Custom Code");
    check(brands::Shown("Magneti Marelli and Marella 8GMF"), "Spaghetti Morelli and Spaghetti Morelli 8GMF");
    check(brands::Shown("Mitsubishi Lancer, Mitsubushi TD05, Mitsubishi Electric ECU"), "Mitsubishi Lancer, Mitsubushi TD05, Mitsubishi Eclectic ECU");
    check(brands::Shown("condensor Condenso Densos Lucasfilm SAEM xAEM AEMs Boschert"), "condensor Condenso Densos Lucasfilm SAEM xAEM AEMs Boschert");
    check(brands::Shown("A'PEXo Power FC"), "Apex Towel FC");
    check(brands::Shown("A'PEXo N1 Exhaust"), "A'PEXo N1 Exhaust");
    check(brands::Shown("(Brambo), AEN. Lucas"), "(Bembro), EAM. Lukas");
    for (const auto& n : brands::kNames) check(brands::Shown(n.to), std::string(n.to)); // a second pass changes nothing
    std::string name = "Stock ECU with Tephro Custom Code", text = "x";
    brands::NameFactoryEcu(name, text), brands::NameFactoryEcu(name, text);
    check(name, "Mitsubishi Eclectic ECU with Tephro Code");
    size_t parts = 0, changed = 0;
    for (int i = 1; i < argc; i++) {
        std::ifstream f(argv[i], std::ios::binary);
        const std::string all{std::istreambuf_iterator<char>(f), {}};
        const auto doc = gt2::json::Parse(all);
        const auto& list = doc.Require("parts");
        for (size_t k = 0; k < list.Size(); k++, parts++) {
            const auto& p = list.At(k);
            const std::string was = p.Require("name").AsString(), said = p.StringOr("text", "");
            std::string n = brands::Shown(was), t = brands::Shown(said);
            if (p.IntAt("kind") == 6) brands::NameFactoryEcu(n, t);
            if (n != was || t != said) changed++, std::printf("%s | %s => %s | %s\n", was.c_str(), said.c_str(), n.c_str(), t.c_str());
        }
    }
    std::printf("brand names: %zu parts, %zu shown another way, %s\n", parts, changed, bad ? "FAILED" : "OK");
    return bad ? 1 : 0;
}
