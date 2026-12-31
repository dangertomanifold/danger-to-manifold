// The wheel shop: argv[1] = the pack's assets folder, argv[2] = a folder for the pictures.
#include "../tools/gt2game/rim_picture.h"
#include "../tools/gt2game/rim_styles.h"
#include "../tools/gt2game/wheel_page.h"
#include "game/career/tuning.h"
#include "gt2export/png_writer.h"
#include "gt2formats/car_info.h"
#include "gt2formats/gtmode_tables.h"
#include "gt2formats/png_reader.h"
#include "gt2view/gt4_cabin_geometry.h"
#include <cmath>
#include <cstring>
#include <filesystem>
#include <fstream>
#include <iostream>
#include <iterator>
#include <map>
using namespace gt2;
using namespace gt2::career;
using gt2game::WheelShop;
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

        // The list, as rims::LoadList reads it, and every 3D rim.
        std::vector<rims::Entry> list;
        std::ifstream text(dir + "/carparam/rims/rims.txt");
        size_t models = 0, vertices = 0;
        for (std::string line; std::getline(text, line);) {
            const size_t a = line.find('\t'), c = line.find('\t', a + 1);
            Check(a != std::string::npos && c != std::string::npos, "list: " + line);
            rims::Entry e{line.substr(0, a), line.substr(a + 1, c - a - 1), line.substr(c + 1)};
            e.model = e.file.ends_with(".rim");
            if (e.model) {
                char name[16];
                std::snprintf(name, sizeof name, "%03u.rim", unsigned(list.size()));
                Check(e.file == name, "number of " + e.file);
                const auto rim = rims::Parse(Bytes(dir + "/carparam/rims/" + e.file));
                double radius = 0;
                for (const auto& v : rim.vertices) radius = std::max(radius, double(std::hypot(v.y, v.z)));
                Check(std::abs(radius - 1) < .001 && rim.depth < .56 && rim.vertices.size() + 500 < 8192, "shape of " + e.file);
                models++, vertices = std::max(vertices, rim.vertices.size());
            }
            list.push_back(std::move(e));
        }
        Check(models == 222 && list.size() == 414, "the number of wheels");
        // The shelves' pictures: every rim is a whole one, without the holes of GT4's chrome.
        std::vector<std::vector<uint32_t>> drawn(models);
        std::map<std::pair<int, uint32_t>, std::vector<uint32_t>> painted;
        const gt2game::WheelShop::Pictures pictures = [&](int n, uint32_t paint) -> const std::vector<uint32_t>* {
            auto& px = paint ? painted[{n, paint}] : drawn.at(size_t(n));
            if (px.empty()) {
                auto rim = rims::Parse(Bytes(dir + "/carparam/rims/" + list[size_t(n)].file));
                rims::Fill(rim);
                rims::Paint(rim, paint);
                px = gt2game::DrawRim(rim, WheelShop::kPicture);
            }
            return &px;
        };
        for (int n = 0; n < int(models); n++) {
            size_t lip = 0;
            for (int a = 0; a < 360; a++) {
                const double r = WheelShop::kPicture * .47, t = a / 57.29578, m = WheelShop::kPicture / 2.0;
                lip += (*pictures(n, 0))[size_t(m + r * std::sin(t)) * WheelShop::kPicture + size_t(m + r * std::cos(t))] >> 24 > 128;
            }
            Check(lip > 340, "a broken lip on rim " + std::to_string(n) + ": " + std::to_string(lip));
        }

        // Every wheel in every size is in the table, in the order the search needs.
        int32_t before = -1;
        for (size_t n = 0; n < list.size(); n++)
            for (int inch = rims::kFirstInch; inch <= rims::kLastInch; inch++) {
                const uint32_t word = rims::Word(n, inch);
                const int32_t row = SearchRowById(d.tables, kCarProfileTable, word);
                Check(row > before && rims::Ours(word) && rims::Number(word) == n && rims::Inches(word) == inch, "row of wheel " + std::to_string(n));
                before = row;
            }
        Check(before < 65536, "a row number does not fit the save");

        auto garage = std::make_unique<GarageBlock>();
        garage->money = 10'000'000, garage->currentCar = -1;
        std::vector<uint8_t> scratch(0x400, 0);
        const auto buy = [&](const char* id) {
            auto sheet = std::make_unique<TuneSheet>();
            const uint32_t car = PackCarId(id);
            const auto* info = d.cars.Find(car);
            Check(info && BuyCar(*garage, car, info->paintIds.at(0), 0, d, *sheet, BuildScratch{scratch.data()}) == 1, std::string("buying ") + id);
            return garage->count - 1;
        };
        const auto save = [&](const WheelShop& s, const std::string& n, bool close = false) {
            const auto px = s.Draw(close);
            std::vector<uint8_t> b(px.size() * 4);
            std::memcpy(b.data(), px.data(), b.size());
            WritePngRgba(std::string(argv[2]) + "/" + n, 1280, 720, b);
        };
        const int slot = buy("zbc3n");
        career::GarageCar& car = GarageCarAt(*garage, slot);
        const CarConfig stock = car.config;
        const auto record = [&] { sim::CarParams r{}; CarConfig c = car.config; BuildMenuRecord(d.tables, c, r); return r; };
        const auto stockRecord = record();
        {
            WheelShop s(*garage, slot, d, list, pictures, "330Ci");
            Check(s.Selected() == WheelShop::kStock && s.StockInches() >= 16 && s.StockInches() <= 18, "the shop opens at the car's own wheels: " + std::to_string(s.StockInches()));
            save(s, "wheels-open.png");
            for (int by = 0; by < 3; by++, s.NextBrowse()) { // each way to browse has every wheel once, and none of GT2's
                int total = 0;
                for (size_t i = 1; i < s.Groups().size(); i++) total += s.Groups()[i].wheels, Check(s.Groups()[i].wheels > 0, "an empty group: " + s.Groups()[i].name);
                Check(total == 222 && s.Sold() == 222 && s.Groups().size() == (by == 0 ? 11u : by == 1 ? 9u : 7u), "a wheel without a group");
            }
            Check(s.By() == WheelShop::kMaker && s.MoveGroup(1) && s.CurrentGroup().name == "BBS" && s.Selected() == 0, "BBS is the first maker");
            Check(s.Largest() >= 19 && s.Largest() <= 21, "sizes for the 330Ci");
            save(s, "wheels-bbs.png");
            while (s.Inches() < 19) Check(s.Resize(1), "19 inches");
            const int money = garage->money;
            s.Accept();
            Check(garage->money == money && !s.Refused(), "it asks first");
            s.Accept();
            Check(garage->money == money - 3000 && car.config.word00 == s.Word() && rims::Number(car.config.word00) == size_t(s.Selected()) && rims::Inches(car.config.word00) == 19, "bought: " + s.Message());
            save(s, "wheels-fitted.png", true);
            s.Accept();
            Check(garage->money == money - 3000, "not bought twice");
        }
        // The physics do not notice, a reload keeps the wheels, a part fitted afterwards too.
        const auto fittedRecord = record();
        Check(std::memcmp(&stockRecord, &fittedRecord, sizeof stockRecord) == 0, "the car's figures changed");
        const uint32_t fitted = car.config.word00;
        auto sheet = std::make_unique<TuneSheet>();
        LoadCarSheet(*sheet, car, d.tables);
        Check(sheet->config.word00 == fitted, "the sheet lost the wheels");
        StoreCarSheet(car, *sheet, d.tables, BuildScratch{scratch.data()});
        Check(car.config.word00 == fitted, "the car lost the wheels");
        // The tyre gets thinner by just that much.
        std::array<WheelAxleDims, 2> dims{};
        for (auto& a : dims) a.radius = 1290, a.width = 900, a.ratio = 2800;
        auto same = dims;
        rims::ApplySize(same, 0x80074073u);
        Check(same[0].ratio == dims[0].ratio, "the disc's wheels keep their size");
        rims::ApplySize(dims, fitted);
        // One size looks alike on every body, and each inch is seen.
        for (double r = .27; r <= .35; r += .01)
            for (int i = 13; i < 19; i++) Check(rims::Ratio(i + 1, r * 4096) > rims::Ratio(i, r * 4096), "each inch is larger");
        const auto area = GenerateWheelArea(dims, GeneratedWheelTemplates());
        Check(std::abs(area.square[0][2] - 20 * .0127 * 4096 * 1290 / ((1290 + .31 * 4096) / 2)) < 3, "19 inches on the car: " + std::to_string(area.square[0][2]));
        {
            WheelShop s(*garage, slot, d, list, pictures, "330Ci");
            Check(s.Selected() == int(rims::Number(fitted)) && s.Inches() == 19, "it opens at the car's wheels");
            for (int by = 0; by < 3; by++) s.NextBrowse(), Check(s.Selected() == int(rims::Number(fitted)), "the chosen wheel stays when the shelves are sorted");
            for (int i = 0; i < 100; i++) s.Move(-1, 0);
            Check(s.Selected() == -1 && s.Price() == 0, "stock is the first");
            save(s, "wheels-stock.png");
            s.Accept(), s.Accept();
            Check(car.config.word00 == stock.word00 && car.config.word38 == stock.word38, "back to stock");
            // The whole grid can be reached with the pad.
            for (int m = 0; m < 11; m++, s.MoveGroup(1)) {
                size_t seen = 1;
                for (int i = 0; i < 500; i++) s.Move(-1, 0);
                while (s.Move(1, 0)) seen++;
                Check(seen == s.Listed(), "grid of " + s.CurrentGroup().name);
                for (int i = 0; i < 200; i++) s.Move(0, -1);
                for (int i = 0; i < 200; i++) s.Move(0, 1);
                if (s.CurrentGroup().name == "OZ Racing") save(s, "wheels-oz.png");
            }
            garage->money = 100;
            s.Move(1, 0), s.Accept();
            Check(s.Refused() && car.config.word00 == stock.word00, "no money");
            garage->money = 10'000'000;
            s.NextBrowse(), s.MoveGroup(1), save(s, "wheels-style.png"), s.NextBrowse(), s.MoveGroup(3), save(s, "wheels-finish.png");
        }
        { // GT2's flat wheels are not sold, but the car that wears them keeps them until it gets others
            auto old = std::make_unique<TuneSheet>();
            LoadCarSheet(*old, car, d.tables);
            SetWheelRow(*old, SearchRowById(d.tables, kCarProfileTable, rims::Word(300, 18)), d.tables);
            StoreCarSheet(car, *old, d.tables, BuildScratch{scratch.data()});
            const uint32_t word = car.config.word00;
            WheelShop s(*garage, slot, d, list, pictures, "330Ci");
            Check(rims::Number(word) == 300 && s.Selected() == WheelShop::kKept && s.Word() == word && !s.Resize(1) && s.Price() == 0, "the old wheels are shown");
            save(s, "wheels-kept.png");
            const int money = garage->money;
            s.Accept(), s.Accept();
            Check(garage->money == money && car.config.word00 == word, "and stay");
            Check(s.Move(1, 0) && s.Selected() == 0, "behind them the shelves");
            s.Accept(), s.Accept();
            Check(garage->money < money && rims::Number(car.config.word00) == 0 && s.Selected() == 0, "new wheels for the old: " + s.Message());
            for (int i = 0; i < 300; i++) s.Move(-1, 0);
            Check(s.Move(1, 0) && s.Selected() == 0, "the old ones are gone");
        }
        // The paint: its place in the wheel word.
        for (uint32_t number = 0; number < 1024; number++)
            for (const bool matte : {false, true}) {
                const uint32_t paint = rims::PaintCode(number, matte), word = rims::Word(221, 22) | 0x200, own = rims::WithPaint(0x100, paint);
                const uint32_t on = rims::WithPaint(word, paint);
                Check(rims::PaintNumber(paint) == number && rims::PaintOf(on) == paint && rims::Unpainted(on) == word && rims::WithPaint(on, 0) == word, "paint of a rim");
                Check(rims::Ours(on) && rims::Number(on) == 221 && rims::Inches(on) == 22 && WheelDishDepth(on) == WheelDishDepth(word), "a painted rim is the same rim");
                Check(number ? own >> 28 == 0xA && rims::PaintOf(own) == paint && !rims::Unpainted(own) && WheelDishDepth(own) == WheelDishDepth(0x100) : own == 0 || own == 0x100, "paint of the car's own wheels");
                Check(rims::WithPaint(0x80074073u, paint) == 0x80074073u && !rims::PaintOf(0x80074073u), "the disc's wheels take none");
            }
        for (uint32_t c = 0; c < 256; c += 5) {
            const uint32_t near = rims::PaintColourOf(rims::PaintCode(rims::PaintNear(c * 0x10101u), true)) & 255;
            Check(std::abs(int(near) - int(c)) <= 21, "a colour of the car: " + std::to_string(c) + " is " + std::to_string(near));
        }
        for (int n = 0; n < int(models); n++) // red paint is red on every rim, and its form can still be seen
            for (const bool matte : {false, true}) {
                auto rim = rims::Parse(Bytes(dir + "/carparam/rims/" + list[size_t(n)].file));
                rims::Fill(rim), rims::Paint(rim, rims::PaintCode(11, matte));
                double sum[3]{};
                size_t count = 0, dark = 0;
                for (const uint32_t q : gt2game::DrawRim(rim, 64)) {
                    if (q >> 24 < 200) continue;
                    for (int c = 0; c < 3; c++) sum[c] += q >> c * 8 & 255;
                    count++, dark += (q & 255) < 60;
                }
                Check(count && sum[0] > 1.8 * sum[1] && sum[0] / double(count) > 75 && double(dark) < .7 * double(count), "red paint on rim " + std::to_string(n) + ": " + std::to_string(int(sum[0] / double(count))) + " " + std::to_string(int(sum[1] / double(count))) + " " + std::to_string(100 * dark / count));
            }
        { // the painter's corner
            const auto wear = [&](uint32_t word) { car.config.word00 = word; };
            WheelShop s(*garage, slot, d, list, pictures, "330Ci");
            Check(s.Selected() == 0 && s.OpenPaint() && s.Painting() && s.Price() == 0 && s.CurrentTone().number == 0 && s.Tones().size() == 25 && s.Tones()[1].name == "Car colour", "paint for the rims on the car");
            const uint32_t plain = car.config.word00;
            for (int i = 0; i < 12; i++) s.Move(1, 0);
            Check(s.CurrentTone().name == "Red" && s.Price() == WheelShop::kPaintPrice && s.Selected() == 0, "red: " + s.CurrentTone().name);
            save(s, "paint-gloss.png");
            s.Polish(), save(s, "paint-matte.png");
            int money = garage->money;
            s.Accept();
            Check(garage->money == money && car.config.word00 == plain, "it asks first");
            save(s, "paint-ask.png");
            s.Accept();
            Check(garage->money == money - WheelShop::kPaintPrice && rims::Unpainted(car.config.word00) == plain && rims::PaintOf(car.config.word00) == rims::PaintCode(11, true) && s.Price() == 0 && s.Message() == "Painted.", "matte red: " + s.Message());
            save(s, "paint-done.png");
            auto again = std::make_unique<TuneSheet>(); // a part fitted afterwards, a reload
            LoadCarSheet(*again, car, d.tables);
            const uint32_t red = car.config.word00;
            StoreCarSheet(car, *again, d.tables, BuildScratch{scratch.data()});
            Check(car.config.word00 == red && std::memcmp(&stockRecord, &fittedRecord, sizeof stockRecord) == 0, "the paint stays");
            s.ClosePaint();
            Check(!s.Painting() && s.Move(1, 0) && s.Paint() == 0, "the next wheel has its own colour");
            WheelShop t(*garage, slot, d, list, pictures, "330Ci");
            Check(t.Selected() == 0 && t.Paint() == rims::PaintCode(11, true) && t.OpenPaint(), "it opens with the paint of the car");
            for (int i = 0; i < 30; i++) t.Move(-1, 0);
            Check(t.Price() == 0, "back to the original for nothing");
            money = garage->money, t.Accept(), t.Accept();
            Check(garage->money == money && car.config.word00 == plain, "the paint is off: " + t.Message());
            // new wheels and paint in one go
            t.ClosePaint();
            for (int i = 0; i < 5; i++) t.Move(1, 0);
            t.OpenPaint(), t.Move(1, 0);
            money = garage->money;
            const int cost = t.Price();
            t.Accept(), t.Accept();
            Check(cost >= 2000 + WheelShop::kPaintPrice && garage->money == money - cost && rims::PaintNumber(rims::PaintOf(car.config.word00)) >= rims::kFirstMixed, "new wheels in the car's colour");
            // the car's own wheels
            wear(stock.word00), car.config.word38 = stock.word38;
            WheelShop own(*garage, slot, d, list, pictures, "330Ci");
            Check(own.Selected() == WheelShop::kStock && own.OpenPaint(), "own wheels take paint");
            for (int i = 0; i < 9; i++) own.Move(1, 0);
            save(own, "paint-stock.png");
            money = garage->money, own.Accept(), own.Accept();
            Check(garage->money == money - WheelShop::kPaintPrice && car.config.word00 >> 28 == 0xA && car.config.word38 == stock.word38, "own wheels painted");
            const auto after = record();
            Check(std::memcmp(&stockRecord, &after, sizeof after) == 0, "paint changed the car's figures");
            WheelShop back(*garage, slot, d, list, pictures, "330Ci");
            Check(back.Selected() == WheelShop::kStock && back.Paint() != 0 && back.Price() == 0, "own wheels, painted, are own wheels");
            back.OpenPaint();
            for (int i = 0; i < 30; i++) back.Move(-1, 0);
            back.Accept(), back.Accept();
            Check(car.config.word00 == stock.word00, "own wheels as before");
            auto old = std::make_unique<TuneSheet>();
            LoadCarSheet(*old, car, d.tables), SetWheelRow(*old, SearchRowById(d.tables, kCarProfileTable, rims::Word(300, 18)), d.tables);
            StoreCarSheet(car, *old, d.tables, BuildScratch{scratch.data()});
            WheelShop kept(*garage, slot, d, list, pictures, "330Ci");
            Check(!kept.OpenPaint() && kept.Refused() && !kept.Painting(), "GT2's flat ones take none");
            wear(stock.word00), car.config.word38 = stock.word38;
        }
        // Every car of the pack gets a sensible range.
        int odd = 0;
        for (size_t at = 0; at < d.tables.RowCount(30); at++) {
            uint32_t id;
            std::memcpy(&id, d.tables.Row(30, uint32_t(at)).data(), 4);
            const auto config = CatalogueCarConfig(d.tables, id);
            if (!config) continue;
            car.config = *config, car.carId = id;
            WheelShop s(*garage, slot, d, list, {}, "");
            Check(s.Smallest() <= s.Largest() && s.Word() != 0 && s.Selected() == WheelShop::kStock, "sizes of " + UnpackCarId(id));
            if (s.StockInches() < s.Smallest() || s.StockInches() > s.Largest()) odd++, std::printf("%s comes on %d inch wheels, %s; ours %d..%d\n", UnpackCarId(id).c_str(), s.StockInches(), s.Tyre(0, s.StockInches()).c_str(), s.Smallest(), s.Largest());
        }
        { // the wheels end at the edge of the arch: a wing at |x| = .85 whose edge is 32 cm above the axle
            const std::array<float, 5> well{-.72f, .16f, -1.3f, .31f, .2f}; // its tyre ends at .82
            const auto panel = [](float x, float low, float high) {
                const std::array<float, 3> a{-x, low, -1.6f}, b{-x, low, -1.f}, c{-x, high, -1.f}, e{-x, high, -1.6f};
                return std::vector<std::array<float, 3>>{a, b, c, a, c, e};
            };
            const auto all = [](size_t, const std::array<float, 3>&) { return true; };
            Check(std::abs(gt2view::FlushWheelShift(panel(.85f, .48f, .7f), well, all) - .026f) < .001f, "a wheel deep in its arch");
            Check(std::abs(gt2view::FlushWheelShift(panel(.80f, .48f, .7f), well, all) + .024f) < .001f, "a wheel that stands out");
            Check(gt2view::FlushWheelShift(panel(.85f, .1f, .7f), well, all) == 0, "a covered wheel stays");
            Check(gt2view::FlushWheelShift(panel(.85f, .1f, .7f), well, [](size_t, const std::array<float, 3>& w) { return w[0] < .2f; }) != 0, "an arch cut out by the texture");
        }
        { // a car stands lower on lower springs, by the ride height of its settings
            const auto config = CatalogueCarConfig(d.tables, PackCarId("zbc3n"));
            Check(config && SpringDrop(d.tables, *config) == std::array<float, 2>{}, "stock springs");
            CarConfig low = *config;
            low.rideHeightMm[0] = 119, low.rideHeightMm[1] = 124;
            const auto drop = SpringDrop(d.tables, low);
            Check(std::abs(drop[0] - .036f) < .0001f && std::abs(drop[1] - .031f) < .0001f, "a lowered 330Ci");
        }
        std::printf("wheel shop ok: %zu rims (at most %zu vertices), %zu wheels, %d cars on unusual sizes\n", models, vertices, list.size(), odd);
        return 0;
    } catch (const std::exception& e) {
        std::cerr << "wheel shop checks: " << e.what() << "\n";
        return 1;
    }
}
