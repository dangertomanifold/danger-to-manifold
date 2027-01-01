// The showroom page: argv[1] = the pack's assets folder, argv[2] = a folder for the pictures.
#include "page_canvas.h"
#include "../tools/gt2game/showroom_page.h"
#include "game/career/advert_words.h"
#include "../tools/gt2game/adverts_page.h"
#include "../tools/gt2game/parts_page.h"
#include "game/career/cheats.h"
#include "game/career/events.h"
#include "game/career/car_history.h"
#include "game/career/tuning.h"
#include "gt2export/png_writer.h"
#include "gt2formats/car_families.h"
#include "gt2formats/car_info.h"
#include "gt2formats/car_stories.h"
#include "gt2formats/car_versions.h"
#include "gt2formats/gtmode_tables.h"
#include "gt2formats/json.h"
#include <cstdlib>
#include <cstring>
#include <fstream>
#include <filesystem>
#include <iostream>
#include <iterator>
#include <set>
using namespace gt2;
using namespace gt2::career;
using gt2game::Showroom;
using namespace gt2game;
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
    gt2game::page::sonyPad = std::getenv("GT2_SONY_PAD") != nullptr;
    if (std::getenv("GT2_POLISH")) gt2::lang::Use(gt2::lang::Language::kPolish);
    try {
        Check(argc > 2, "assets folder, picture folder");
        const std::string dir = argv[1];
        CareerData d{CarParamTables(Bytes(dir + "/carparam/usa_gtmode_data.dat.gz")), CarInfoDirectory(Bytes(dir + "/.carinfoa")), GtModeRaceData(Gtdt({0, 0, 0, 2, 2, 2}))};
        d.strict = false;
        d.exe.base = 0x80092000u, d.exe.bytes.assign(0x1000, 0);
        const CarColorNames colours(Bytes(dir + "/.carcolor"), Bytes(dir + "/.cclatain"));
        MenuPages pages;
        pages.LoadShowroom(Bytes(dir + "/carparam/gt4_expansion.json"));
        auto garage = std::make_unique<GarageBlock>();
        garage->money = 200000, garage->currentCar = -1;
        const auto save = [&](auto& s, const std::string& n) {
            const auto px = s.Draw();
            std::vector<uint8_t> b(px.size() * 4);
            std::memcpy(b.data(), px.data(), b.size());
            WritePngRgba(std::string(argv[2]) + "/" + n, 1280, 720, b);
        };
        Showroom ours(*garage, d, pages, true, nullptr, &colours, {});
        const auto toBmw = [&] { while (ours.CurrentMake().name != "BMW" && ours.MoveTile(1, 0)) {} };
        const size_t own = pages.ShowroomCars().size() - size_t(Showroom(*garage, d, pages, false, nullptr, &colours, {}).Makes()[0].cars), all = pages.ShowroomCars().size() - own;
        Check(ours.Listed() == 4 && ours.InHall() && ours.CurrentMake().name == "Alfa", "our own cars");
        save(ours, "garage-hall.png");
        Check(!ours.MoveTile(-1, 0) && !ours.MoveTile(0, -1), "the row of makes ends");
        Check(ours.MoveTile(0, 1) && ours.CurrentMake().name == "Honda" && ours.MoveTile(0, 1) && ours.CurrentMake().name == "Subaru" && !ours.MoveTile(0, 1) && ours.MoveTile(0, -1) && ours.MoveTile(0, -1) && ours.CurrentMake().name == "Alfa", "more makes than cards: a screenful at a time");
        for (const char* make : {"Audi", "BMW", "Caterham", "Citroen", "Ford", "Honda", "Mercedes", "Nissan", "Opel", "Peugeot", "Renault", "Subaru", "Toyota", "Volkswagen"}) Check(ours.MoveTile(1, 0) && ours.CurrentMake().name == make && (std::string(make) == "BMW" ? ours.Listed() == 18 && ours.ShowNext() : std::string(make) == "Opel" ? ours.Listed() == 4 && ours.ShowNext() : std::string(make) == "Honda" || std::string(make) == "Peugeot" ? ours.Listed() == 3 && ours.ShowNext() : std::string(make) == "Volkswagen" ? ours.Listed() == 7 && ours.ShowNext() : std::string(make) == "Nissan" || std::string(make) == "Subaru" || std::string(make) == "Audi" || std::string(make) == "Toyota" ? ours.Listed() == 2 && ours.ShowNext() : ours.Listed() == 1 && !ours.ShowNext()), std::string("the hall's makes: ") + make);
        save(ours, "garage-hall-last.png");
        Check(!ours.MoveTile(1, 0) && !ours.Leave(), "the hall is left by its door");
        while (ours.MoveTile(-1, 0)) {}
        toBmw();
        const size_t bmws = ours.Listed();
        const uint32_t standing = ours.Current()->id;
        std::set<uint32_t> turned{standing};
        while (ours.ShowNext() && ours.Current()->id != standing) turned.insert(ours.Current()->id);
        Check(turned.size() == bmws && ours.Current()->id == standing, "the turntable shows every car of the make");
        ours.Enter();
        Check(!ours.InHall() && ours.Listed() == bmws, "the salon");
        for (bool more = true; more; more = ours.MoveCar(1)) Check(ours.Current()->make == "BMW", "another make in the salon");
        save(ours, "garage-salon.png");
        Check(!ours.ShowNext(), "only the hall turns the cars by itself");
        Check(ours.MoveMake(1) && ours.CurrentMake().name == "Caterham" && ours.MoveMake(1) && ours.CurrentMake().name == "Citroen" && ours.MoveMake(1) && ours.CurrentMake().name == "Ford" && ours.MoveMake(1) && ours.CurrentMake().name == "Honda" && ours.MoveMake(1) && ours.CurrentMake().name == "Mercedes" && ours.MoveMake(1) && ours.CurrentMake().name == "Nissan" && ours.MoveMake(1) && ours.CurrentMake().name == "Opel" && ours.MoveMake(1) && ours.CurrentMake().name == "Peugeot" && ours.MoveMake(1) && ours.CurrentMake().name == "Renault" && ours.MoveMake(1) && ours.CurrentMake().name == "Subaru" && ours.MoveMake(1) && ours.CurrentMake().name == "Toyota" && ours.MoveMake(1) && ours.CurrentMake().name == "Volkswagen" && ours.MoveMake(1) && ours.CurrentMake().name == "Alfa" && ours.MoveMake(1) && ours.CurrentMake().name == "Audi" && ours.MoveMake(1) && ours.CurrentMake().name == "BMW", "the next salon");
        Check(ours.Leave() && ours.InHall() && !ours.Leave(), "back to the hall");
        Showroom s(*garage, d, pages, false, nullptr, &colours, {});
        size_t sum = 0;
        for (size_t i = 1; i < s.Makes().size(); i++) sum += size_t(s.Makes()[i].cars);
        Check(size_t(s.Makes()[0].cars) == all && sum == all, "a car without a make");

        // Every make lists its cars once, each with a power, a price and a colour.
        std::set<uint32_t> seen;
        for (size_t m = 1; m < s.Makes().size(); m++, s.MoveMake(1)) {
            Check(int(s.Listed()) == s.CurrentMake().cars, "count of " + s.CurrentMake().name);
            do {
                const auto* c = s.Current();
                Check(c->make == s.CurrentMake().name && seen.insert(c->id).second, "listed twice: " + c->name);
                Check((c->power > 0 || c->year < 1900) && c->price > 0 && !c->paints.empty(), "no figures: " + c->name);
                if (c->year == 0 || c->mass == 0) std::printf("no year or weight: %s\n", c->name.c_str());
            } while (s.MoveCar(1));
        }
        Check(seen.size() == all && s.CurrentMake().name == "All cars", "not every car is listed");

        // The orders and the drives.
        s.NextSort(), s.NextSort();
        s.MoveCar(-1000);
        for (int before = 0;; before = s.Current()->power) {
            Check(s.Current()->power >= before, "order by power");
            if (!s.MoveCar(1)) break;
        }
        size_t drives = 0;
        for (int k = 0; k < 5; k++) s.NextDrive(), drives += s.Listed();
        Check(drives == all, "drives");
        s.NextDrive();
        Check(s.Listed() == all, "the filter does not end");
        s.NextSort(), s.NextSort();
        while (s.CurrentMake().name != "BMW") s.MoveMake(1);
        s.MoveCar(3), save(s, "showroom-bmw.png");
        s.NextSort(), s.NextSort(), s.NextDrive(), save(s, "showroom-bmw-fr-power.png");
        s.NextDrive(), save(s, "showroom-empty.png");
        s.Accept(); // nothing there: nothing happens
        Check(garage->count == 0, "bought from an empty list");
        for (int k = 0; k < 4; k++) s.NextDrive();

        { // The page of one car: every car has its figures, and every story fits.
            const auto texts = ParseUniStrDb(Bytes(dir + "/carparam/usa_unistrdb.dat.gz"));
            size_t told = 0, cars = 0;
            for (const auto& f : kCarFamilies) Check(f.text.size() <= kCarStoryLength && SheetStory(f.text).size() <= kSheetLines, "a long story: " + std::string(f.names));
            for (const auto& f : kCarStories) Check(SheetStory(f.text).size() <= kSheetLines, "a long story: " + std::string(f.id));
            for (const auto& car : pages.ShowroomCars()) {
                const auto config = CatalogueCarConfig(d.tables, car.id);
                if (!config) continue;
                const auto f = FiguresOf(d, *config, &texts);
                cars++, told += !StoryOf(car.id, car.name).empty();
                Check(f && !f->curve.empty() && f->mass > 0 && !f->engine.empty(), "the page of " + car.name);
            }
            Check(told * 10 > cars * 8, "stories for most cars");
            Check(CarFamilyStory("Nissan SKYLINE  GT-R (R32) '89") != CarFamilyStory("Nissan SKYLINE GT-R (R34) '99") && CarFamilyStory("Lancia DELTA HF Integrale") != CarFamilyStory("Honda INTEGRA TYPE R") && CarFamilyStory("Nobody's Car").empty(), "the families");
            std::cout << "car pages: " << told << " of " << cars << " cars with a story\n";
            Showroom one(*garage, d, pages, true, nullptr, &colours, {"BMW", PackCarId("zbc3n"), 0, -1});
            one.UseTexts(&texts);
            Check(!one.OpenSheet() && !one.InSheet(), "no page from the hall");
            one.Enter();
            Check(one.OpenSheet() && one.InSheet() && one.CarCell().w == kSheetW, "the car's page");
            save(one, "sheet-own.png");
            const uint32_t before = one.Current()->id;
            Check((one.MoveCar(1) || one.MoveCar(-1)) && one.InSheet() && one.Current()->id != before, "the next car on the page");
            one.Accept(), save(one, "sheet-ask.png");
            Check(garage->count == 0 && one.Leave() && !one.InSheet() && one.Message().empty() && !one.InHall() && one.Leave() && one.InHall(), "page, list, hall");
            { // a tuned car beside the factory's
                CarSheet sheet;
                sheet.id = PackCarId("zbc3n"), sheet.make = "BMW", sheet.name = "330Ci", sheet.whole = "BMW 330Ci", sheet.place = "My garage", sheet.year = 2003;
                sheet.factory = *FiguresOf(d, *CatalogueCarConfig(d.tables, sheet.id), &texts), sheet.mine = sheet.factory;
                sheet.mine->power = 768, sheet.quarterMs = 10737;
                for (auto& k : sheet.mine->curve) k[1] = k[1] * 768 / 230;
                Check(DrawCarSheet(sheet).size() == 1280 * 720, "the page of a garage car");
                // An automatic, its own page and the dealer's.
                sheet.id = PackCarId("z1031"), sheet.make = "Lexus", sheet.whole = "Lexus GS300 '91", sheet.name = "GS300 Automatic '91", sheet.year = 1991, sheet.gt4 = true;
                sheet.factory = *FiguresOf(d, *CatalogueCarConfig(d.tables, sheet.id), &texts), sheet.mine = sheet.factory;
                const auto px = DrawCarSheet(sheet);
                std::vector<uint8_t> bytes(px.size() * 4);
                std::memcpy(bytes.data(), px.data(), bytes.size());
                WritePngRgba(std::string(argv[2]) + "/sheet-automatic.png", 1280, 720, bytes);
                Showroom lexus(*garage, d, pages, false, nullptr, &colours, {"Lexus", PackCarId("z1031"), 0, -1});
                lexus.UseTexts(&texts);
                save(lexus, "showroom-automatic.png");
                lexus.OpenSheet();
                save(lexus, "sheet-automatic-new.png");
            }
        }

        // Buying: asked first; the first car is driven at once, the next one on request.
        Showroom b(*garage, d, pages, true, nullptr, &colours, {"BMW", PackCarId("zbd6n"), 0, -1});
        Check(b.Current()->id == PackCarId("zbd6n"), "the last visit is forgotten");
        b.Enter();
        const int price = b.Current()->price;
        Check(b.MovePaint(1) && b.Paint() == 1, "colours");
        const uint8_t paint = b.Current()->paints[1];
        b.Accept();
        Check(garage->count == 0 && garage->money == 200000, "bought without asking");
        save(b, "showroom-ask.png");
        b.MovePaint(1), b.MovePaint(-1), b.Accept();
        Check(garage->count == 0, "a move must take the question back");
        b.Accept();
        Check(garage->count == 1 && garage->money == 200000 - price && garage->currentCar == 0, "not bought");
        Check(GarageCarAt(*garage, 0).carId == PackCarId("zbd6n") && GarageCarAt(*garage, 0).paint == paint, "another car or colour");
        b.Accept(), b.Accept();
        Check(garage->count == 2 && garage->currentCar == 0, "second car");
        b.Accept();
        Check(garage->count == 2 && garage->currentCar == 1, "not driven");
        save(b, "showroom-bought.png");
        garage->money = 10;
        b.Accept();
        Check(b.Refused() && garage->count == 2 && garage->money == 10, "bought without money");
        // The used-car adverts.
        const auto cars = AdvertCars(d, pages);
        { // what changes the gears, and the name that says so
            const auto box = [](const char* id, const char* name) { return std::string(BoxOf(PackCarId(id), name)); };
            Check(box("z1031", "Lexus GS300 '91") == "AUTOMATIC" && box("z0812", "BMW M3 CSL '03") == "semi-automatic" && box("z0023", "a road car") == "manual" && box("z0056", "Rally Car") == "semi-automatic" && box("aaaar", "x").empty() && box("z0999", "x Race Car").empty(), "the gearboxes");
            Check(WithGearbox(PackCarId("z1031"), "Lexus GS300 '91") == "Lexus GS300 Automatic '91" && WithGearbox(PackCarId("z1033"), "Lexus GS300 Vertex Edition (J) '00 ") == "Lexus GS300 Vertex Edition Automatic (J) '00 " && WithGearbox(PackCarId("t2lgn"), "Lexus GS 400 V8") == "Lexus GS 400 V8 Automatic" && WithGearbox(PackCarId("z0812"), "BMW M3 CSL '03") == "BMW M3 CSL '03", "the shown names");
            size_t automatics = 0;
            for (size_t i = 0; i < d.cars.Count(); i++) {
                const auto& r = d.cars.BaseAt(i);
                const std::string shown = r.Shown();
                const auto squeeze = [](const std::string& n) { std::string out; for (const char c : n) if (c != ' ') out += c; return out; };
                Check(squeeze(PlainCarName(shown)) == squeeze(r.name) && WithGearbox(r.carId, shown) == shown && (shown == r.name || r.ShownRaw().size() < 64), "a shown name: " + shown);
                automatics += shown != r.name;
                if (const auto at = FindCatalogueRow(d.tables, r.carId); at && ListedGearbox(r.carId) == Gearbox::kAutomatic) Check(CarYear(r.carId, shown, 0) == CarYear(r.carId, r.name, 0), "its year: " + shown);
            }
            Check(automatics > 80, "automatics in the list of cars");
        }
        for (const char* id : {"zfs1n", "zfs2n", "zfs8n", "zfs9n", "zct5n", "zft6n", "zft2n", "zbh5n", "zbj5n", "zfp1n", "uv12n", "uv2lr", "fv30n", "fv4gn", "fv60r"}) { // taken out of the game, but still in the tables for the older saves
            const uint32_t gone = PackCarId(id);
            Check(WithdrawnCar(gone) && FindCatalogueRow(d.tables, gone) && CatalogueCarConfig(d.tables, gone), std::string(id) + " keeps its rows");
            Check(std::none_of(cars.begin(), cars.end(), [&](const AdvertCar& c) { return c.id == gone; }) && std::none_of(pages.ShowroomCars().begin(), pages.ShowroomCars().end(), [&](const auto& c) { return c.id == gone; }), std::string(id) + " is for sale");
            for (const size_t i : CheatCatalogue(d)) Check(d.cars.At(i).carId != gone, std::string(id) + " among all cars");
        }
        for (const char* id : {"zsu1n", "zbc3n"}) Check(!WithdrawnCar(PackCarId(id)), std::string(id) + " stays");
        for (const auto& g : GridGuests(d, kLanguageUsa, [](const std::string&) { return true; })) Check(!WithdrawnCar(g.carId), "a rival");
        int oldOnes = 0; // an engine without an ECU has no part called one
        for (const auto& c : cars) {
            const auto stock = gt2::DynoPartsOf(d.tables, *CatalogueCarConfig(d.tables, c.id));
            const auto* text = pages.PartTextOf(c.id, 6);
            if (stock.Mechanical()) oldOnes++, Check(text && text->name.find("ECU") == std::string::npos, "an ECU in " + c.name);
            else Check(!text || (text->name.find("Distributor") == std::string::npos && text->name.find("Pump Bench") == std::string::npos), "no ECU in " + c.name);
        }
        for (const char* id : {"us51n", "z0731", "z0652", "zpa6n"}) std::cout << id << ": " << pages.PartTextOf(PackCarId(id), 6)->name << "\n";
        std::cout << oldOnes << " cars for the adverts have no ECU\n";
        const auto names = ParseUniStrDb(Bytes(dir + "/carparam/usa_unistrdb.dat.gz"));
        { // every car says what it is: its version, year, engine
            size_t sizeless = 0;
            for (const auto& v : kCarVersions) Check(PackCarId(std::string(v.id)) && v.name.size() < 70, "a version");
            for (const auto& c : cars) {
                const auto f = FiguresOf(d, *CatalogueCarConfig(d.tables, c.id), &names);
                Check(c.year > 1930 && c.year < 2007, "no year: " + c.name);
                Check(CarYear(0, c.name, c.year) == c.year && CarYear(0, FullCarName(c.id, c.name), c.year) == c.year, "two years: " + c.name);
                Check(f && f->mass > 0 && f->power > 0 && f->gears > 0 && f->engine.size() > 1 && !f->engine.ends_with("-") && !f->air.starts_with("MA"), "no data: " + c.name);
                if (!f->cc) sizeless++, std::cout << "no engine size: " << c.name << "\n";
            }
            Check(sizeless <= 1, "engines without a size");
            Check(FullCarName(PackCarId("tceln"), "Toyota Celica '96") == "Toyota Celica SS-II (ST202) '96" && CarYear(PackCarId("tceln"), "Toyota Celica '96", 1995) == 1996 && CarYear(PackCarId("gb52n"), "BMW 528i", 0) == 1998, "the versions");
        }
        Check(oldOnes > 80, "where are the old cars");
        std::set<std::string> maps;
        int listed = 0, mods = 0, mapped = 0, ourAds = 0, dead = 0, liars = 0, clocks = 0, erased = 0, gems = 0;
        std::map<uint32_t, std::string> before;
        for (uint32_t day = 0; day < 12; day++) {
            const auto began = std::chrono::steady_clock::now();
            auto list = AdvertsOn(day, cars, d);
            const double quick = std::chrono::duration<double, std::milli>(std::chrono::steady_clock::now() - began).count();
            Check(list.size() == size_t(kAdverts), "a hundred adverts");
            std::set<uint32_t> numbers;
            std::map<std::string, int> said;
            int sockets[3] = {};
            size_t fresh = 0;
            std::map<uint32_t, std::string> now;
            for (auto& a : list) {
                const int price = a.price;
                Check(Complete(a, d) && a.ready && a.price == price, "no car behind " + a.name);
                Check(numbers.insert(a.number).second, "a number twice");
                Check(a.price >= (a.spares ? 150 : 500) && a.price < 200000 && a.km >= 3000 && a.power > 10 && !a.words.empty() && a.words.size() < 170, "advert " + a.name + ": " + a.words);
                Check(gt2::wear::NoStart(gt2::wear::Of(a.car.config)) == a.spares, "starts? " + a.name);
                Check(!a.words.ends_with("\"") && a.words.find("\".") == std::string::npos, "the quotes of " + a.words);
                Check(a.erased ? !a.honest : true, "an honest man clears no codes");
                Check(!ScanOf(a, d).empty() && ScanOf(a, d).size() <= 2, "the scanner");
                now[a.number] = a.words + std::to_string(a.price);
                if (const auto was = before.find(a.number); was != before.end()) Check(was->second == now[a.number] && a.since > 0, "an advert changes");
                else fresh++, Check(!day || a.since == 0, "a new advert");
                const auto tells = [&](const auto& list) { return std::ranges::any_of(list, [&](const char* w) { return a.words.find(w) != std::string::npos; }); };
                namespace words = gt2::career::words;
                Check((a.mapped > 0) == (tells(words::kMapGood) || tells(words::kMapWeak) || tells(words::kMapAny)), "the map and the words of " + a.name + ": " + a.words);
                Check(a.mapped <= 0 || gt2::DynoPartsOf(d.tables, a.car.config).computer, "a map without an ECU");
                if (a.mapped > 0) std::cout << "map " << a.mapped << (a.honest ? " honest: " : " liar: ") << a.words << "\n", maps.insert(a.words.substr(0, 60));
                said[a.words.substr(0, a.words.find('.'))]++;
                listed++, mods += !a.parts.empty(), mapped += a.mapped > 0, dead += a.spares, liars += !a.honest, clocks += a.realKm > a.km, erased += a.erased;
                gems += a.wear.engine < .12;
                for (const auto& c : cars) ourAds += c.id == a.carId && c.own;
                if (const auto parts = gt2::DynoPartsOf(d.tables, a.car.config); !a.spares && !parts.carburettor && !parts.pump) {
                    const auto socket = SocketOf(a.name, a.year, parts.diesel);
                    sockets[int(socket)]++;
                    Check(a.year < 1990 || socket != Socket::kBlink, "no socket: " + a.name);
                    Check(ScanOf(a, d)[0].text.starts_with(SocketName(socket)) || a.erased, "the socket of " + a.name);
                }
                if (day < 1) {
                    std::cout << "  " << a.year << " " << a.name << ", " << a.km << " km, " << a.power << " PS, " << a.parts.size() << " parts, $" << a.price << ": " << a.words << " [";
                    for (const auto& l : ScanOf(a, d)) std::cout << l.text << " ";
                    std::cout << "]\n";
                }
            }
            std::cout << "sockets: " << sockets[0] << " blink, " << sockets[1] << " OBD1, " << sockets[2] << " OBD2\n";
            const int most = std::max_element(said.begin(), said.end(), [](const auto& x, const auto& y) { return x.second < y.second; })->second;
            std::cout << "day " << day << ": " << fresh << " new, " << said.size() << " different starts, at most " << most << " alike; the list took " << quick << " ms\n";
            Check(!day || (fresh > 5 && fresh < 45), "how many adverts are new on a day");
            Check(said.size() > 55 && most <= 6, "the adverts repeat themselves");
            before = now;
        }
        std::cout << cars.size() << " cars for the adverts; " << listed << " adverts, " << mods << " tuned, " << mapped << " mapped, " << ourAds << " own, " << dead << " dead, " << liars << " liars, " << erased << " erased codes, " << clocks << " clocks turned back, " << gems << " good engines\n";
        Check(mapped * 100 > listed * 3 && mapped * 100 < listed * 12 && maps.size() * 2 > size_t(mapped) / 2, "maps of the last owners: too many or too alike");
        Check(dead * 20 > listed && dead * 6 < listed && clocks * 60 > listed, "too few or too many traps");
        { // the test car with a dying turbo
            garage->count = 0, garage->currentCar = -1, garage->money = 777;
            Check(GiveWornTurbo(*garage, 3, d) && !GiveWornTurbo(*garage, 4, d) && garage->count == 1 && garage->currentCar == 0 && garage->money == 777, "the test car is given once, free");
            const auto& c = GarageCarAt(*garage, 0);
            Check(gt2::wear::Of(c.config).turbo > .9 && gt2::DynoPartsOf(d.tables, c.config).turboStage == 2 && c.config.pad82 != 0 && c.config.pad82 != gt2::dyno::kNoMap, "its turbo and map");
            std::cout << "test car: " << (c.powerFlags & 0x3FFF) << " PS\n";
        }
        garage->count = 0, garage->currentCar = -1, garage->money = 500000;
        AdvertsPage u(*garage, 5, d, pages, [](uint32_t, int kind) { return CommonPartName(kind); });
        u.UseTexts(&names);
        save(u, "adverts.png");
        for (const char* id : {"tceln", "z1031", "z0599", "z0956", "h2lon", "n2rnn", "z0345", "a28bn", "io11n"}) { // the longest names, a rotary, a middle engine
            bool there = false;
            for (uint32_t day = 0; day < 400 && !there; day++) {
                const auto list = AdvertsOn(day, cars, d);
                if (std::none_of(list.begin(), list.end(), [&](const Advert& a) { return a.carId == PackCarId(id); })) continue;
                AdvertsPage p(*garage, day, d, pages, [](uint32_t, int kind) { return CommonPartName(kind); });
                p.UseTexts(&names);
                do there = p.ShownCar() == PackCarId(id); while (!there && p.Move(1));
                if (!there) continue;
                save(p, std::string("adverts-car-") + id + ".png");
                p.Inspect(), save(p, std::string("adverts-car-") + id + "-scanned.png");
                p.OpenWanted(), save(p, std::string("adverts-car-") + id + "-wanted.png");
            }
        }
        for (int k = 0; k < AdvertsPage::kSorts; k++) {
            int last = -1 << 30;
            do {
                const auto& a = *u.Current();
                const int key = k == AdvertsPage::kNewest ? a.since : k == AdvertsPage::kPrice ? a.price : k == AdvertsPage::kYear ? -a.year : a.km;
                Check(a.ready && key >= last, "the order"), last = key;
            } while (u.Move(1));
            u.NextSort();
        }
        for (int k = 0; k < AdvertsPage::kShows; k++) {
            Check(u.Listed() > 0, "nothing of a kind");
            if (k == AdvertsPage::kSpares) {
                u.Inspect(), save(u, "adverts-spares.png");
                auto& g = *garage;
                const int had = g.count;
                u.Accept(), u.Accept(), u.Accept();
                Check(g.count == had + 1 && gt2::wear::NoStart(gt2::wear::Of(GarageCarAt(g, had).config)), "a dead car");
                g.count = 0, g.currentCar = -1, g.money = 500000;
            }
            u.NextShow();
        }
        size_t shown = 0;
        do shown += u.Listed(); while (u.MoveMake(1) && u.Listed() != u.Adverts().size());
        Check(shown == 2 * u.Adverts().size(), "the makes do not add up");
        while (u.Current()->mapped <= 0 && u.Move(1)) {}
        const Advert chosen = *u.Current();
        u.Inspect();
        Check(garage->money == 500000, "the scanner costs nothing");
        save(u, "adverts-scanned.png");
        u.Inspect(), u.Inspect();
        Check(garage->money == 500000 - kInspection, "one inspection, one fee");
        save(u, "adverts-inspected.png");
        for (int shots = 0, day = 0; day < 3 && shots < 3; day++) { // the tinkerers
            AdvertsPage b(*garage, uint32_t(day), d, pages, [](uint32_t, int kind) { return CommonPartName(kind); });
            for (size_t i = 0; i < b.Listed(); i++, b.Move(1))
                if (b.Current()->backyard.size() > 1 && shots < 3) save(b, "adverts-backyard-" + std::to_string(shots++) + ".png");
        }
        u.Accept();
        Check(garage->count == 0, "a used car bought without asking");
        u.Accept();
        Check(garage->count == 1 && garage->money == 500000 - kInspection - chosen.price, "the used car is not bought");
        const auto& mine = GarageCarAt(*garage, 0);
        const auto wear = gt2::wear::Of(mine.config);
        Check(mine.carId == chosen.carId && std::abs(wear.engine - chosen.wear.engine) < .01 && std::abs(wear.clutch - chosen.wear.clutch) < .01, "its wear");
        Check((mine.config.pad82 != 0) == (chosen.mapped > 0) && mine.config.word7E != 0, "its map and history");
        for (int k : chosen.parts) Check(PartOwned(mine, k), "a part of the last owner is missing");
        save(u, "adverts-bought.png");
        for (const auto& a : AdvertsOn(5, cars, d)) Check(a.number != chosen.number, "a sold car is offered again");
        { // haggling
            namespace fs = std::filesystem;
            const auto file = fs::temp_directory_path() / "gt2-used-market.txt";
            fs::remove(file), SetMarketStore(file);
            int deals = 0, gone = 0, counters = 0, talked = 0, honestOff = 0, liarOff = 0, honestMen = 0, liarMen = 0;
            size_t longest = 0;
            for (uint32_t day = 40; day < 80; day += 10)
                for (auto& a : AdvertsOn(day, cars, d)) {
                    if (!Complete(a, d)) continue;
                    const int asked = a.price;
                    talked++;
                    bool bought = false, out = false;
                    for (int k = 0; k < 6 && !bought && !out; k++) {
                        const int was = a.price;
                        const auto r = Haggle(a, was * 88 / 100, true, true, d);
                        longest = std::max(longest, r.words.size());
                        Check(!r.words.empty() && a.price <= was && a.price >= asked / 2, "the price after an offer");
                        if (r.kind == Reply::kDeal) bought = true, Check(a.price == was * 88 / 100, "a deal at another price");
                        else if (r.kind == Reply::kInsulted) out = true, Check(HungUp(a.number), "an insulted seller still talks");
                        else if (r.kind == Reply::kCounter) counters++, Check(a.price < was, "a counter offer that is none");
                        else Check(a.price == was, "a refusal changes the price");
                        Check(k < 3 || a.firm || bought || out, "he haggles for ever");
                    }
                    deals += bought, gone += out;
                    if (!out && !a.spares) (a.honest ? honestOff : liarOff) += 100 - a.price * 100 / asked, (a.honest ? honestMen : liarMen)++;
                }
            std::cout << talked << " sellers: " << deals << " deals, " << counters << " counter offers, " << gone << " offended; off " << honestOff / honestMen << "% honest, " << liarOff / liarMen << "% liars; " << longest << " letters\n";
            Check(deals * 5 > talked && gone && gone * 6 < talked && counters && liarOff / liarMen > honestOff / honestMen, "how the sellers haggle");
            int insulted = 0, lowball = 0;
            for (auto& a : AdvertsOn(200, cars, d)) if (Complete(a, d)) lowball++, insulted += Haggle(a, a.price * 2 / 5, false, false, d).kind == Reply::kInsulted;
            std::cout << insulted << " of " << lowball << " are offended by 40%\n";
            Check(insulted * 2 > lowball && AdvertsOn(200, cars, d).size() == size_t(100 - insulted), "an insult");
            const auto before = AdvertsOn(200, cars, d);
            SetMarketStore(file); // the game starts again
            const auto after = AdvertsOn(200, cars, d);
            Check(before.size() == after.size() && std::equal(before.begin(), before.end(), after.begin(), [](const Advert& x, const Advert& y) { return x.number == y.number && x.price == y.price && x.firm == y.firm; }), "the talks are forgotten");
            // Through the page: down to a deal, and the money paid is the agreed one.
            for (uint32_t day = 300; day < 340; day += 10) {
                garage->count = 0, garage->currentCar = -1, garage->money = 900000;
                AdvertsPage h(*garage, day, d, pages, [](uint32_t, int kind) { return CommonPartName(kind); });
                const uint32_t number = h.Current()->number;
                const int asked = h.Current()->price;
                h.Inspect(), h.MoveOffer(-1), h.MoveOffer(-1);
                Check(h.Offer() > 0 && h.Offer() < asked && h.Current()->price == asked, "an offer");
                if (day == 300) save(h, "haggle-offer.png");
                const int offer = h.Offer();
                h.Accept();
                if (day == 300) save(h, "haggle-answer.png");
                Check(garage->count == 0 && h.Offer() == 0 && !h.Message().empty(), "an offer buys at once");
                if (HungUp(number)) { h.Accept(), Check(garage->count == 0 && h.Refused(), "a car of an offended man"); continue; }
                const int agreed = h.Current()->price;
                Check(agreed >= offer && agreed <= asked, "the agreed price");
                h.Accept();
                if (!garage->count) h.Accept();
                Check(garage->count == 1 && garage->money == 900000 - agreed && int(GarageCarAt(*garage, 0).value) == agreed, "paid the agreed price");
            }
            { // the test drive: what it shows brings the price down, a dead car stays where it is
                AdvertsPage h(*garage, 77, d, pages, [](uint32_t, int kind) { return CommonPartName(kind); });
                int drove = 0, dead = 0, faulty = 0, cheaper = 0;
                bool shot = false;
                const size_t all = AdvertsOn(77, cars, d).size();
                for (size_t k = 0; k < all; k++, h.Move(1)) {
                    const Advert a = *h.Current();
                    if (!h.CanDrive()) { dead += a.spares, Check(h.Refused(), "no drive without a reason"); continue; }
                    Check(!a.spares, "drove a dead car"), drove++;
                    h.Driven(false), Check(h.Refused(), "turned back");
                    h.Driven(true), Check(!h.Refused(), "came back");
                    const auto felt = FeltOf(a, d);
                    if (felt.empty()) continue;
                    faulty++;
                    Advert x = a, y = a;
                    x.number = y.number = 0x7F000000u + uint32_t(k) * 2, y.number++;
                    Haggle(x, a.price * 3 / 4, false, false, d), Haggle(y, a.price * 3 / 4, false, false, d, true), cheaper += y.price < x.price;
                    if (felt.size() > 2 && !shot) shot = true, save(h, "test-drive.png");
                }
                std::printf("test drive: %d drove, %d dead, %d with felt faults, %d cheaper for it\n", drove, dead, faulty, cheaper);
                Check(drove > 50 && dead > 0 && faulty > 5 && cheaper > 0, "test drives");
            }
            { // the player's own advert
                garage->count = 0, garage->currentCar = -1, garage->money = 100000;
                AdvertsPage h(*garage, 400, d, pages, [](uint32_t, int kind) { return CommonPartName(kind); });
                h.OpenWanted(), h.Move(3);
                const uint32_t want = h.ShownCar();
                h.Accept(), save(h, "wanted.png");
                Check(want && garage->money == 100000 && WantedOn(400).empty(), "an advert without asking");
                h.Accept(), h.Accept();
                Check(garage->money == 100000 - kWantedPrice && WantedOn(400).size() == 1 && h.Refused(), "one advert, one fee");
                for (int k = 0; k < 4; k++) h.Move(1), h.Accept(), h.Accept();
                Check(WantedOn(400).size() == size_t(kWantedAtOnce) && garage->money == 100000 - kWantedAtOnce * kWantedPrice, "too many adverts");
                Check(h.CloseWanted() && !h.CloseWanted(), "the way back");
                SetMarketStore(file);
                Check(WantedOn(400).size() == size_t(kWantedAtOnce) && WantedOn(399).empty() && WantedOn(400 + kWantedDays).empty(), "the paper forgets");
                size_t most = 0;
                for (uint32_t day = 400; day < 400 + uint32_t(kWantedDays); day++) {
                    size_t n = 0;
                    for (auto& a : AdvertsOn(day, cars, d)) if (a.answer) n += a.carId == want, Check(Complete(a, d), "an answer without a car");
                    Check(day > 400 || !n, "an answer on the first day"), Check(day < 404 || n, "no answer to the advert"), most = std::max(most, n);
                }
                Check(most >= 1 && most <= 3, "how many answers");
                AdvertsPage w(*garage, 408, d, pages, [](uint32_t, int kind) { return CommonPartName(kind); });
                Check(w.Current()->answer, "the answers do not come first");
                save(w, "wanted-answers.png"), w.OpenWanted(), save(w, "wanted-placed.png");
                w.CloseWanted();
                const uint32_t number = w.Current()->number;
                w.Accept(), w.Accept();
                Check(garage->count == 1 && AdvertSold(number), "an answer is not bought");
            }
            SetMarketStore({}), fs::remove(file);
        }
        { // the used cars of a dealer (used_lot.h), here without the disc's pages
            const auto doc = json::Parse([&] { const auto b = Bytes(dir + "/carparam/gt4_expansion.json"); return std::string(b.begin(), b.end()); }());
            std::vector<MenuPages::Dealer> dealers;
            const auto read = [&](const json::Value& v, int disc) {
                MenuPages::Dealer dealer;
                dealer.name = v.Require("name").AsString(), dealer.several = v.IntOr("several", 0) != 0, dealer.disc = disc, dealer.used = true;
                for (size_t i = 0; i < v.Require("makers").Size(); i++) dealer.makers.push_back(int(v.Require("makers").At(i).AsInt()));
                dealers.push_back(dealer);
            };
            for (size_t i = 0; i < doc.Require("dealers").Size(); i++) read(doc.Require("dealers").At(i), int(doc.Require("dealers").At(i).IntAt("maker")));
            for (size_t i = 0; i < doc.Require("districts").Size(); i++)
                for (size_t k = 0; k < doc.Require("districts").At(i).Require("signs").Size(); k++) read(doc.Require("districts").At(i).Require("signs").At(k), -1);
            std::set<uint32_t> sold; // everything a private seller or a dealer has
            for (const auto& c : cars) sold.insert(c.id);
            std::map<uint32_t, std::string> old;
            size_t specials = 0, checked = 0;
            for (const auto& dealer : dealers) {
                { // the special cars, always the same
                    auto rare = dealer;
                    rare.used = false, rare.special = true;
                    Showroom hall(*garage, d, pages, false, &rare, nullptr, {});
                    if (hall.Listed()) do {
                        const auto& c = *hall.Current();
                        Check(c.year < 2001 && c.price > 0 && sold.insert(c.id).second, "also sold elsewhere: " + c.name), specials++;
                    } while (hall.MoveCar(1));
                    for (const uint32_t id : DiscCarsOf(dealer, d, pages)) old[id] = dealer.name;
                }
                auto fresh = dealer;
                fresh.used = false;
                Showroom line(*garage, d, pages, false, &fresh, nullptr, {});
                std::set<uint32_t> first;
                if (line.Listed()) do Check(line.Current()->year > 2000 && first.insert(line.Current()->id).second, "an old car sold as new: " + line.Current()->name); while (line.MoveCar(1));
                const std::set<uint32_t> newCars = first;
                first.clear();
                for (uint32_t day = 0; day < 100; day += 10) {
                    Showroom lot(*garage, d, pages, false, &dealer, nullptr, {}, day);
                    if (!lot.Listed()) continue;
                    std::set<uint32_t> now;
                    do {
                        const auto& c = *lot.Current();
                        Check(!c.shortName.empty() && c.shortName != " ", "a used car without a name");
                        Check(c.year < 2001 && c.year >= 1999 && c.km >= 14000 && c.km <= 60000 && c.wear < .13 && !newCars.contains(c.id), "a car of the last years among the used: " + c.name);
                        Check(now.insert(c.id).second && c.paint >= 0 && (c.paints.empty() || size_t(c.paint) < c.paints.size()) && c.price >= SalePrice(d.tables, gt2::career::GarageCar{.carId = c.id}) && c.price < c.newPrice && !WithdrawnCar(c.id) && !lot.MovePaint(1), "a used " + c.name);
                    } while (lot.MoveCar(1));
                    first.insert(now.begin(), now.end());
                }
                checked += first.size(), sold.insert(first.begin(), first.end()), sold.insert(newCars.begin(), newCars.end());
                Showroom a(*garage, d, pages, false, &dealer, &colours, {}, 41), b(*garage, d, pages, false, &dealer, &colours, {}, 49);
                Check(a.Used() && a.Listed() == b.Listed() && (!a.Listed() || a.Current()->price == b.Current()->price), "the prices change within ten days");
                if (std::getenv("GT2_LIST_USED") && a.Listed()) do std::printf("   %s %d %d hp: %d of %d\n", a.Current()->name.c_str(), a.Current()->year, a.Current()->power, a.Current()->price, a.Current()->newPrice); while (a.MoveCar(1));
                for (const char* n : {"BMW", "Volvo", "Tuners"}) if (dealer.name == n) a.OfferOther(), save(a, std::string("used-") + n + ".png");
                if (dealer.name != "BMW") continue;
                garage->count = 0, garage->currentCar = -1, garage->money = 1000000;
                const auto c = *b.Current();
                b.Accept();
                Check(garage->count == 0, "a used car bought without asking");
                b.Accept();
                Check(garage->count == 1 && garage->money == 1000000 - c.price && GarageCarAt(*garage, 0).carId == c.id && GarageCarAt(*garage, 0).paint == c.paints[size_t(c.paint)], "the used car is not bought");
                Check(std::abs(gt2::career::history::Km(GarageCarAt(*garage, 0)) - c.km) < 100 && gt2::wear::Of(GarageCarAt(*garage, 0).config).engine > 0, "its km and wear");
            }
            for (const auto& c : pages.ShowroomCars())
                if (!c.twin && c.make != pages.ShowroomOwnBrand()) old[c.id] = c.make;
            for (const auto& [id, make] : old) Check(sold.contains(id), "nobody sells " + d.cars.Find(id)->name + " of " + make);
            std::cout << specials << " special cars, " << checked << " checked used ones\n";
        }
        std::cout << "showroom checks passed: " << own << " own, " << all << " cars, " << s.Makes().size() - 1 << " makers\n";
        return 0;
    } catch (const std::exception& e) {
        std::cerr << "FAIL " << e.what() << "\n";
        return 1;
    }
}
