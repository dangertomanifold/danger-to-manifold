// The cone filter, the throttle body, the timing kit and the water pump: bought, saved, taken off, what they do, and where the moved intake parts
// went. argv: the pack's assets, the disc, a folder for pictures.
#include "../tools/gt2game/parts_page.h"
#include "game/career/tuning.h"
#include "game/menu/menu_runtime.h"
#include "gt2formats/backyard_art.h"
#include "gt2formats/car_info.h"
#include "gt2formats/car_wear.h"
#include "gt2formats/engine_extra_art.h"
#include "gt2formats/engine_extras.h"
#include "gt2formats/engine_heat.h"
#include "gt2formats/json.h"
#include "gt2formats/png_reader.h"
#include "gt2formats/translate.h"
#include "gt2vfs/disc_image.h"
#include "gt2vfs/gtfs.h"
#include "gt2export/png_writer.h"
#include "../tools/gt2game/body_page.h"
#include "gt2formats/gtmode_tables.h"
#include <array>
#include <cstring>
#include <filesystem>
#include <fstream>
#include <iostream>
#include <iterator>
#include <algorithm>
#include <set>
#include <map>
using namespace gt2;
using namespace gt2::career;
static void Check(bool ok, const std::string& what) { if (!ok) throw std::runtime_error(what); }
static std::vector<uint8_t> Bytes(const std::string& p) { std::ifstream f(p, std::ios::binary); return {std::istreambuf_iterator<char>(f), {}}; }
static std::vector<uint8_t> Gtdt(const std::vector<size_t>& sizes) {
    std::vector<uint8_t> file(8 + sizes.size() * 8, 0);
    std::memcpy(file.data(), "GTDT", 4);
    const auto put = [&](size_t at, uint32_t v, size_t n) { std::memcpy(file.data() + at, &v, n); };
    put(6, uint32_t(sizes.size()), 2);
    for (size_t i = 0; i < sizes.size(); i++) {
        put(8 + i * 8, uint32_t(file.size()), 4), put(12 + i * 8, uint32_t(sizes[i]), 4);
        file.resize(file.size() + sizes[i], 0);
    }
    return file;
}

