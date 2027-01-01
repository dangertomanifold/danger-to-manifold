// The Advanced dyno: tables that start as the car's map, editing, holding and the store. argv[1] = the pack's assets folder, argv[2] = a folder for pictures.
#include "../tools/gt2game/dyno_page.h"
#include "../tools/gt2game/page_canvas.h"
#include "game/career/garage.h"
#include "game/career/tuning.h"
#include "game/sim/car_setup.h"
#include "gt2export/png_writer.h"
#include "gt2formats/car_info.h"
#include "gt2formats/fuel_parts.h"
#include <chrono>
#include <algorithm>
#include <cmath>
#include <cstring>
#include <fstream>
#include <iostream>
#include <iterator>
#include <random>
using namespace gt2;
using gt2game::DynoVisit;
static void Check(bool ok, const std::string& what) { if (!ok) throw std::runtime_error(what); }
int main(int argc, char** argv) { try {
    Check(argc > 2, "assets folder, picture folder");
    std::ifstream f(std::string(argv[1]) + "/carparam/usa_gtmode_data.dat.gz", std::ios::binary);
    CarParamTables t(std::vector<uint8_t>{std::istreambuf_iterator<char>(f), {}});
    const std::string store = std::string(argv[2]) + "/dyno-tables-maps.txt";
    std::remove(store.c_str()), dyno::SetStore(store);
    std::mt19937 rng(5);
    const std::function<double()> dice = [&] { return std::uniform_real_distribution<double>(0, 1)(rng); };
    const auto picture = [&](const DynoVisit& v, const char* name, gt2game::DynoFrame frame = {}) {
        const auto px = v.Draw(50000, frame);
        std::vector<uint8_t> b(px.size() * 4);
        std::memcpy(b.data(), px.data(), b.size()), WritePngRgba(std::string(argv[2]) + "/" + name, 1280, 720, b);
    };
    const auto tuned = [&](const char* id, int turbo) {
        const auto car = PackCarId(id);
        auto own = *CatalogueCarConfig(t, car);
        const auto fit = [&](uint16_t& slot, int kind) { if (const int row = career::PartRow(t, kind, car); row >= 0) slot = uint16_t(row); };
        fit(own.computer, 6), fit(own.muffler, 0x1C), own.pad82 = dyno::kNoMap;
        if (turbo) {
            const int row = career::PartRow(t, 0x2D + turbo, car);
            if (row >= 0) {
                own.turboKit = uint16_t(row);
                const auto r = t.Row(kTableTurboKit, own.turboKit);
                own.turboBoost10 = r[10], own.turboSpoolRpm100 = r[11], own.turboSpoolRate10 = r[12];
                fit(own.portPolish, 0x20), fit(own.engineBalance, 9), fit(own.intercooler, 0x10), fuel::Fit(own, fuel::kFuel, 2), fuel::Fit(own, fuel::kIgnition, 2);
            }
        }
        return own;
    };
    // The tables of a map do what the map did, over the whole curve and for every kind of engine.
    double worst = 0;
    int cars = 0;
    for (const char* id : {"zbc3n", "zbcdn", "zbd3n", "zse1n", "nr34n", "h2s2n", "ttr1n", "zsu1n", "zbd6n", "efesr", "n234n", "z0148", "z0810"}) for (int turbo : {0, 1, 3}) {
        if (!CatalogueCarConfig(t, PackCarId(id))) continue;
        const auto own = tuned(id, turbo);
        const auto parts = DynoPartsOf(t, own);
        if (!dyno::TablesFit(parts)) continue;
        for (int seed = 1; seed < 6; seed++) for (const bool safe : {false, true}) {
            dyno::Map m = safe ? dyno::SafeMap(parts, uint32_t(seed), 0) : dyno::BaseMap(parts, uint32_t(seed));
            m.parts = parts.Key();
            dyno::Map full = m;
            dyno::SetTables(full, parts, dyno::TablesOf(parts, m)), cars++;
            for (int k = 0; k < dyno::kTables; k++) Check(full.tables->cells[size_t(k)].size() == dyno::TableRows(parts, dyno::Table(k)).size() * size_t(dyno::kColumns), "the size of a table");
            for (size_t z = 0; z < 5; z++) Check(std::abs(full.boost10[z] - m.boost10[z]) <= 1 && std::abs(full.ignition[z] - m.ignition[z]) <= 1 && std::abs(full.fuel[z] - m.fuel[z]) <= 2, std::string(id) + ": the zones of the tables");
            for (int step = 0; step <= 40; step++) {
                const double rpm = (2500 + 100 * step) * parts.revScale100 / 100.;
                const auto a = dyno::Read(parts, m, rpm, 1), b = dyno::Read(parts, full, rpm, 1);
                worst = std::max(worst, std::abs(b.multiplier / a.multiplier - 1));
                Check(std::abs(b.multiplier / a.multiplier - 1) < .03 && b.knock < std::max(a.knock, dyno::kKnockShown) + .6 && std::abs(b.afr - a.afr) < .5, std::string(id) + " turbo " + std::to_string(turbo) + " at " + std::to_string(int(rpm)) + ": " + std::to_string(a.multiplier) + " > " + std::to_string(b.multiplier) + ", knock " + std::to_string(a.knock) + " " + std::to_string(b.knock) + ", AFR " + std::to_string(a.afr) + " " + std::to_string(b.afr));
                // Held flat out is the same engine as in the pull.
                const double zone = step / 10.;
                const auto held = dyno::ReadHeld(parts, full, zone, dyno::FullLoad(parts, full, zone), 1);
                Check(std::abs(held.knock - b.knock) < .3 && std::abs(held.afr - b.afr) < .2 && std::abs(held.exhaustTemp - b.exhaustTemp) < 8, std::string(id) + ": held flat out is another engine, knock " + std::to_string(held.knock) + " " + std::to_string(b.knock) + ", AFR " + std::to_string(held.afr) + " " + std::to_string(b.afr));
            }
        }
    }
    // On the road: tables nobody touched change nothing, flat out never does, and the cells of part throttle do.
    double drift = 0;
    for (const char* id : {"zbc3n", "zbcdn", "nr34n", "h2s2n", "zse1n"}) for (int turbo : {0, 1, 3}) {
        if (!CatalogueCarConfig(t, PackCarId(id))) continue;
        const auto parts = DynoPartsOf(t, tuned(id, turbo));
        if (!dyno::TablesFit(parts)) continue;
        dyno::Map m = dyno::SafeMap(parts, 3, 0);
        m.parts = parts.Key(), dyno::SetTables(m, parts, dyno::TablesOf(parts, m));
        const auto sweep = [&](const sim::PartThrottle& g, auto&& judge) {
            for (int rpm = 1600; rpm <= std::min(6000, parts.ZoneRpm(4)); rpm += 200) for (int share = 0x400; share <= 0x1000; share += 0x200) judge(rpm, share, sim::PartThrottle::At(g.charge, share, rpm) / 4096., sim::PartThrottle::At(g.pedal, share, rpm) / 4096.);
        };
        sweep(dyno::PartThrottleOf(parts, m, m), [&](int, int share, double a, double b) { drift = std::max(drift, std::abs(a * b - 1)); Check(share < 0x1000 || (a == 1 && b == 1), "flat out is not the curve's"); });
        for (int rpm = 1500; rpm <= parts.ZoneRpm(4); rpm += 250) for (double share = .1; share <= 1; share += .1) { // nor do they knock or smoke anywhere
            const auto z = dyno::ReadDriven(parts, m, m, rpm, share, share, 1);
            Check(z.knock <= dyno::kKnockShown + .1 && z.afr > (parts.diesel ? 14.4 : 11) && z.afr < (parts.diesel ? 40 : 15), std::string(id) + " turbo " + std::to_string(turbo) + ": untouched tables at " + std::to_string(rpm) + " rpm, " + std::to_string(share) + ": knock " + std::to_string(z.knock) + ", AFR " + std::to_string(z.afr));
        }
        const auto edited = [&](dyno::Table table, int by, int below) { // the rows under a load
            auto cells = *m.tables;
            const auto rows = dyno::TableRows(parts, table);
            for (size_t r = 0; r < rows.size(); r++) if (rows[r] <= below) for (int c = 0; c < dyno::kColumns; c++) cells.cells[size_t(table)][r * dyno::kColumns + size_t(c)] += by;
            dyno::Map one = m;
            dyno::SetTables(one, parts, cells);
            return one;
        };
        const auto late = edited(dyno::kSparkTable, -12, 60);
        double least = 1, flat = 1;
        sweep(dyno::PartThrottleOf(parts, late, late), [&](int, int share, double a, double b) { least = std::min(least, a * b); if (share == 0x1000) flat = std::min(flat, a * b); });
        Check(least < .95 && flat == 1, std::string(id) + ": late timing at part throttle costs nothing: " + std::to_string(least));
        double kpa = 0;
        const auto early = edited(dyno::kSparkTable, 25, 80);
        const int rpm = parts.ZoneRpm(1);
        const double part = 70 / dyno::FullLoad(parts, m, 1);
        const auto calm = dyno::ReadDriven(parts, m, m, rpm, part, part, 1), loud = dyno::ReadDriven(parts, early, early, rpm, part, part, 1, &kpa);
        Check(calm.knock <= dyno::kKnockShown && (parts.diesel || loud.knock > dyno::kKnockShown) && kpa > 30 && kpa < 100, std::string(id) + ": knock at part throttle " + std::to_string(calm.knock) + " > " + std::to_string(loud.knock) + " at " + std::to_string(kpa));
        if (!parts.diesel) { const auto lean = edited(dyno::kMixtureTable, 13, 60); Check(dyno::ReadDriven(parts, lean, lean, rpm, .4 * part / .7, .3, 1).afr > dyno::ReadDriven(parts, m, m, rpm, .4 * part / .7, .3, 1).afr + 1, "a lean cell"); }
        if (parts.Turbo()) {
            const auto soft = edited(dyno::kBoostTable, -40, 70);
            double weak = 1;
            sweep(dyno::PartThrottleOf(parts, soft, soft), [&](int, int share, double a, double b) { if (share <= 0xB00) weak = std::min(weak, a * b); if (share == 0x1000) Check(a * b == 1, "flat out"); });
            Check(weak < .97, std::string(id) + ": less boost at half pedal pulls the same: " + std::to_string(weak));
        }
        if (parts.diesel) {
            const auto weak = edited(dyno::kFuelTable, -250, 70);
            double least2 = 1;
            sweep(dyno::PartThrottleOf(parts, weak, weak), [&](int, int, double a, double b) { least2 = std::min(least2, a * b); });
            Check(least2 < .9, "a diesel's pedal map does nothing");
        }
    }
    std::printf("part throttle of untouched tables: torque off by at most %.2f %%\n", drift * 100);
    Check(drift < .04, "untouched tables drive differently");
    std::printf("%d maps as tables, torque off by at most %.2f %%\n", cars, worst * 100);
    Check(cars > 100, "too few engines");

    const auto car = PackCarId("zbc3n");
    auto own = tuned("zbc3n", 3);
    DynoVisit v(t, car, own, "Impreza Wagon STi Ver.II '95", dice);
    while (v.HireTuner(99999)) {}
    own.pad82 = v.Store();
    const double simple = v.Last().peakPower;
    const auto five = v.Map();
    { // the top row: no name of a car reaches the tutorial's buttons or the credits
        gt2game::page::Canvas c;
        for (const char* name : {"Impreza Wagon STi Ver.II '95", "Impreza Sedan WRX-STi Version VI Limited '99", "Nissan SKYLINE GT-R V-spec II N\u00fcr (R34) '02", "Lexus GS300 Automatic '91", "Mercedes-Benz SLK 230 Kompressor Automatic '98", "M5"})
            for (const int money : {0, 943000, 99999999})
                for (const char* hint : {"", "{R3} tutorial: off", "{View} next step   {R3} tutorial: on"}) {
                    c = {}; const auto row = gt2game::page::DynoHeader(c, name, money, hint);
                    const int title = gt2game::page::Canvas::Width(gt2game::page::font::kLarge, "Dyno") + 40;
                    Check(row.money >= title + 20 && (*hint ? row.hint >= row.moneyEnd + 12 && row.hintEnd + 12 <= row.name : row.moneyEnd + 12 <= row.name) && row.name < 1180, std::string("the top row: ") + name + ", " + std::to_string(money) + ", " + hint);
                }
    }
    v.AskMode(), Check(v.Page() == DynoVisit::kChooser, "the question"), picture(v, "adv-1-mode.png");
    v.Move(1, 0), v.EnterMode();
    Check(v.Page() == DynoVisit::kList && v.Advanced() && v.Dirty(), "the list");
    Check(std::abs(v.Last().peakPower / simple - 1) < .02, "the power of the tables: " + std::to_string(simple) + " " + std::to_string(v.Last().peakPower));
    picture(v, "adv-2-list.png");
    { gt2game::DynoFrame flash; flash.flash = .5; picture(v, "adv-2-flash.png", flash); gt2game::DynoFrame pull; pull.reveal = .5, pull.rpm = v.PullRpm(.5); picture(v, "adv-2-pull.png", pull); }
    v.OpenMap(), Check(v.Page() == DynoVisit::kTable, "an open map");
    picture(v, "adv-3-ignition.png");
    // A block of nine cells on the engine's path: more timing until it knocks, and live readings that follow at once.
    v.MoveCell(-1, -1, false), v.MoveCell(2, 2, true);
    v.ToggleLive();
    const auto calm = v.Holding();
    Check(calm.on && calm.torqueNm > 0 && calm.now.knock < .5, "the engine is not held");
    v.MoveCell(-1, -1, true), v.MoveCell(0, 0, true);
    for (int k = 0; k < 9; k++) v.Change(1);
    const auto loud = v.Holding();
    std::printf("held at %.0f rpm, %.0f kPa: %.0f Nm > %.0f Nm, knock %.1f > %.1f\n", loud.rpm, loud.load, calm.torqueNm, loud.torqueNm, calm.now.knock, loud.now.knock);
    Check(loud.now.knock > .3 && std::abs(loud.torqueNm - calm.torqueNm) > 1, "live readings stand still");
    picture(v, "adv-4-live.png");
    v.Pull();
    double heard = 0;
    for (const auto& z : v.Last().zones) heard = std::max(heard, z.knock);
    Check(!v.Holding().on && heard > .3, "the pull does not see the cells");
    picture(v, "adv-5-knock.png");
    v.CellsToBase(), v.SmoothCells(), v.Pull();
    // Cells the engine never reaches flat out leave the pull alone.
    { DynoVisit w = v; const double was = w.Last().peakPower; w.MoveCell(-20, 20, false), w.MoveCell(20, -1, true), w.Change(5), w.Pull(); Check(!(w.Map() == v.Map()) && w.Last().peakPower == was, "part throttle moved the pull"); }
    // Every map opens, changes and draws; the headings are skipped.
    v.CloseMap();
    for (int k = 0; k < 12; k++) { v.Move(0, 1); if (v.OnButtons()) break; v.OpenMap(), v.Change(1), picture(v, ("adv-map-" + std::to_string(k) + ".png").c_str()), v.Change(-1), v.CloseMap(); }
    Check(v.OnButtons(), "the way down to the buttons");
    // The store: tables come back as they were, the old map is one switch away, a broken line falls back to the zones.
    const auto id = v.Store();
    Check(id && !v.Dirty(), "storing the tables");
    const auto stored = v.Map();
    dyno::SetStore(store);
    const auto parts = DynoPartsOf(t, own);
    const auto back = dyno::CurrentMap(id, parts);
    Check(back.tables && back.tables->ready && back.tables->SameCells(*stored.tables) && back.boost10 == stored.boost10 && back.ignition == stored.ignition && back.fuel == stored.fuel && back.tables->detail == stored.tables->detail, "the tables read back differently");
    own.pad82 = id;
    DynoVisit again(t, car, own, "BMW 330Ci", dice);
    Check(again.Advanced() && !again.Dirty() && std::abs(again.Last().peakPower - v.Last().peakPower) < 1e-6, "the car does not drive with its tables: " + std::to_string(again.Last().peakPower) + " " + std::to_string(v.Last().peakPower));
    again.AskMode(), again.Move(-1, 0), again.EnterMode();
    Check(again.Page() == DynoVisit::kClassic && !again.Advanced() && again.Map().boost10 == five.boost10 && again.Map().ignition == five.ignition && again.Map().fuel == five.fuel, "the simple map is gone");
    own.pad82 = again.Store();
    { DynoVisit third(t, car, own, "x", dice); third.AskMode(), third.Move(1, 0), third.EnterMode(); Check(third.Map().tables && third.Map().tables->SameCells(*stored.tables), "the tables are gone after a visit to Simple"); }
    { std::ofstream cut(store, std::ios::app); cut << "\n900 10 10 10 10 10 15 15 15 15 15 5 5 5 5 5 0 7 0 0 " << parts.Key() << " 0 0 0 modes 0 0 tables 168 1 2 3\n"; }
    dyno::SetStore(store);
    Check(dyno::Find(900) && !dyno::Find(900)->tables && dyno::Find(900)->ignition[0] == 15, "a broken line");
    { // unsaved work waits while the other kind is looked at
        DynoVisit w(t, car, own, "x", dice);
        w.AskMode(), w.Move(1, 0), w.EnterMode(), w.OpenMap(), w.Change(1);
        const auto work = w.Map();
        w.CloseMap(), w.AskMode(), w.Move(-1, 0), w.EnterMode();
        Check(w.Dirty(), "unsaved cells are not asked about");
        w.AskMode(), w.Move(1, 0), w.EnterMode();
        Check(w.Map().tables->SameCells(*work.tables), "unsaved cells are lost");
    }
    // The tuner and the base map work on tables too, the tuner's all green; the modes and the D-pad stay on top.
    own.pad82 = id;
    { DynoVisit w(t, car, own, "x", dice); w.LoadBaseMap(), Check(w.Advanced(), "the base map drops the tables"); Check(!w.HireTuner(99999), "a tuner on tables"); const double was = w.Last().percent; w.AutoAfr(); Check(w.Advanced() && w.Last().percent >= was - .5, "Auto AFR loses power: " + w.Message());
      std::printf("petrol: %s (%.0f %% > %.0f %%)\n", w.Message().c_str(), was, w.Last().percent);
      for (const auto& z : w.Last().zones) Check(z.afr < 13.4 && z.afr > 11.3, "Auto AFR leaves it lean");
      dyno::Trim less; less.ignition = -4; const auto late = dyno::Trimmed(w.Map(), w.Parts(), less);
      Check(dyno::Read(parts, late, 5000, 1).multiplier < dyno::Read(parts, w.Map(), 5000, 1).multiplier, "the D-pad does nothing"); }
    // A diesel: the smoke limiter holds the fuel back, more of it smokes, the torque limiter is next.
    auto diesel = tuned("zbcdn", 0);
    DynoVisit d(t, PackCarId("zbcdn"), diesel, "BMW 330Cd", dice);
    while (d.HireTuner(99999)) {}
    d.AskMode(), d.Move(1, 0), d.EnterMode();
    const auto open = [&](int entry) { d.CloseMap(); while (d.OnButtons()) d.Move(0, -1); for (int k = 0; k < 20; k++) d.Move(0, -1); for (int k = 0; k < entry; k++) d.Move(0, 1); d.OpenMap(); };
    open(0), picture(d, "adv-d-fuel.png");
    open(5), d.MoveCell(-20, -20, false), d.MoveCell(40, 40, true);
    const double clean = d.Last().peakTorque;
    for (int k = 0; k < 30; k++) d.Change(-1);
    d.Pull();
    const double limited = d.Last().peakTorque;
    d.CellsToBase();
    for (int k = 0; k < 20; k++) d.Change(1);
    d.Pull(), picture(d, "adv-d-smoke.png");
    const double blocked = d.Last().peakTorque; // now the torque limiter holds it
    open(6), d.MoveCell(-20, 0, false), d.MoveCell(40, 0, true);
    for (int k = 0; k < 24; k++) d.Change(1);
    d.Pull(), picture(d, "adv-d-torque.png");
    double afr = 99;
    for (const auto& z : d.Last().zones) afr = std::min(afr, z.afr);
    std::printf("diesel: %.0f Nm, smoke limiter down %.0f, torque limiter up %.0f, (%.0f before), AFR %.1f\n", clean, limited, d.Last().peakTorque, blocked, afr);
    Check(limited < clean * .97 && d.Last().peakTorque != blocked && afr < 17.6, "the limiters do nothing");
    // The coach: every step has something to say about the car, View leads to its place, and the tuner's map has nothing red.
    const auto guide = [&](DynoVisit& g, const std::string& name) {
        const auto steps = g.Guide();
        for (const auto& s : steps) Check(!s.now.empty() && !s.name.empty() && !s.lines.empty(), name + ": an empty step");
        picture(g, ("coach-" + name + ".png").c_str());
        return steps;
    };
    const auto reds = [](const std::vector<DynoVisit::GuideStep>& steps) { int n = 0; for (const auto& s : steps) n += s.state == DynoVisit::kTrouble; return n; };
    guide(d, "smoky"), d.GoOn(), Check(d.Page() == DynoVisit::kTable, "View leads to the smoke"), picture(d, "coach-diesel-cell.png");
    { const double was = d.Last().percent; d.AutoAfr(); std::printf("diesel: %s (%.0f %% > %.0f %%)\n", d.Message().c_str(), was, d.Last().percent); for (const auto& z : d.Last().zones) Check(z.afr > dyno::kRichDiesel, "Auto AFR smokes"); }
    { // following the coach alone, cell by cell, ends in a strong map without anything red
      own.pad82 = id; DynoVisit g(t, car, own, "BMW 330Ci", dice); g.AskMode(), picture(g, "coach-chooser.png"), g.EnterMode(), guide(g, "list");
      if (!g.Advanced()) g.AskMode(), g.ChooseMode(1), g.EnterMode();
      const double start = g.Last().percent; const int bad = reds(g.Guide());
      int presses = 0, pulls = 0; bool shown = false;
      for (; pulls < 60 && presses < 6000; pulls++) {
          bool any = false;
          for (int k = 0; k < 30; k++) {
              g.GoOn(), presses++;
              if (g.OnButtons() || g.Page() != DynoVisit::kTable) break;
              const auto tip = g.TipOf(g.CellRow(), g.CellColumn());
              if (!tip.way) break;
              if (!shown && tip.state == DynoVisit::kTrouble) shown = true, picture(g, "coach-cell-knock.png");
              g.Change(tip.way), any = true, g.CloseMap();
              if (k == 0 && pulls == 0) { g.OpenMap(), picture(g, "coach-cell-changed.png"), g.CloseMap(); }
              break; // one thing, then a pull
          }
          if (!any) break;
          g.Pull();
      }
      std::printf("the coach alone: %.0f%% > %.0f%% in %d pulls, %d red > %d\n", start, g.Last().percent, pulls, bad, reds(g.Guide()));
      picture(g, "coach-end.png");
      { // Target AFR has its arrows as well: each to the best mixture, and none are left when they were followed
        DynoVisit h(t, car, own, "BMW 330Ci", dice);
        h.AskMode(), h.ChooseMode(1), h.EnterMode(), h.LoadBaseMap(), h.Pull();
        for (int k = 0; k < 200 && !(h.Page() == DynoVisit::kTable && h.OpenTable() == dyno::kMixtureTable); k++) h.GoOn();
        Check(h.OpenTable() == dyno::kMixtureTable, "View does not lead to Target AFR");
        const auto arrows = [&] { int n = 0; for (int r = 0; r < 12; r++) for (int k = 0; k < dyno::kColumns; k++) n += h.OnPath(r, k) && h.TipOf(r, k).way; return n; };
        const int first = arrows(); picture(h, "coach-afr.png");
        const double before = h.Last().peakPower; int steps = 0;
        while (h.WantedCell() >= 0 && steps < 900) { const int n = h.WantedCell(), rows = int(h.Map().tables->cells[dyno::kMixtureTable].size()) / dyno::kColumns; while (h.CellRow() != n % rows) h.Move(0, n % rows > h.CellRow() ? 1 : -1); while (h.CellColumn() != n / rows) h.Move(n / rows > h.CellColumn() ? 1 : -1, 0); while (h.TipOf(h.CellRow(), h.CellColumn()).way && steps++ < 900) h.Change(h.TipOf(h.CellRow(), h.CellColumn()).way); }
        const int left = arrows(); h.Pull(); picture(h, "coach-afr-done.png");
        std::printf("Target AFR: %d arrows > %d in %d steps, %.0f > %.0f HP\n", first, left, steps, before, h.Last().peakPower);
        Check(first > 3 && left == 0 && h.Last().peakPower >= before * .995, "the arrows of Target AFR");
        DynoVisit a(t, car, own, "BMW 330Ci", dice); a.AskMode(), a.ChooseMode(1), a.EnterMode();
        a.LoadBaseMap(), a.Pull(), a.AutoAfr(), a.Pull(); int bad2 = 0; for (int r = 0; r < 12; r++) for (int k = 0; k < dyno::kColumns; k++) if (a.OnPath(r, k, dyno::kMixtureTable) && std::abs(a.BestMixture(r, k) - a.Map().tables->cells[dyno::kMixtureTable][size_t(r * dyno::kColumns + k)]) >= 2) bad2++;
        std::printf("Auto AFR: %d arrows left\n", bad2); Check(!bad2, "Auto AFR leaves arrows: " + std::to_string(bad2)); }
      for (const double boost : {0., .2, .4}) { // every arrow of the ignition at once, again and again: never a knock in the pull after it
        DynoVisit h(t, car, own, "BMW 330Ci", dice);
        h.AskMode(), h.ChooseMode(1), h.EnterMode();
        const auto go = [&](int table) { for (int k = 0; k < 40 && !(h.Page() == DynoVisit::kTable && h.OpenTable() == table); k++) { h.CloseMap(); for (int j = 0; j < 40; j++) h.Move(0, -1); for (int j = 0; j < k; j++) h.Move(0, 1); if (!h.OnButtons()) h.OpenMap(); } return h.Page() == DynoVisit::kTable && h.OpenTable() == table; };
        const auto to = [&](int r, int k) { while (h.CellRow() != r) h.Move(0, r > h.CellRow() ? 1 : -1); while (h.CellColumn() != k) h.Move(k > h.CellColumn() ? 1 : -1, 0); };
        if (boost > 0) { Check(go(dyno::kBoostTable), "the boost table"); for (int k = 0; k < dyno::kColumns; k++) { to(0, k); for (int j = 0; j < int(boost * 20 + .5); j++) h.Change(1); } h.Pull(); }
        Check(go(dyno::kSparkTable), "the ignition table");
        const double before = h.Last().peakPower; int rounds = 0, changes = 0; bool clean = false;
        for (; rounds < 40; rounds++) {
            std::vector<std::pair<int, int>> todo; bool red = false;
            for (int r = 0; r < 12; r++) for (int k = 0; k < dyno::kColumns; k++) if (const auto tip = h.TipOf(r, k); tip.way) todo.push_back({r * dyno::kColumns + k, tip.way}), red |= tip.state == DynoVisit::kTrouble;
            if (clean) Check(!red, "an arrow of the ignition brought knock");
            clean |= !red;
            if (rounds == 1) picture(h, "coach-spark-round.png");
            if (todo.empty()) break;
            for (const auto& [cell, way] : todo) to(cell / dyno::kColumns, cell % dyno::kColumns), h.Change(way), changes++;
            h.Pull(); Check(go(dyno::kSparkTable), "the ignition table");
        }
        std::printf("ignition, boost +%.1f: %d rounds, %d changes, %.0f > %.0f HP, %.0f %%, knock %s\n", boost, rounds, changes, before, h.Last().peakPower, h.Last().percent, clean ? "never after it was clean" : "stays");
        Check(clean && rounds < 40, "the arrows of the ignition never end");
      }
      for (const char* id : {"zft6n", "zbc3n", "n234n", "ulcun", "h2ssn", "efesr"}) { // as they left the factory: nearly all of their power is there
        const auto other = PackCarId(id); auto stock = *CatalogueCarConfig(t, other); stock.pad82 = dyno::kNoMap;
        DynoVisit h(t, other, stock, id, dice); h.Pull();
        std::printf("stock %s (carburettor %d, original %d): %.0f HP, scale %.0f %%, shown %s; %s\n", id, h.Parts().carburettor, h.Parts().original, h.Last().peakPower, h.Last().percent, h.PotentialText().c_str(), h.Message().c_str());
        Check(h.Potential() > 85, "a stock car's potential"); picture(h, ("stock-" + std::string(id) + ".png").c_str());
      }
      { // too much timing at one place: red cells, and View goes there first
        DynoVisit h(t, car, own, "BMW 330Ci", dice);
        if (!h.Advanced()) h.AskMode(), h.ChooseMode(1);
        h.AskMode(), h.EnterMode();
        for (int k = 0; k < 200 && !(h.Page() == DynoVisit::kTable && h.OpenTable() == dyno::kSparkTable); k++) h.GoOn();
        Check(h.OpenTable() == dyno::kSparkTable, "no way to the ignition table");
        const int row = h.CellRow(), column = h.CellColumn();
        const auto knocks = [&] { for (const auto& s : h.Guide()) if (s.row >= 0 && s.table == dyno::kSparkTable) return s.state == DynoVisit::kTrouble; return false; };
        for (int k = 0; k < 14 && !knocks(); k++) h.Change(1), h.Pull();
        Check(knocks(), "the coach does not see the knock"), h.CloseMap(), h.GoOn();
        const auto tip = h.TipOf(h.CellRow(), h.CellColumn());
        picture(h, "coach-cell-knock.png");
        Check(h.Page() == DynoVisit::kTable && tip.state == DynoVisit::kTrouble && tip.way < 0, "View does not lead to the knock");
        std::printf("coach: knock planted at %d,%d, View goes to %d,%d: %s\n", row, column, h.CellRow(), h.CellColumn(), tip.text.c_str());
        picture(h, "coach-cell-knock.png");
        for (int k = 0; k < 40 && knocks(); k++) { h.GoOn(); if (h.Page() == DynoVisit::kTable) h.Change(-1); h.Pull(); }
        Check(!knocks(), "following the coach does not take the knock out"), picture(h, "coach-cell-clean.png");
      }
      { const auto from = std::chrono::steady_clock::now(); for (int k = 0; k < 20; k++) (void)g.Draw(1, {}); const auto mid = std::chrono::steady_clock::now(); g.ShowTutorial(false); for (int k = 0; k < 20; k++) (void)g.Draw(1, {}); const auto end = std::chrono::steady_clock::now();
        std::printf("coach: a picture %.1f ms with it, %.1f ms without\n", std::chrono::duration<double, std::milli>(mid - from).count() / 20, std::chrono::duration<double, std::milli>(end - mid).count() / 20); picture(g, "coach-off.png"); }
      Check(reds(g.Guide()) <= bad && g.Last().percent >= start - 3, "the coach makes it worse"); }
    { auto none = tuned("zbc3n", 1); none.pad82 = dyno::kNoMap; DynoVisit g(t, car, none, "BMW 330Ci", dice); while (g.HireTuner(99999)) {} for (const auto& s : guide(g, "simple")) Check(s.state != DynoVisit::kTrouble || s.now.find("clutch") != std::string::npos, "the coach finds trouble in the tuner's map: " + s.now); for (int k = 0; k < 9; k++) g.Move(0, -1); g.Move(0, 1); for (int k = 0; k < 8; k++) g.Change(1);
      Check(g.Changed(), "changed"), picture(g, "coach-changed.png"), g.GoOn(), Check(g.OnButtons() && g.Selected() == DynoVisit::kPull, "first a pull"), g.Pull();
      Check(reds(g.Guide()) > 0, "the coach does not see knock"); g.GoOn(), picture(g, "coach-knock.png"), Check(g.Page() == DynoVisit::kClassic && !g.OnButtons(), "the simple page's rows"); }
    { const auto stock = PackCarId("zvg1n"); DynoVisit g(t, stock, *CatalogueCarConfig(t, stock), "Golf GTI", dice); guide(g, "carb"); }
    { auto plain = *CatalogueCarConfig(t, car); DynoVisit g(t, car, plain, "BMW 330Ci", dice); Check(g.Guide().size() == 1, "a locked ECU"); guide(g, "locked"), g.GoOn(); }
    { // Advanced beside Simple: maps of the time when each kind had a number of its own
        auto simple = *dyno::Find(id), tables = simple;
        simple.sets.reset(), tables.sets.reset(), simple = five, simple.sets.reset(), simple.hold = 0, simple.tables = nullptr, simple.modes = false, simple.mode = dyno::kWhole;
        const auto p = DynoPartsOf(t, own);
        if (tables.mode != dyno::kAdvanced || !tables.tables) Check(false, "no tables to start from");
        tables.other = dyno::Save(simple), tables.modes = false;
        auto three = own;
        three.pad82 = dyno::Save(tables);
        DynoVisit m(t, car, three, "BMW 330Ci", dice);
        const auto mode = [&](int way) { m.AskMode(), m.Move(way, 0), m.EnterMode(); };
        Check(m.Advanced() && m.Map().tables->SameCells(*tables.tables), "old tables are Advanced");
        const double full = m.Last().peakPower;
        mode(-1);
        const double normal = m.Last().peakPower;
        Check(!m.Advanced() && m.Map().boost10 == simple.boost10 && m.Map().ignition == simple.ignition && m.Map().fuel == simple.fuel, "old zones are Normal");
        mode(1), Check(m.Advanced() && m.Last().peakPower == full, "back to the tables");
        m.OpenMap(), m.MoveCell(-20, -20, false), m.MoveCell(20, 20, true), m.Change(-4), m.CloseMap(), m.Pull();
        const double changed = m.Last().peakPower;
        mode(-1), Check(m.Last().peakPower == normal && changed != full, "the cells reach Normal");
        m.NextMode(), Check(m.Map().mode == dyno::kEco && m.Last().peakPower < normal, "Eco beside tables"), picture(m, "sets-eco.png");
        mode(1), Check(m.Last().peakPower == changed, "Advanced after Eco");
        three.pad82 = m.Store();
        const auto kept = m.Map();
        dyno::SetStore(store);
        const auto read = dyno::CurrentMap(three.pad82, p);
        Check([&]{for(size_t k=0;k<3;k++){const auto &a=read.sets->at[k],&b=kept.sets->at[k];if(a.rows!=b.rows||a.hold!=b.hold||a.smoke!=b.smoke||a.percent!=b.percent||bool(a.tables)!=bool(b.tables)||(a.tables&&!a.tables->SameCells(*b.tables)))return false;}return read.mode==kept.mode&&read.hold==kept.hold&&read.boost10==kept.boost10;}() && read.sets->at[0].tables->SameCells(*kept.sets->at[0].tables) && !read.sets->at[2].tables, "three maps with tables from the file");
        for (int k = 0; k < 3; k++) {
            dyno::Trim wheel;
            wheel.mode = k;
            const auto now = dyno::Trimmed(dyno::Raced(read, p), p, wheel);
            const double share = (1000 - now.hold) / 1000.;
            Check(std::abs(dyno::TrimPower(p, dyno::Raced(read, p), wheel, 5000) - share * dyno::Read(p, now, 5000, 1).multiplier / dyno::Read(p, read, 5000, 1).multiplier) < .02, "the D-pad to map " + std::to_string(k));
        }
        m.LoadBaseMap(), Check(m.Advanced() && !m.Map().tables->SameCells(*kept.sets->at[0].tables) && m.Map().sets->at[1].rows == kept.sets->at[1].rows, "a base map in Advanced");
    }
    { // the datalog: kept with the map, shown on the tables, carried over to the next map
        const std::string logs = std::string(argv[2]) + "/dyno-log.txt";
        std::remove(logs.c_str()), dyno::datalog::SetStore(logs);
        const auto stored = dyno::Find(id);
        own.pad82 = id;
        const auto p = DynoPartsOf(t, own);
        { DynoVisit none(t, car, own, "BMW 330Ci", dice); Check(!none.HasDrive(), "a drive nobody drove"); none.ToggleDrive(); }
        dyno::Datalog log;
        for (int f = 0; f < 5400; f++) { // three minutes up through the gears, with bends
            const double u = f % 150 / 150., rpm = 2800 + 4200 * u, pedal = f % 900 < 600 ? 1 : .3 + .5 * std::abs(std::sin(f / 40.)), charge = pedal * std::min(1.0, .4 + 2 * u);
            double kpa = 0;
            const auto r = dyno::ReadDriven(p, *stored, *stored, rpm, charge, pedal, 1, &kpa);
            const bool knock = kpa > 200 && rpm > 4500 && rpm < 5200;
            log.Add(dyno::ZoneAt(p, rpm), kpa, pedal, {1, r.afr, knock ? 2.4 : 0, r.exhaustTemp, false});
        }
        dyno::datalog::Keep(id, log), dyno::datalog::SetStore(logs);
        const auto read = dyno::datalog::Find(id);
        Check(read && read->frames == log.frames && !dyno::datalog::Find(id + 1), "the log on disk");
        for (size_t i = 0; i < log.load.size(); i++) Check(read->load[i].frames == log.load[i].frames && std::abs(read->load[i].afr - log.load[i].afr) <= 1e-3 * log.load[i].afr, "a cell of the log");
        for (int k = 0; k < dyno::kTables; k++) { int all = 0; for (const auto& c : log.Cells(p, dyno::Table(k))) all += c.frames; Check(all == (dyno::TableRows(p, dyno::Table(k)).empty() ? 0 : log.frames), "frames lost between the cells"); }
        DynoVisit d(t, car, own, "BMW 330Ci", dice);
        Check(d.HasDrive(), "the drive is not there");
        d.AskMode(), d.Move(1, 0), d.EnterMode(), d.ToggleDrive();
        Check(d.Message().find("knocked") != std::string::npos, d.Message());
        picture(d, "log-1-list.png");
        d.OpenMap(), d.MoveCell(0, 0, false), picture(d, "log-2-ignition.png");
        d.Change(-1), picture(d, "log-3-changed.png");
        const int next = d.Store();
        Check(next != id && dyno::datalog::Find(next), "the log does not follow the new map");
        d.Pull(), picture(d, "log-4-pull.png");
    }
    std::cout << "dyno tables OK\n";
    return 0;
} catch (const std::exception& e) { std::cerr << "FAILED: " << e.what() << '\n'; return 1; } }
