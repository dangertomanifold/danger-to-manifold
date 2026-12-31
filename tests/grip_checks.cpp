// What a car holds on the test pad, before and after a change, and the width of the tyres. Needs the disc
// (GT2_CAR_EXPANSION = the pack): argv[1] = the disc's .bin, [2] = a folder for the pictures.
#include "../tools/gt2game/grip_test.h"
#include "../tools/gt2game/parts_page.h"
#include "../tools/gt2game/race_common.h"
#include "game/career/tuning.h"
#include "game/menu/menu_runtime.h"
#include "game/pc_features.h"
#include "gt2export/png_writer.h"
#include "gt2formats/car_info.h"
#include "gt2formats/gtmode_tables.h"
#include "gt2formats/png_reader.h"
#include "gt2formats/tyre_width.h"
#include "gt2vfs/disc_image.h"
#include "gt2vfs/gtfs.h"
#include <chrono>
#include <cstring>
#include <algorithm>
#include <iostream>
#include <map>
#include <set>

using namespace gt2;
using namespace gt2::career;
using gt2game::GripFigures;
using gt2game::PartsShop;
static void Check(bool ok, const std::string& what) { if (!ok) throw std::runtime_error(what); }

static void Print(const std::string& what, const GripFigures& f) {
    std::printf("%-28s %.3f g  %.3f g  %.1f m  %.2f s  %.0f %%\n", what.c_str(), f.corner[0], f.corner[1], f.braking, f.to100, f.throttle);
}

