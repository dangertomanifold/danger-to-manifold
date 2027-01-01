// The body shop: argv[1] = the pack's assets folder, argv[2] = a folder for the pictures.
#include "../tools/gt2game/body_page.h"
#include "game/career/tuning.h"
#include "gt2export/png_writer.h"
#include "gt2formats/car_info.h"
#include "gt2formats/gtmode_tables.h"
#include "gt2formats/special_paint.h"
#include "gt2formats/translate.h"
#include <algorithm>
#include <cstddef>
#include <cstring>
#include <fstream>
#include <iostream>
#include <iterator>
#include <set>
using namespace gt2;
using namespace gt2::career;
using gt2game::BodyShop;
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
        Check(argc > 2, "assets folder, picture folder");
        const std::string dir = argv[1];
        CareerData d{CarParamTables(Bytes(dir + "/carparam/usa_gtmode_data.dat.gz")), CarInfoDirectory(Bytes(dir + "/.carinfoa")), GtModeRaceData(Gtdt({0, 0, 0, 2, 2, 2}))};
        d.strict = false;
        d.exe.base = 0x80092000u, d.exe.bytes.assign(0x1000, 0);
        const CarColorNames colours(Bytes(dir + "/.carcolor"), Bytes(dir + "/.cclatain"));
        MenuPages names;
        names.LoadShowroom(Bytes(dir + "/carparam/gt4_expansion.json"));
        // The body kits' names, as MenuPages::LoadExpansion takes them.
        const uint32_t kitCar = PackCarId("zbc3n");
        for (int i = 0; i < 5; i++) names.SetPartText(kitCar, 0x40 + i, {i == 0 ? "Stock Body" : i == 1 ? "M-Tech II Body Kit" : "Maxton Design Body Kit", "", "kit-mtech"});

        auto garage = std::make_unique<GarageBlock>();
        garage->currentCar = -1;
        std::vector<uint8_t> scratch(0x400, 0);
        const auto save = [&](const BodyShop& s, const std::string& n) {
            const auto px = s.Draw();
            std::vector<uint8_t> b(px.size() * 4);
            std::memcpy(b.data(), px.data(), b.size());
            WritePngRgba(std::string(argv[2]) + "/" + n, 1280, 720, b);
        };
        const auto enter = [&](BodyShop& s, BodyShop::Room room) {
            while (s.Move(0, -1) || s.Move(-1, 0)) {}
            const auto& doors = s.Doors(); // two in a row; two alone lie one above the other
            const auto at = size_t(std::find(doors.begin(), doors.end(), room) - doors.begin());
            Check(at < doors.size(), "no such door");
            const size_t wide = doors.size() == 2 ? 1 : 2;
            for (size_t i = 0; i < at / wide; i++) Check(s.Move(0, 1), "the door below");
            if (at % wide) Check(s.Move(1, 0), "the door on the right");
            Check(s.Accept() == room && s.Where() == (room == BodyShop::kPaint ? BodyShop::kDoors : room), "a door");
        };
        const auto find = [&](BodyShop& s, uint8_t id) { // the colour in the grid
            while (s.Move(-1, 0)) {}
            while (s.Shown().colours[size_t(s.Paint())].id != id) Check(s.Move(1, 0), "a colour out of reach");
        };
        int styled = 0, cars = 0, single = 0, racing = 0, bodies = 0, sprays = 0;
        bool pictured = false;
        std::set<uint32_t> done;
        std::string most, racer;
        size_t mostColours = 0;
        for (size_t at = 0; at < d.tables.RowCount(30); at++) {
            uint32_t id;
            std::memcpy(&id, d.tables.Row(30, uint32_t(at)).data(), 4);
            const auto* info = d.cars.Find(id);
            if (!info || !CatalogueCarConfig(d.tables, id) || !done.insert(id).second) continue;
            const std::string name = UnpackCarId(id);
            garage->count = 0, garage->money = 100'000'000;
            auto sheet = std::make_unique<TuneSheet>();
            Check(BuyCar(*garage, id, info->paintIds.at(0), 0, d, *sheet, BuildScratch{scratch.data()}) == 1, "buying " + name);
            career::GarageCar& car = GarageCarAt(*garage, 0);
            BodyShop s(*garage, 0, d, names, &colours);
            Check(s.Bodies()[0].model == car.modelId && s.Fitted() == 0 && s.Paint() == 0 && !s.Leave(), "opens on the car: " + name);
            Check(s.Accept() == BodyShop::kPaint && s.Where() == BodyShop::kDoors, "the wheels' paint is first");
            Check(s.Doors().back() == BodyShop::kColours && s.Move(0, 1) && !s.Move(0, 1) && s.Move(0, -1) && !s.Move(0, -1) && !s.Move(-1, 0), "the ways between the doors");
            Check(s.Accept() == BodyShop::kPaint, "back at the first door");
            cars++, single += s.Shown().colours.size() == 1;
            if (s.Shown().colours.size() > mostColours) mostColours = s.Shown().colours.size(), most = name;

            // Every colour: paid once, and nothing of the car but its paint changes.
            enter(s, BodyShop::kColours);
            Check(s.Price() == 0, "the car's own colour costs nothing"), s.Accept();
            Check(garage->money == 100'000'000 && !s.Refused(), "the same colour again: " + name);
            const auto list = s.Shown().colours;
            for (size_t i = 1; i < list.size(); i++) {
                career::GarageCar expected = car;
                const int32_t money = garage->money;
                find(s, list[i].id);
                s.Accept();
                Check(std::memcmp(&expected, &car, sizeof car) == 0 && garage->money == money, "resprayed without asking: " + name);
                s.Accept();
                expected.paint = list[i].id;
                Check(std::memcmp(&expected, &car, sizeof car) == 0 && garage->money == money - BodyShop::kRespray, "respray of " + name);
                Check(d.cars.Find(car.modelId)->PaintIndex(uint8_t(car.paint)) == int(i) && s.Paint() == int(i), "the game's colour of " + name);
                sprays++;
            }
            if (list.size() > 1) {
                garage->money = 100;
                const uint32_t before = car.paint;
                find(s, list[0].id), s.Accept(), s.Accept();
                Check(s.Refused() && car.paint == before && garage->money == 100, "a respray on credit");
                garage->money = 100'000'000;
            }
            // The iconic colours: paid once, only the paint's word changes, and its letter stays for whatever reads that alone.
            Check(!s.Iconic() && s.TurnTab(1) && s.Iconic() && !s.TurnTab(1), "the tab of the iconic colours");
            if (list.size() > 1) {
                const career::GarageCar factory = car;
                const auto& shelf = BodyShop::IconicColours();
                Check(shelf.size() == special::kSpecials.size() && shelf[0].name == "Nardo Grey", "the shelf");
                for (size_t i = 0; i < shelf.size(); i += cars % 50 == 1 ? 1 : 11) {
                    while (s.Move(-1, 0)) {}
                    for (size_t k = 0; k < i; k++) Check(s.Move(1, 0), "an iconic colour out of reach");
                    Check(special::IndexNumber(uint32_t(s.Paint())) == shelf[i].number && s.Price() == BodyShop::kIconicRespray, "an iconic colour tried on: " + name);
                    const int32_t money = garage->money;
                    s.Accept();
                    Check(garage->money == money && s.Price(), "an iconic colour without asking");
                    s.Accept();
                    career::GarageCar expected = factory;
                    expected.paint = special::With(factory.paint, shelf[i].number);
                    Check(garage->money == money - BodyShop::kIconicRespray && std::memcmp(&expected, &car, sizeof car) == 0 && uint8_t(car.paint) == uint8_t(factory.paint), "an iconic colour: " + name);
                    Check(s.Paint() == int(info->ShownPaint(car.paint)) && !s.Price(), "what the other pages show");
                    s.Accept();
                    Check(garage->money == money - BodyShop::kIconicRespray, "the same iconic colour again");
                }
                s.SetTakesIconic(car.modelId, false);
                while (s.Move(-1, 0)) {}
                const int32_t money = garage->money;
                const uint32_t worn = car.paint;
                s.Accept();
                Check(s.Refused() && garage->money == money && car.paint == worn, "a body that takes none");
                s.SetTakesIconic(car.modelId, true);
                s.Leave(), enter(s, BodyShop::kColours);
                Check(s.Iconic() && s.Paint() == int(info->ShownPaint(worn)), "opens on the iconic colour of the car");
                // Back to the very factory colour that is under it.
                Check(s.TurnTab(-1) && s.Price() == BodyShop::kRespray && special::IndexNumber(uint32_t(s.Paint())) == 0, "the factory colour under it");
                s.Accept(), s.Accept();
                Check(std::memcmp(&factory, &car, sizeof car) == 0, "the factory colour again: " + name);
                // The tabs from the keys alone.
                while (s.Move(0, -1)) {}
                Check(s.Move(1, 0) && s.Iconic() && !s.Move(1, 0) && s.Move(-1, 0) && !s.Iconic() && s.Move(0, 1), "the tabs from the keys");
            } else {
                s.Accept();
                Check(s.Refused(), "a body of one paint"), s.TurnTab(-1);
            }
            Check(s.Leave() && s.Where() == BodyShop::kDoors, "back to the doors");

            const bool has = PartRow(d.tables, 0x22, id) >= 0;
            Check(has == (s.Bodies().size() > 1) && has == (std::count(s.Doors().begin(), s.Doors().end(), BodyShop::kBodies) == 1), "the bodies' door: " + name);
            // What a model takes is the 3D view's to say; here one car in ten takes everything, the others only what is named for them.
            const uint32_t kinds = cars % 10 == 1 ? 0xFFu : 0u;
            s.SetStylingKinds(id, kinds);
            const auto parts = styling::PartsOf(id, kinds);
            Check(!parts.empty() == (std::count(s.Doors().begin(), s.Doors().end(), BodyShop::kStyling) == 1) && s.Doors().size() == 2 + size_t(has) + size_t(!parts.empty()), "the Styling door: " + name);
            Check(!kinds || parts.size() >= std::size(styling::kParts) - 1, "every part is offered");
            uint32_t others = 0; // the parts already on the car, which nothing after them may touch
            for (size_t p = 0; p < parts.size(); p++) for (int o = 1; o <= int(parts[p]->options.size()); o++) {
                const styling::Part& part = *parts[p];
                const styling::Option& option = part.options[size_t(o - 1)];
                const std::string what = name + " " + option.name;
                enter(s, BodyShop::kStyling);
                while (s.Move(0, -1)) {}
                for (size_t i = 0; i < p; i++) Check(s.Move(0, 1), "the next part");
                Check(s.Option() == o - 1, "the cursor stands on what is fitted: " + what);
                Check(s.Move(1, 0) && s.Option() == o, "the next option: " + what);
                Check(styling::Fitted(s.Styling(), part) == o && styling::Fitted(StylingBits(car.config), part) == o - 1 && s.Price() == option.price, "an option is tried on, not bought: " + what);
                career::GarageCar before = car;
                garage->money = option.price - 1, s.Accept();
                Check(s.Refused() && garage->money == option.price - 1 && std::memcmp(&before, &car, sizeof car) == 0, "a part on credit");
                garage->money = 100'000, s.Accept();
                Check(garage->money == 100'000 && std::memcmp(&before, &car, sizeof car) == 0, "a part bought without asking");
                s.Accept();
                Check(garage->money == 100'000 - option.price && styling::Fitted(StylingBits(car.config), part) == o && s.Price() == 0, "buying a part: " + what);
                career::GarageCar rest = car;
                rest.config.word38 = before.config.word38;
                Check(std::memcmp(&before, &rest, sizeof car) == 0, "a part changes nothing else: " + what);
                Check(styling::With(StylingBits(car.config), part, 0) == others, "the other parts stay as they are: " + what);
                Check(CarStanceOf(d.tables, car.config).styling == StylingBits(car.config) && !PowerCapOf(car.config), "the part reaches the pictures");
                Check((LookOf(d.tables, car.config) >> kLookStyling) == (StylingBits(car.config) & styling::kModelBits), "and the car's model");
                CarConfig race = car.config; // the race's power cap beside it, and back
                SetPowerCap(race, 187);
                Check(PowerCapOf(race) == 187 && StylingBits(race) == StylingBits(car.config), "the cap and the parts together");
                s.Leave();
                Check(s.Styling() == StylingBits(car.config), "outside the room the car is as it is");
                if (o < int(part.options.size())) { styled++; continue; }
                // Off for nothing; on again after loading the save: Angel Eyes are the owner's, a film is bought anew.
                BodyShop later(*garage, 0, d, names, &colours);
                later.SetStylingKinds(id, kinds);
                enter(later, BodyShop::kStyling);
                for (size_t i = 0; i < p; i++) later.Move(0, 1);
                Check(later.Option() == o && later.Move(1, 0) && later.Option() == 0 && later.Price() == 0, "back to stock: " + what);
                later.Accept();
                Check(!styling::Fitted(StylingBits(car.config), part) && garage->money == 100'000 - option.price, "taking a part off: " + what);
                Check(later.Move(-1, 0) && later.Price() == (part.bought ? 0 : option.price), "the price of fitting it again: " + what);
                garage->money = 100'000, later.Accept();
                if (!part.bought) later.Accept();
                Check(styling::Fitted(StylingBits(car.config), part) == o && garage->money == 100'000 - (part.bought ? 0 : option.price), "fitting it again: " + what);
                others = StylingBits(car.config), styled++;
                s.SetStylingKinds(id, kinds);
            }
            garage->money = 100'000'000;
            if (!has) continue;
            racing++;
            enter(s, BodyShop::kBodies);
            Check(s.Move(0, 1), "a racing body");
            const bool gt4 = name[0] == 'z';
            if (!gt4 && PartRow(d.tables, 0x14, id) >= 0) {
                s.Accept();
                Check(s.Refused() && !PartOwned(car, 0x22), "a racing body before the stripped shell: " + name);
            }
            for (const int k : {0x12, 0x13, 0x14}) if (PartRow(d.tables, k, id) >= 0) BuyPart(*garage, 0, k, d.tables);
            if (!gt4 && PartRow(d.tables, 0x14, id) < 0) continue; // cannot be bought in the original either
            const int32_t money = garage->money, price = s.Price();
            Check(price == PartPrice(d.tables, id, 0x22), "price of the bodies: " + name);
            const uint32_t own = car.modelId;
            for (size_t b = 1; b < s.Bodies().size(); b++) {
                while (s.Move(0, -1)) {}
                for (size_t i = 0; i < b; i++) s.Move(0, 1);
                Check(s.Model() == s.Bodies()[b].model && !s.Shown().colours.empty(), "a body without colours: " + name);
                s.Move(1, 0);
                const uint8_t livery = s.Shown().colours[size_t(s.Paint())].id;
                s.Accept(), s.Accept();
                Check(!s.Refused() && car.modelId == s.Bodies()[b].model && car.paint == livery && s.Fitted() == int(b), "fitting a body: " + name + " " + s.Message());
                Check(garage->money == money - price && car.carId == id && (car.powerFlags & 0x8000), "paid once: " + name);
                bodies++;
            }
            // A livery on its own, then the car's own body again.
            if (s.Shown().colours.size() > 1) {
                if (!pictured && !gt4 && s.Bodies().size() > 1 && s.Shown().colours.size() > 3) s.Move(1, 0), save(s, "body-racing.png"), pictured = true, racer = name, s.Move(-1, 0);
                const int32_t had = garage->money;
                s.Move(1, 0), s.Accept(), s.Accept();
                Check(garage->money == had - BodyShop::kRespray && s.Paint() != -1 && !s.Refused(), "a livery: " + name);
            }
            while (s.Move(0, -1)) {}
            s.Accept(), s.Accept();
            Check(car.modelId == own && !(car.powerFlags & 0x8000) && s.Fitted() == 0, "back to the stock body: " + name);
            BodyShop again(*garage, 0, d, names, &colours);
            Check(again.Bodies().size() == s.Bodies().size() && again.Fitted() == 0, "the shop once more");
        }
        // Pictures.
        const auto open = [&](const std::string& id) {
            garage->count = 0, garage->money = 250'000;
            auto sheet = std::make_unique<TuneSheet>();
            const uint32_t car = PackCarId(id);
            Check(BuyCar(*garage, car, d.cars.Find(car)->paintIds.at(0), 0, d, *sheet, BuildScratch{scratch.data()}) == 1, "buying " + id);
            return BodyShop(*garage, 0, d, names, &colours);
        };
        {
            BodyShop s = open("zbc3n");
            save(s, "body-doors.png");
            enter(s, BodyShop::kColours), s.Move(1, 0), s.Accept(), save(s, "body-colours.png"), s.Leave(), save(s, "body-doors-colours.png");
            career::GarageCar& own = GarageCarAt(*garage, 0);
            enter(s, BodyShop::kColours), s.TurnTab(1), save(s, "body-iconic-first.png"), s.Move(1, 0), s.Move(1, 0), s.Accept(), save(s, "body-iconic.png"), s.Accept(), save(s, "body-iconic-on.png");
            while (s.Move(0, -1)) {}
            save(s, "body-iconic-tabs.png"), s.SetTakesIconic(own.modelId, false), save(s, "body-iconic-none.png"), s.SetTakesIconic(own.modelId, true), s.Leave(), save(s, "body-doors-iconic.png");
            lang::Use(lang::Language::kPolish);
            save(s, "body-doors-iconic-pl.png"), enter(s, BodyShop::kColours), save(s, "body-iconic-pl.png"), s.SetTakesIconic(own.modelId, false), save(s, "body-iconic-none-pl.png"), s.SetTakesIconic(own.modelId, true), s.Leave();
            lang::Use(lang::Language::kEnglish);
            const uint32_t iconic = special::NumberOf(own.paint);
            if (s.Bodies().size() > 1) { // a kit is painted in the car's colour
                enter(s, BodyShop::kBodies), s.Move(0, 1), s.Accept(), s.Accept();
                Check(!s.Refused() && s.Fitted() == 1 && iconic == 3 && special::NumberOf(own.paint) == iconic, "the iconic colour on a body kit");
                s.Move(0, -1), s.Accept(), s.Accept(), s.Leave();
                Check(s.Fitted() == 0 && special::NumberOf(own.paint) == iconic, "and on the stock body again");
            }
            if (s.Bodies().size() > 1) enter(s, BodyShop::kBodies), s.Move(0, 1), save(s, "body-kits.png"), s.Leave(), save(s, "body-doors-kits.png");
        }
        for (const std::string car : {"zbe8n", "zbf8n"}) if (d.cars.Find(PackCarId(car))) {
            BodyShop s = open(car);
            s.SetStylingKinds(PackCarId(car), 0xFF), enter(s, BodyShop::kStyling), save(s, "body-styling-" + car + ".png"), s.Move(1, 0), s.Accept(), s.Accept(), save(s, "body-styling-on-" + car + ".png"), s.Leave(), save(s, "body-doors-styling-" + car + ".png");
            if (s.Bodies().size() < 2) continue; // the part stays under a body kit
            career::GarageCar& own = GarageCarAt(*garage, 0);
            enter(s, BodyShop::kBodies), s.Move(0, 1), s.Accept(), s.Accept();
            Check(!s.Refused() && s.Fitted() == 1 && StylingBits(own.config) == 3 && !styling::PartsOf(own.modelId, 0).empty(), "the part under a body kit: " + car + " " + s.Message());
        }
        { // v184's saves: 1 = Angel Eyes bought and off, 3 = on. And no part's bits run into another's.
            CarConfig v184{};
            v184.word38 = 0x4003;
            const styling::Part& rings = styling::PartOf(styling::Kind::kAngelEyes);
            Check(styling::Fitted(StylingBits(v184), rings) == 1 && !LookOf(d.tables, v184), "Angel Eyes of v184");
            v184.word38 = 0x4001;
            Check(!styling::Fitted(StylingBits(v184), rings) && !styling::Price(StylingBits(v184), rings, 1), "Angel Eyes of v184, off");
            uint32_t taken = 0;
            for (const auto& part : styling::kParts) {
                const uint32_t bits = ((1u << part.width) - 1) << part.shift;
                Check(!(taken & bits) && bits < 0x4000, "the bits of the parts"), taken |= bits;
                for (const auto& o : part.options) Check(o.value > 0 && o.value < 1 << part.width && o.price > 0, "an option's value");
            }
        }
        { // A save from before the parts: the row of the wheels' table, a cap of a race.
            CarConfig old{};
            for (int row = 0; row < 0x4000; row++) { old.word38 = uint16_t(row); Check(!StylingBits(old) && !PowerCapOf(old), "an old save"); }
            SetPowerCap(old, 300);
            Check(PowerCapOf(old) == 300 && !StylingBits(old), "a cap without parts");
            old.word38 = uint16_t(0x4000 | 0x3FFF);
            Check(StylingBits(old) == 0x01C3 && !(LookOf(d.tables, old) >> kLookStyling & 0x3E3C), "the withdrawn parts of v194 are gone");
            for (const int bits : {0x1030, 0x0004, 0x0E00, 0x0200, 0x2000, 0x3E3C}) { // tint and mirrors, spoiler, strips, rails, all
                old.word38 = uint16_t(0x4000 | bits);
                Check(!StylingBits(old) && !LookOf(d.tables, old) && !CarStanceOf(d.tables, old).styling, "a car that had nothing else is as from the factory");
            }
            old.word38 = uint16_t(0x4000 | 0x2E04 | 3), SetStylingBits(old, StylingBits(old)), Check(old.word38 == 0x4003, "and its Angel Eyes stay");
            old.word38 = 0, SetStylingBits(old, 3), old.flags |= 1;
            Check(!StylingBits(old), "a rival has no parts");
        }
        if (!racer.empty()) {
            BodyShop s = open(racer);
            s.Move(1, 0), save(s, "body-doors-racing.png");
        }
        {
            BodyShop s = open(most);
            save(s, "body-doors-most.png"), enter(s, BodyShop::kColours), save(s, "body-most.png");
        }
        std::printf("body shop ok: %d cars (%d of one colour), %d resprays, %d cars with %d bodies, at most %zu colours, %d Styling parts\n", cars, single, sprays, racing, bodies, mostColours, styled);
        Check(styled >= 2, "no Styling parts were tried");
        return 0;
    } catch (const std::exception& e) {
        std::cerr << "body shop checks: " << e.what() << "\n";
        return 1;
    }
}