int main(int argc, char** argv) {
    try {
        Check(argc > 3, "arguments");
        const std::string dir = argv[1], out = argv[3];
        const DiscImage disc(argv[2]);
        const GtfsVolume vol(disc);
        MenuPages pages = MenuPages::Load(vol);
        { // the names of our own parts
            const auto bytes = Bytes(dir + "/carparam/gt4_expansion.json");
            const auto doc = json::Parse(std::string_view(reinterpret_cast<const char*>(bytes.data()), bytes.size()));
            const auto& parts = doc.Require("parts");
            for (size_t i = 0; i < parts.Size(); i++) {
                const auto& p = parts.At(i);
                std::string text;
                if (const auto* lines = p.Get("text"); lines && lines->IsArray()) for (size_t k = 0; k < lines->Size(); k++) text += (k ? " " : "") + lines->At(k).AsString();
                else text = p.StringOr("text", "");
                pages.SetPartText(PackCarId(p.Require("car").AsString()), int(p.IntAt("kind")), {p.Require("name").AsString(), text, p.StringOr("picture", "")});
            }
        }
        CareerData d{CarParamTables(Bytes(dir + "/carparam/usa_gtmode_data.dat.gz")), CarInfoDirectory(Bytes(dir + "/.carinfoa")), GtModeRaceData(Gtdt({0, 0, 0, 2, 2, 2}))};
        d.strict = false;
        d.exe.base = 0x80092000u, d.exe.bytes.assign(0x1000, 0);
        const auto& t = d.tables;
        for (size_t i = 0; i < t.RowCount(kTableEngine); i++) Check(!(t.RowAs<EngineRow>(kTableEngine, i).word0A & extras::kOurs), "an engine sound number uses our bit");
        std::vector<uint8_t> scratch(0x400);
        const auto pictures = [&](const std::string& name) {
            gt2game::PartPicture p;
            std::vector<uint8_t> bytes;
            if (const auto built = engine_extra_art::Find(name); !built.empty()) bytes.assign(built.begin(), built.end());
            else if (std::ifstream f(dir + "/carparam/parts/" + name + ".png", std::ios::binary); f) bytes.assign(std::istreambuf_iterator<char>(f), {});
            if (bytes.empty()) return p;
            const auto png = DecodePng(bytes);
            p.width = png.width, p.height = png.height, p.px.resize(size_t(p.width) * size_t(p.height));
            std::memcpy(p.px.data(), png.rgba.data(), p.px.size() * 4);
            return p;
        };
        const auto save = [&](gt2game::PartsShop& s, const std::string& n) {
            const auto px = s.Draw();
            std::vector<uint8_t> b(px.size() * 4);
            std::memcpy(b.data(), px.data(), b.size());
            WritePngRgba(out + "/" + n + ".png", 1280, 720, b);
        };
        const int pagesOf[] = {menu::MenuActions::kIntake, menu::MenuActions::kIntake, menu::MenuActions::kTiming, menu::MenuActions::kWaterPump};
        Check(!extras::Sells(PackCarId("bu41n"), "RUF BTR TypeI", {}, extras::kPump), "a water pump for an air-cooled engine");
        int cars = 0, moved = 0;
        std::map<int, std::pair<double, double>> gain;
        std::map<std::string, int> offers;
        for (size_t i = 0; i < d.cars.Count(); i++) {
            const uint32_t id = d.cars.BaseAt(i).carId;
            const auto config = CatalogueCarConfig(t, id);
            if (!config) continue;
            auto garage = std::make_unique<GarageBlock>();
            garage->money = 9000000;
            const std::array<uint8_t, 7> none{};
            if (!AppendGarageCar(*garage, id, 0, *config, 0, false, false, none.data(), t, BuildScratch{scratch.data()})) continue;
            MarkGarageForDyno(*garage, t);
            const std::string name = std::string(d.cars.BaseAt(i).name) + " (" + UnpackCarId(id) + ")", said = d.cars.BaseAt(i).name;
            auto& car = GarageCarAt(*garage, 0);
            const auto sound = t.RowAs<EngineRow>(kTableEngine, car.config.engine).word0A;
            Check(car.config.engineWord == sound && !extras::AllFitted(car.config), name + ": a car as sold");
            const auto params = [&] { CarConfig c = car.config; sim::CarParams r{}; BuildMenuRecord(t, c, r); Check(c.engineWord == car.config.engineWord, name + ": the builder changed the word"); return r; };
            const auto bare = params();
            const auto key = DynoPartsOf(t, car.config).Key();
            const int power = (car.powerFlags & 0x3FFF);
            // Every stage of the NA tune and the head is sold on one page, never on two.
            for (const int kind : {0x1D, 0x1E, 0x1F, 0x20}) {
                if (PartRow(t, kind, id) < 0) continue;
                int there = 0;
                for (const int page : {kind, int(menu::MenuActions::kIntake)}) {
                    const gt2game::PartsShop s(*garage, 0, page, d, pages, said, {});
                    for (const auto& p : s.Parts()) if (p.kind == kind) { there++; if (page != kind) moved++, offers["  moved " + std::to_string(kind) + " " + p.text->name]++; else if (kind != 0x20) offers["  tune " + p.text->name]++; }
                }
                Check(there == 1, name + ": part " + std::to_string(kind) + " on " + std::to_string(there) + " pages");
            }
            for (int part = 0; part < extras::kParts; part++) {
                gt2game::PartsShop s(*garage, 0, pagesOf[part], d, pages, said, {});
                const int kind = menu::MenuActions::kIntake + part;
                while (s.Selected() + 1 < int(s.Parts().size()) && s.Parts()[size_t(s.Selected())].kind != kind) s.Move(1);
                const bool sold = !s.Parts().empty() && s.Parts()[size_t(s.Selected())].kind == kind;
                Check(sold == extras::Sells(id, said, DynoPartsOf(t, car.config), part) || (part <= extras::kThrottle && !sold), name + ": on offer " + std::to_string(part));
                if (!sold) { offers["none " + std::to_string(part)]++; if (part == 0) std::printf("own filter: %s\n", name.c_str()); if (part >= 2) std::printf("none %d: %s\n", part, name.c_str()); continue; }
                offers[s.Parts()[size_t(s.Selected())].text->name]++;
                const int32_t money = garage->money;
                const int price = s.Parts()[size_t(s.Selected())].price;
                Check(price > 0 && !s.Accept() && s.Accept() && garage->money == money - price, name + ": not bought: " + s.Message());
                Check(extras::Fitted(car.config, part) && extras::SoundIdOf(t, car.config) == sound, name + ": not on the car, or another sound");
                const auto with = params();
                int most = 0, base = 0;
                for (int k = 0; k < bare.torquePointCount && k < 16; k++) {
                    const double g = double(with.torque[k]) / std::max<int>(1, bare.torque[k]);
                    Check(part < 2 ? g > .985 && g < 1.04 : with.torque[k] == bare.torque[k], name + ": the torque");
                    base = std::max<int>(base, bare.torque[k]), most = std::max<int>(most, with.torque[k]);
                }
                if (part < 2) { auto& [low, high] = gain.try_emplace(part, 9., 0.).first->second; const double g = double((car.powerFlags & 0x3FFF)) / std::max(1, power); if (g > 1.05) std::printf("big gain %s: %d to %d\n", name.c_str(), power, car.powerFlags & 0x3FFF); low = std::min(low, g), high = std::max(high, g); Check((car.powerFlags & 0x3FFF) >= power, name + ": less power"); }
                else Check((car.powerFlags & 0x3FFF) == power, name + ": power from a part that gives none");
                Check(DynoPartsOf(t, car.config).Key() == key, name + ": the map would have to be made again");
                // Through the settings and back, as a save does.
                auto sheet = std::make_unique<TuneSheet>();
                LoadCarSheet(*sheet, car, t), StoreSettings(car, *sheet, t, BuildScratch{scratch.data()});
                Check(extras::Fitted(car.config, part), name + ": lost in the settings");
                gt2game::PartsShop again(*garage, 0, pagesOf[part], d, pages, said, {});
                while (again.Selected() + 1 < int(again.Parts().size()) && again.Parts()[size_t(again.Selected())].kind != kind) again.Move(1);
                Check(again.Accept() && !extras::Fitted(car.config, part) && extras::Owned(car.config, part) && (car.powerFlags & 0x3FFF) == power && garage->money == money - price, name + ": does not come off");
                const auto off = params();
                Check(!std::memcmp(&off, &bare, sizeof off), name + ": not as before without it");
            }
            { // a rival's copy, and a game that knows nothing of them
                CarConfig c = car.config;
                c.flags |= 1, c.torqueMultiplier100 = 100;
                Check(!extras::Marked(c) && !extras::AllFitted(c), "a rival has our parts");
                sim::CarParams r{};
                BuildMenuRecord(t, c, r);
                Check(c.engineWord == sound, "a rival's sound");
                c = car.config, c.engineWord = sound;
                Check(!extras::AllFitted(c) && !extras::Owned(c, 0), "after an older game");
            }
            cars++;
        }
        for (const auto& [part, g] : gain) std::printf("part %d: power x %.3f .. %.3f\n", part, g.first, g.second);
        for (const auto& [n, c] : offers) std::printf("%4d  %s\n", c, n.c_str());
        // What they do: wear and heat.
        for (const bool turbo : {false, true}) {
            dyno::Parts p;
            p.factoryTurbo = turbo, p.boostCap10 = turbo ? 9 : 0, p.revScale100 = turbo ? 100 : 130;
            const auto after = [&](uint8_t fitted) { auto q = p; q.extras = fitted; return wear::After({}, q, nullptr, {1000, 0, true}); };
            const auto stock = after(0), timing = after(1 << extras::kTiming), pump = after(1 << extras::kPump), both = after(3 << extras::kTiming);
            std::printf("%s: engine wear x %.2f timing, %.2f pump, %.2f both\n", turbo ? "turbo" : "high revs", timing.engine / stock.engine, pump.engine / stock.engine, both.engine / stock.engine);
            Check(timing.engine < stock.engine && pump.engine < stock.engine && both.engine < std::min(timing.engine, pump.engine) && both.engine > .4 * stock.engine, "the wear");
            auto cooled = p;
            cooled.extras = 1 << extras::kPump;
            const dyno::Map map;
            const double hot = EngineHeat::Target({1, .9, 170, turbo ? .9 : 0.}, &p, &map), cool = EngineHeat::Target({1, .9, 170, turbo ? .9 : 0.}, &cooled, &map);
            std::printf("coolant at full load %.0f, with the pump %.0f\n", hot, cool);
            Check(cool < hot - 2 && cool > 84, "the pump does not cool");
        }
        for (const bool polish : {false, true}) { // the pages as they look
            lang::Use(polish ? lang::Language::kPolish : lang::Language::kEnglish);
            for (const auto& [code, name] : {std::pair{"g2ssn", "Skyline GT-R"}, std::pair{"z0022", "Alfa Romeo 156 2.0"}, std::pair{"tchsn", "Chaser"}, std::pair{"a2rsn", "Mazda RX-7 Type RS"}, std::pair{"zft6n", "Fiat 126p 650"}, std::pair{"gbc8n", "BMW 330Ci"}, std::pair{"zmt3n", "BMW M3 E30"}, std::pair{"zvk1n", "Karmann Ghia"}}) {
                const auto config = CatalogueCarConfig(t, PackCarId(code));
                if (!config) continue;
                auto garage = std::make_unique<GarageBlock>();
                garage->money = 50000;
                const std::array<uint8_t, 7> none{};
                AppendGarageCar(*garage, PackCarId(code), 0, *config, 0, false, false, none.data(), t, BuildScratch{scratch.data()});
                for (const int kind : {0x78, 0x7A, 0x7B, 0x1D, 0x1A, 0x20}) {
                    gt2game::PartsShop s(*garage, 0, kind, d, pages, name, pictures);
                    char n[64];
                    std::snprintf(n, sizeof n, "extras-%s-%s-%02x", polish ? "pl" : "en", code, unsigned(kind));
                    save(s, n);
                    if (kind == 0x78) for (int k = 1; s.Move(1); k++) save(s, std::string(n) + "-" + std::to_string(k));
                }
            }
        }
        std::cout << "engine extras passed: " << cars << " cars, " << moved << " parts moved to the intake\n";
        return 0;
    } catch (const std::exception& e) { std::cerr << "FAIL " << e.what() << '\n'; return 1; }
}