int main(int argc, char** argv) {
    try {
        Check(argc > 2, "arguments");
        const DiscImage disc(argv[1]);
        const GtfsVolume vol(disc);
        const MenuPages pages = MenuPages::Load(vol);
        const menu::MenuData data = menu::MenuData::Load(disc, vol);
        const auto& t = data.career.tables;
        gt2game::GripPad pad(disc, vol, t);

        // The byte of the widths: every pair comes back, and a car without one builds the record it always did.
        for (int f = tyres::kNarrowest; f <= tyres::kWidest; f++)
            for (int r = tyres::kNarrowest; r <= tyres::kWidest; r++) {
                CarConfig c{};
                c.byte4F = 40;
                tyres::Fit(c, 0, f), tyres::Fit(c, 1, r);
                Check(tyres::Steps(c, 0) == f && tyres::Steps(c, 1) == r && (tyres::Chosen(c.byte4F) == (f || r)), "a pair of widths");
            }
        for (const uint8_t stock : {0, 20, 30, 40, 50, 255}) {
            CarConfig c{};
            c.byte4F = stock;
            Check(!tyres::Chosen(c.byte4F), "a stock byte taken for a width");
        }
        int cars = 0;
        for (size_t row = 0; row < t.RowCount(kCarCatalogueTable); row++) { // no car of the catalogue comes with one
            uint32_t id;
            std::memcpy(&id, t.Row(kCarCatalogueTable, row).data(), 4);
            if (const auto c = CatalogueCarConfig(t, id)) Check(!tyres::Chosen(c->byte4F), "a catalogue car with our width"), cars++;
        }
        Check(cars > 500, "too few cars");

        for (const int street : {0, 1})
            for (const char* name : {"zbc3n", "n234n", "zft6n", "hnsrn"}) {
                pc::streetPhysics = street;
                const auto stock = CatalogueCarConfig(t, PackCarId(name));
                if (!stock) { std::printf("no %s\n", name); continue; }
                const std::string who = std::string(name) + (street ? " street " : " gt2 ");
                const auto with = [&](int f, int r) { CarConfig c = *stock; tyres::Fit(c, 0, f), tyres::Fit(c, 1, r); return pad.Of(c); };
                const auto start = std::chrono::steady_clock::now();
                const GripFigures now = pad.Of(*stock), narrow = with(-2, -2), wide = with(4, 4), rear = with(0, 4);
                const double ms = std::chrono::duration<double, std::milli>(std::chrono::steady_clock::now() - start).count() / 4;
                Print(who + "stock", now), Print(who + "-20 mm", narrow), Print(who + "+40 mm", wide), Print(who + "rear +40 mm", rear);
                std::printf("%.0f ms a car\n", ms);
                Check(now.measured && now.corner[0] > .5 && now.corner[0] < 2.5 && now.braking > 15 && now.braking < 70, who + "figures out of this world");
                Check(narrow.braking > now.braking && now.braking > wide.braking, who + "wider tyres do not brake better");
                if (!street) Check(narrow.corner[0] < now.corner[0] && now.corner[0] < wide.corner[0], who + "wider tyres do not hold better");
                Check(pad.Of(*stock).corner[0] == now.corner[0], who + "not the same twice");
            }
        pc::streetPhysics = false;

        // The shop: the tyres of a car, a compound, and the two widths.
        auto held = std::make_unique<CareerState>(NewCareer({}));
        CareerState& state = *held;
        state.garage.money = 200000;
        const uint32_t id = PackCarId("zbc3n");
        const std::array<uint8_t, 7> none{};
        std::vector<uint8_t> scratch(0x400);
        Check(AppendGarageCar(state.garage, id, 0, *CatalogueCarConfig(t, id), 0, false, false, none.data(), t, BuildScratch{scratch.data()}), "no car");
        state.garage.currentCar = 0;
        const auto pictures = [&](const std::string& n) {
            gt2game::PartPicture o;
            try {
                const auto p = DecodePng(vol.Read("carparam/parts/" + n + ".png"));
                o.width = p.width, o.height = p.height, o.px.resize(p.rgba.size() / 4);
                std::memcpy(o.px.data(), p.rgba.data(), p.rgba.size());
            } catch (const std::exception&) {}
            return o;
        };
        const auto open = [&](int kind) { return PartsShop(state.garage, 0, kind, data.career, pages, "BMW 330Ci", pictures, [&](const CarConfig& c, bool tuned) { return pad.Of(c, tuned); }); };
        const auto save = [&](PartsShop& s, const std::string& n) {
            const auto px = s.Draw();
            std::vector<uint8_t> b(px.size() * 4);
            std::memcpy(b.data(), px.data(), b.size());
            WritePngRgba(std::string(argv[2]) + "/" + n, 1280, 720, b);
        };
        const auto at = [&](PartsShop& s) -> const PartsShop::Part& { return s.Parts()[size_t(s.Selected())]; };
        auto& car = GarageCarAt(state.garage, 0);
        const auto compound = [&](int kind) {
            auto s = open(kind);
            GripFigures now, after;
            Check(at(s).kind == kind && s.GripOf(at(s), now, after), "no grip for a part");
            Print("part " + std::to_string(kind), after);
            return after;
        };
        { auto s = open(0x2A); save(s, "grip-tyres.png"); }
        Check(compound(0x28).braking > compound(0x2A).braking && compound(0x28).corner[0] < compound(0x2A).corner[0], "softer tyres hold less");
        { auto s = open(0x2E); GripFigures now, after; Check(s.GripOf(at(s), now, after), "no grip for a turbo"); Print("before the turbo", now), Print("turbo", after); save(s, "grip-turbo.png"); Check(after.throttle < now.throttle && after.to100 < now.to100, "a turbo leaves the traction alone"); save(s, "grip-turbo.png"); }
        {
            auto s = open(0x2A);
            Check(!s.Resize(1), "a compound has no width to choose");
            const int32_t money = state.garage.money;
            while (at(s).kind != 0x69) Check(s.Move(1), "no width of the rear tyres");
            Check(at(s).fitted && at(s).size == 0, "the stock size is not on the car");
            for (int i = 0; i < 3; i++) Check(s.Resize(1), "wider");
            GripFigures now, after;
            Check(!at(s).fitted && at(s).price > 0 && s.GripOf(at(s), now, after) && after.braking < now.braking, "a wider rear tyre");
            save(s, "grip-width.png");
            const int price = at(s).price;
            Check(!s.Accept() && state.garage.money == money && s.Accept() && state.garage.money == money - price && at(s).fitted, "not bought: " + s.Message());
            Check(tyres::Steps(car.config, 1) == 3 && tyres::Steps(car.config, 0) == 0, "the wrong axle");
            save(s, "grip-width-fitted.png");
            const uint8_t kept = car.config.byte4F;
            { auto b = open(0x2A); b.Accept(), Check(b.Accept() && car.config.byte4F == kept, "another compound forgot the width"); }
            { auto b = open(0x23); b.Accept(), Check(b.Accept() && car.config.byte4F == kept, "a suspension forgot the width"); }
            MarkGarageForDyno(state.garage, t);
            Check(car.config.byte4F == kept, "loading the garage forgot the width");
            while (s.Resize(1)) {}
            Check(at(s).size == tyres::kWidest, "too wide");
            while (s.Resize(-1)) {}
            Check(at(s).size == tyres::kNarrowest, "too narrow");
            s.Resize(1), s.Resize(1);
            Check(at(s).price == 0 && !s.Accept() && s.Accept() && !tyres::Chosen(car.config.byte4F), "back to the stock size");
            state.garage.money = 1;
            s.Resize(1);
            Check(!s.Accept() && s.Refused() && !tyres::Chosen(car.config.byte4F), "a width on credit");
            state.garage.money = 200000;
        }
        // The four signs of the Tires page: each opens its own tyres, and the widths.
        for (const auto& [sign, kinds] : {std::pair{0x27, std::set{0x27}}, {0x28, {0x28, 0x29, 0x2A, 0x2B}}, {0x2C, {0x2C}}, {0x2D, {0x2D}}}) {
            auto s = open(sign);
            std::set<int> on;
            for (const auto& p : s.Parts()) if (p.kind < 0x68) on.insert(p.kind); else Check(p.kind <= 0x69, "a strange part among the tyres");
            Check(std::includes(kinds.begin(), kinds.end(), on.begin(), on.end()) && s.Parts().size() == on.size() + 2, "tyres of another sign");
            std::printf("sign %d: %zu parts\n", sign, s.Parts().size());
            save(s, "tyres-" + std::to_string(sign) + ".png");
        }
        // No part under two signs of a department, but for the widths of the tyres.
        for (uint32_t department = MenuPages::kTuningDepartment; department < MenuPages::kTuningDepartment + 8; department++) {
            std::map<int, uint32_t> seen;
            int signs = 0;
            for (const MenuItem& item : pages.Page(department).items) {
                if (item.Type() != 0 || item.Target() < 0x600 || item.Target() >= 0x800) continue;
                const int kind = PartKindOfPage(pages.Page(item.Target()));
                Check(kind >= 0, "a sign without a part");
                auto s = open(kind);
                for (const auto& p : s.Parts()) if (p.kind != 0x68 && p.kind != 0x69) Check(seen.try_emplace(p.kind, item.Target()).second, "part " + std::to_string(p.kind) + " under two signs");
                signs++;
            }
            std::printf("department %X: %d signs, %zu parts\n", department, signs, seen.size());
        }
        { auto s = open(0x25); save(s, "suspension-pro.png"); }
        { auto s = open(0x23); save(s, "suspension-kits.png"); }
        { auto s = open(PartsShop::kAll); while (s.Groups()[size_t(s.CurrentGroup())].name != "Tyres") s.MoveGroup(1); while (at(s).kind != 0x68) Check(s.Move(1), "no width in the big shop"); s.Resize(2); save(s, "grip-tuning-shop.png"); }
        std::cout << "grip checks passed\n";
        return 0;
    } catch (const std::exception& e) {
        std::cerr << e.what() << "\n";
        return 1;
    }
}
