// The VTEC changeover (gt2formats/vtec.h, game/sim/vtec.h): argv[1] = the assets folder, argv[2] = a folder for the pictures, argv[3] = the disc, for a race.
#include <algorithm>
#include <cmath>
#include <cstring>
#include <fstream>
#include <iostream>
#include <iterator>
#include <memory>
#include <set>
#include <stdexcept>

#include "../tools/gt2game/dyno_page.h"
#include "../tools/gt2game/turbo_fit.h"
#include "game/audio/computed_engines.h"
#include "game/career/garage.h"
#include "game/career/tuning.h"
#include "game/sim/race_sim.h"
#include "game/sim/vtec.h"
#include "gt2export/png_writer.h"
#include "gt2formats/car_info.h"
#include "gt2formats/car_params.h"
#include "gt2formats/dyno_tune.h"
#include "gt2formats/vtec.h"
#include "gt2vfs/disc_image.h"
#include "gt2vfs/gtfs.h"
#include "race_common.h"
using namespace gt2;
using namespace gt2game;
static void Check(bool ok, const std::string& what) { if (!ok) throw std::runtime_error(what); }

static void CheckRace(const char* path) { // a full throttle start with the cams as sold, at the ideal point, far too late, and without the mark
    DiscImage disc(path);
    GtfsVolume vol(disc);
    const auto tables = CarParamTables::Load(vol);
    sim::ShellState shell;
    shell.gameMode = 2;
    DataOptions options;
    options.shell = &shell;
    const uint32_t id = PackCarId("hcvrn");
    struct End { std::vector<uint8_t> body; double speed = 0; int up = 0, down = 0, low = 99999, high = 0; };
    const auto drive = [&](bool marked, int point, bool lift) {
        CarConfig config = CatalogueCarConfig(tables, id).value();
        if (marked) vtec::Mark(tables, config), config.pad82 = dyno::kNoMap;
        if (const int row = career::PartRow(tables, 6, id); row >= 0) config.computer = uint16_t(row);
        const dyno::Parts parts = DynoPartsOf(tables, config);
        dyno::Map map = dyno::FactoryMap(parts);
        map.parts = parts.Key(), map.vtec100 = point;
        if (marked) config.pad82 = dyno::Save(map);
        RaceData data;
        LoadRaceTrack(disc, vol, "test_in2", options, data);
        AddCarRecord(vol, tables, id, config, 0, data);
        auto race = std::make_unique<sim::RaceSim>();
        RaceOptions one;
        one.countdown = false;
        SetupRace(*race, data, 1, one);
        End end;
        bool big = false;
        for (int k = 0; k < 330; k++) {
            sim::PadRecord pad{};
            pad.flags = 7, pad.throttle = lift && k > 250 ? 0 : 4096;
            race->Step(&pad);
            const sim::CarBody& b = race->CarAt(0).body;
            const int rpm = int(int64_t(b.engineSpeed) * 60 >> 12);
            if (b.vtecBigCam && !big) end.up++, end.low = std::min(end.low, rpm);
            if (!b.vtecBigCam && big) end.down++, end.high = std::max(end.high, rpm);
            big = b.vtecBigCam;
        }
        const sim::CarBody& b = race->CarAt(0).body;
        const auto* bytes = reinterpret_cast<const uint8_t*>(&b);
        end.body.assign(bytes, bytes + sizeof b), end.speed = b.forwardSpeed / 4096. * 3.6;
        return end;
    };
    const End sold = drive(true, 0, false), best = drive(true, 54, false), late = drive(true, 80, false), disc0 = drive(false, 0, false), off = drive(true, 0, true);
    std::printf("Civic Type R after 11 s: %.1f km/h as sold, %.1f at the ideal point, %.1f at 8000, %.1f without the mark; %d changes up\n", sold.speed, best.speed, late.speed, disc0.speed, sold.up);
    Check(sold.up > 0 && disc0.up == 0 && disc0.body[offsetof(sim::CarBody, vtecChangeover)] == 0, "the cams change in the wrong car");
    Check(off.down > 0 && drive(true, 0, false).body == sold.body, "the cams never come back, or a replay is another race");
    Check(best.speed >= sold.speed && late.speed < sold.speed && disc0.speed >= sold.speed, "the changeover does not reach the wheels");
}

int main(int argc, char** argv) try {
    Check(argc > 2, "vtec_checks <assets> <pictures> [disc]");
    const std::string assets = argv[1];
    std::ifstream f(assets + "/carparam/usa_gtmode_data.dat.gz", std::ios::binary);
    const CarParamTables t(std::vector<uint8_t>{std::istreambuf_iterator<char>(f), {}});
    const auto record = [&](CarConfig c) { sim::CarParams p{}; career::BuildMenuRecord(t, c, p); return p; };
    const auto figures = [&](const CarConfig& c) { auto p = record(c); std::array<uint8_t, 0x200> o{}; career::CarPowerFigures(p, o.data()); return o; };
    const auto word = [](const std::array<uint8_t, 0x200>& o, size_t at) { return int(o[at] | o[at + 1] << 8); };

    // Which cam breathes when, and the way back.
    Check(sim::CamShare(4000, 5000, false) == 4096 && sim::CamShare(6000, 5000, true) == 4096, "the right cam loses something");
    for (int rpm = 5000; rpm < 9000; rpm += 50) Check(sim::CamShare(rpm + 50, 5000, false) <= sim::CamShare(rpm, 5000, false) && sim::CamShare(10000 - rpm - 50, 5000, true) <= sim::CamShare(10000 - rpm, 5000, true), "the loss does not grow");
    Check(!sim::BigCam(false, 5599, 5600) && sim::BigCam(false, 5600, 5600) && sim::BigCam(true, 5400, 5600) && !sim::BigCam(true, 5399, 5600) && !sim::BigCam(false, 5500, 5600), "the hysteresis");

    int cars = 0, turning = 0;
    std::set<std::string> covered;
    double least = 9, most = 0;
    for (size_t i = 0; i < t.RowCount(kCarCatalogueTable); i++) {
        uint32_t id = 0;
        std::memcpy(&id, t.Row(kCarCatalogueTable, i).data(), 4);
        const auto sold = id ? CatalogueCarConfig(t, id) : std::nullopt;
        if (!sold) continue;
        const std::string name = UnpackCarId(id) + ": ";
        Check(!vtec::Marked(*sold), name + "the disc uses the mark");
        CarConfig own = *sold;
        const auto engine = vtec::EngineOf(t.RowAs<EngineRow>(kTableEngine, own.engine).carId);
        Check(vtec::Mark(t, own) == (engine.kind != vtec::Kind::kNone) && !vtec::Mark(t, own), name + "the mark");
        Check(record(*sold).reserved15E[13] == 0 && vtec::ChangeoverOf(t, *sold) == (engine.kind == vtec::Kind::kLift ? engine.factory : 0), name + "a car without the mark");
        if (engine.kind == vtec::Kind::kNone) { Check(own.flags == sold->flags, name + "marked without VTEC"); continue; }
        covered.insert(UnpackCarId(id));
        if (engine.Turns()) { // fuller at the bottom, the same figures on the card, and no jump where it turns back
            turning++, own.pad82 = dyno::kNoMap;
            const auto a = figures(*sold), b = figures(own);
            const auto p = record(own), q = record(*sold);
            double gain = 0;
            for (int k = 0; k < p.torquePointCount; k++) Check(p.torque[k] >= q.torque[k], name + "less torque"), gain = std::max(gain, double(p.torque[k]) / std::max<int>(1, q.torque[k]) - 1);
            Check(gain < .055, name + "too much");
            if (gain < .005) std::printf("%snothing gained\n", name.c_str());
            Check(std::abs(word(a, 0) - word(b, 0)) <= 1 && std::abs(word(a, 4) - word(b, 4)) <= 3, name + "the peaks moved: " + std::to_string(word(a, 0)) + " " + std::to_string(word(a, 4)) + " -> " + std::to_string(word(b, 0)) + " " + std::to_string(word(b, 4)));
            const bool set = engine.kind == vtec::Kind::kSwitch;
            Check(p.reserved15E[13] == (set ? sim::kPhaseMark : 0) && (DynoPartsOf(t, own).vtecFactory > 0) == set, name + "the record");
            if (set) Check(std::abs(double(sim::CamShare(engine.factory, engine.ideal, true, true)) / sim::CamShare(engine.factory, engine.ideal, false, true) - 1) < .03, name + "a step");
            continue;
        }
        cars++;
        own.pad82 = dyno::kNoMap;
        const auto a = figures(*sold), b = figures(own);
        Check(std::abs(word(a, 0) - word(b, 0)) <= 1 && word(a, 2) == word(b, 2), name + "the peak power moved: " + std::to_string(word(a, 0)) + "@" + std::to_string(word(a, 2)) + " -> " + std::to_string(word(b, 0)) + "@" + std::to_string(word(b, 2)));
        const auto p = record(own);
        Check(p.reserved15E[13] == sim::kVtecMark && p.reserved15E[11] * 100 == engine.factory && p.reserved15E[12] * 50 == engine.ideal, name + "the record");
        const double step = double(sim::CamShare(engine.factory, engine.ideal, true)) / sim::CamShare(engine.factory, engine.ideal, false) - 1;
        least = std::min(least, step), most = std::max(most, step);
        Check(step > .045 && step < .15, name + "the step");
        for (const char* what : {"cams", "exhaust", "turbo"}) { // the ideal point moves the way it does on a real one
            CarConfig c = own;
            const int kind = what[0] == 'c' ? 0x2A : what[0] == 'e' ? 0 : 0x2F;
            if (!kind) continue;
            if (what[0] == 't') { const int row = career::PartRow(t, kind, id); if (row >= 0) c.turboKit = uint16_t(row), Check(DynoPartsOf(t, c).vtecIdeal < engine.ideal, name + "a turbo"); }
        }
    }
    std::printf("%d cars with VTEC, %.0f to %.0f%% more torque as the cams change\n", cars, least * 100, most * 100);
    std::printf("%d cars with an intake cam that turns\n", turning);
    Check(cars > 125 && turning > 120, "too few cars");
    for (const char* id : {"m2min", "mfton", "n2snn", "t2cyn", "n2skn", "nt33n", "t2lvn", "ia56n", "zbc3n", "t2ssn", "z0456"}) Check(covered.contains(id), std::string(id) + " is missing");

    // The dyno: the setting, its limits, the store and the picture.
    const auto store = std::filesystem::path(argv[2]) / "vtec-maps.txt";
    std::filesystem::remove(store);
    dyno::SetStore(store);
    const uint32_t id = PackCarId("h2s2n");
    CarConfig own = *CatalogueCarConfig(t, id);
    vtec::Mark(t, own), own.pad82 = dyno::kNoMap;
    Check(career::PartRow(t, 6, id) >= 0, "an ECU for the S2000");
    CarConfig locked = own;
    own.computer = uint16_t(career::PartRow(t, 6, id));
    uint32_t dice = 7;
    const auto random = [&] { dice = dice * 1103515245 + 12345; return double(dice >> 8 & 0xFFFF) / 65536; };
    const auto save = [&](const DynoVisit& v, const char* name, double reveal = 1) {
        DynoFrame frame;
        frame.reveal = reveal, frame.rpm = v.PullRpm(reveal);
        const auto px = v.Draw(50000, frame);
        std::vector<uint8_t> bytes(px.size() * 4);
        std::memcpy(bytes.data(), px.data(), bytes.size());
        WritePngRgba(std::string(argv[2]) + "/" + name, DynoVisit::kWidth, DynoVisit::kHeight, bytes);
    };
    {
        DynoVisit v(t, id, locked, "Honda S2000", random);
        v.Move(0, -1);
        Check(v.OnButtons(), "a locked ECU can be set");
        save(v, "vtec-locked.png");
    }
    DynoVisit v(t, id, own, "Honda S2000", random);
    const auto percentAt = [&](int point) { auto m = v.Map(); m.vtec100 = point; return v.Percent(m); };
    const int ideal = dyno::IdealChangeover(v.Parts(), v.Map().seed);
    int found = 0;
    for (int p = dyno::kLeastVtec100; p <= dyno::kMostVtec100; p++) if (!found || percentAt(p) > percentAt(found)) found = p;
    std::printf("S2000: ideal %d, the page finds %d00; percent at 3000: %.0f, ideal: %.0f, factory: %.0f, 8000: %.0f\n", ideal, found, percentAt(30), percentAt(found), percentAt(0), percentAt(80));
    Check(std::abs(found * 100 - ideal) <= 100, "the best point is not the ideal one");
    Check(percentAt(found) > percentAt(0) + 3 && percentAt(30) < percentAt(found) - 5 && percentAt(80) < percentAt(0) - 5, "the setting is not worth finding");
    const double asSold = percentAt(0);
    v.Move(0, -1), v.Move(9, 0), v.Change(-1);
    Check(v.Map().camOff && dyno::Changeover(v.Parts(), v.Map()) == dyno::kNoChangeover && v.Percent(v.Map()) < asSold - 5, "VTEC off: " + std::to_string(v.Map().camOff) + " " + std::to_string(v.Percent(v.Map())));
    v.Pull(), save(v, "vtec-off.png");
    v.Move(0, -1), v.Change(1);
    Check(v.Map().vtec100 == 0 && v.Message().find("is off") != std::string::npos, "the changeover of cams that are off");
    v.Move(0, 1), v.Move(9, 0), v.Change(1);
    Check(!v.Map().camOff, "VTEC on again");
    v.Move(0, -1), v.Move(9, 0);
    v.Change(-1);
    Check(v.Map().vtec100 == 58, "the cell: " + std::to_string(v.Map().vtec100));
    for (int i = 0; i < 90; i++) v.Change(1);
    Check(v.Map().vtec100 == dyno::kMostVtec100, "the top");
    for (int i = 0; i < 10; i++) v.Change(-1);
    v.Pull(), save(v, "vtec-late.png");
    while (v.Map().vtec100 > found) v.Change(-1);
    v.Pull(), save(v, "vtec-ideal.png"), save(v, "vtec-pulling.png", .6);
    const uint16_t number = v.Store();
    own.pad82 = number;
    Check(number && vtec::ChangeoverOf(t, own) == found * 100, "the car does not run its map");
    dyno::SetStore(store);
    Check(dyno::Find(number) && dyno::Find(number)->vtec100 == found && *dyno::Find(number) == v.Map(), "the store loses the setting");
    v.LoadBaseMap();
    Check(v.Map().vtec100 == 0, "the base map keeps the setting");
    Check(v.HireTuner(100000), "the tuner: " + v.Message());
    std::printf("the tuner sets %d00 and says: %s\n", v.Map().vtec100, v.Message().c_str());
    Check(std::abs(v.Map().vtec100 * 100 - ideal) <= 300 && dyno::Warnings(v.Parts(), v.Map()) < 1e-6, "the tuner's cams");
    save(v, "vtec-tuner.png");
    for (const char* other : {"t2cyn", "n2skn"}) { // the other makers' cell: a big step and a gentle one
        const uint32_t one = PackCarId(other);
        CarConfig c = *CatalogueCarConfig(t, one);
        vtec::Mark(t, c), c.computer = uint16_t(career::PartRow(t, 6, one)), c.pad82 = dyno::kNoMap;
        DynoVisit w(t, one, c, other, random);
        const int point = dyno::IdealChangeover(w.Parts(), w.Map().seed);
        auto good = w.Map(), bad = w.Map();
        good.vtec100 = (point + 50) / 100, bad.vtec100 = dyno::kLeastVtec100;
        std::printf("%s: %.0f%% at the ideal %d, %.0f%% as sold, %.0f%% at 3000\n", other, w.Percent(good), point, w.Percent(w.Map()), w.Percent(bad));
        Check(w.Percent(good) >= w.Percent(w.Map()) && w.Percent(bad) < w.Percent(good) - 1, std::string(other) + ": the setting");
        w.Move(0, -2), w.Move(9, 0), w.Change(1), w.Pull(), save(w, (std::string("vtec-") + other + ".png").c_str());
    }
    // The cams that turn: what every car gains and loses, and the page. Nothing set drives as before; the ideal is the best, far from it costs.
    int angles = 0, windows = 0, switches = 0;
    double mostGain = 0, mostLoss = 0;
    for (const std::string& name : covered) {
        const uint32_t one = PackCarId(name);
        CarConfig c = *CatalogueCarConfig(t, one);
        vtec::Mark(t, c);
        if (const int row = career::PartRow(t, 6, one); row >= 0) c.computer = uint16_t(row);
        const dyno::Parts parts = DynoPartsOf(t, c);
        Check(parts.camMode != dyno::kNoCams, name + ": nothing to set");
        dyno::Map made = dyno::FactoryMap(parts, 77), best = made;
        dyno::SetIdealCams(best, parts);
        dyno::Map held = best;
        dyno::Clamp(held, parts);
        if (!parts.computer) continue;
        Check(held == best, name + ": the ideal is out of reach");
        for (int rpm = 1500; rpm < 8000; rpm += 250) {
            Check(dyno::CamGain(parts, made, rpm) == 1, name + ": the factory's setting is not 1");
            const double gain = dyno::CamGain(parts, best, rpm);
            Check(gain >= .999 && gain < 1.06, name + ": the ideal gives " + std::to_string(gain));
            mostGain = std::max(mostGain, gain - 1);
            dyno::Map bad = best;
            if (parts.camMode == dyno::kCamAngle) for (int& a : bad.camAngle) a = a > 20 ? 0 : 45;
            else if (parts.camMode == dyno::kCamWindow) bad.camOn100 = 40, bad.camOff100 = 45;
            else if (parts.camMode == dyno::kCamSwitch) bad.camOn100 = 40;
            else continue;
            mostLoss = std::max(mostLoss, 1 - dyno::CamGain(parts, bad, rpm)), Check(dyno::CamGain(parts, bad, rpm) <= gain + 1e-9, name + ": a bad setting is better");
        }
        angles += parts.camMode == dyno::kCamAngle, windows += parts.camMode == dyno::kCamWindow, switches += parts.camMode == dyno::kCamSwitch;
    }
    std::printf("cams to set: %d by the angle, %d between two speeds, %d with a changeover too; at most +%.1f%% and -%.1f%%\n", angles, windows, switches, mostGain * 100, mostLoss * 100);
    Check(angles > 50 && windows > 12 && switches > 10 && mostLoss > .05, "too few cars, or nothing to lose");
    for (const char* other : {"zbc3n", "zbe8n", "n2skn", "z0189"}) {
        const uint32_t one = PackCarId(other);
        CarConfig c = *CatalogueCarConfig(t, one);
        vtec::Mark(t, c), c.pad82 = dyno::kNoMap;
        if (const int row = career::PartRow(t, 6, one); row >= 0) c.computer = uint16_t(row);
        for (const int stage : {0, 3}) {
            CarConfig k = c;
            for (uint32_t i = 0; stage && i < t.RowCount(kTableNaTune); i++)
                if (const auto& r = t.RowAs<EngineTuneRow>(kTableNaTune, i); r.carId == one && r.stage == stage) k.naTune = uint16_t(i);
            if (stage && DynoPartsOf(t, k).camStage != stage) continue; // no such kit for it
            DynoVisit w(t, one, k, other, random);
            const dyno::Map start = w.Map();
            const double sold = w.Percent(start);
            dyno::Map ideal = start, none = start, wrong = start;
            dyno::SetIdealCams(ideal, w.Parts()), none.camOff = true;
            if (w.Parts().camMode == dyno::kCamAngle) wrong.camSet = true, wrong.camAngle = {0, 0, 45, 45, 45};
            else wrong.camOn100 = 38;
            std::printf("%s, cams stage %d: %.1f%% as sold, ideal %.1f%%, off %.1f%%, wrong %.1f%%\n", other, w.Parts().camStage, sold, w.Percent(ideal), w.Percent(none), w.Percent(wrong));
            Check(w.Percent(ideal) >= sold && w.Percent(none) < sold && w.Percent(wrong) < sold, std::string(other) + ": the cams' settings");
            // The cells: on and off, the row, its limits, the store, the car itself.
            w.Move(0, -2), w.Move(-9, 0), w.Change(3);
            const dyno::Map set = w.Map();
            Check(!(set == start) && (w.Parts().camMode == dyno::kCamAngle ? set.camAngle[0] == dyno::FactoryCamAngle(w.Parts(), 0) + 3 : set.camOn100 > 0), std::string(other) + ": the first cell, " + w.Message());
            for (int i = 0; i < 99; i++) w.Change(1);
            const auto span = dyno::CamSpanOf(w.Parts(), w.Map());
            Check(w.Parts().camMode == dyno::kCamAngle ? w.Map().camAngle[0] == dyno::kMostCamAngle : span.on + 500 == span.off, std::string(other) + ": the limit");
            w.Move(9, 0);
            for (int i = 0; i < 99; i++) w.Change(-1);
            for (int i = 0; i < 12; i++) w.Change(1);
            w.Pull(), save(w, (std::string("cams-") + other + (stage ? "-3" : "") + ".png").c_str());
            CarConfig kept = k;
            kept.pad82 = w.Store();
            const auto a = record(kept), b = record(k);
            Check(kept.pad82 && std::memcmp(a.torque, b.torque, sizeof a.torque) != 0, std::string(other) + ": the car does not run it");
            dyno::SetStore(store);
            Check(dyno::Find(kept.pad82) == w.Map(), std::string(other) + ": the store");
            w.Move(0, 1), w.Move(9, 0), w.Change(-1);
            Check(w.Map().camOff, std::string(other) + ": off"), w.Pull(), Check(w.Last().fixedCam.empty(), "a line without the cam beside a cam that is off");
            save(w, (std::string("cams-off-") + other + ".png").c_str());
            int n = 0;
            while (w.HireTuner(99999)) Check(++n < 40, "the tuner never ends");
            Check(n > 0 && !w.Map().camOff && dyno::Warnings(w.Parts(), w.Map()) < 1e-6, std::string(other) + ": the tuner, " + w.Message());
            std::printf("   the tuner: %d visits, %.1f%%\n", n, w.Percent(w.Map()));
        }
    }
    for (const char* other : {"zbc3n", "ia56n", "z0456", "z0642", "hcvrn"}) { // the graph shows what a turning cam adds, and only that
        const uint32_t one = PackCarId(other);
        CarConfig c = *CatalogueCarConfig(t, one);
        vtec::Mark(t, c), c.pad82 = dyno::kNoMap;
        if (const int row = career::PartRow(t, 6, one); row >= 0) c.computer = uint16_t(row);
        if (const int row = career::PartRow(t, 0x31, one); row >= 0) c.turboKit = uint16_t(row);
        DynoVisit w(t, one, c, other, random);
        w.Pull();
        const auto& r = w.Last();
        Check(r.fixedCam.empty() == !vtec::EngineOf(one).Turns(), std::string(other) + ": the line without the cam");
        double most = 0;
        for (size_t i = 0; i < r.fixedCam.size(); i++) most = std::max(most, r.cold[i].torqueNm - r.fixedCam[i].torqueNm), Check(r.cold[i].torqueNm >= r.fixedCam[i].torqueNm - r.cold[i].torqueNm * .02 - 1, std::string(other) + ": worse with the cam");
        Check(r.fixedCam.empty() || most > 3, std::string(other) + ": nothing to see");
        save(w, (std::string("fixed-") + other + ".png").c_str());
    }
    { // a car without VTEC has no such cell, and a map from elsewhere does not give it one
        CarConfig c = *CatalogueCarConfig(t, PackCarId("nr34n"));
        c.computer = uint16_t(std::max(0, career::PartRow(t, 6, PackCarId("nr34n")))), c.pad82 = dyno::kNoMap;
        dyno::Map m = dyno::FactoryMap(DynoPartsOf(t, c));
        m.vtec100 = 50, dyno::Clamp(m, DynoPartsOf(t, c));
        Check(m.vtec100 == 0 && dyno::Changeover(DynoPartsOf(t, c), m) == 0, "VTEC in a Skyline");
    }

    // The computed sound: the same speed on either cam.
    std::vector<std::u16string> names;
    {
        std::ifstream n(assets + "/carparam/usa_unistrdb.dat.gz", std::ios::binary);
        const std::vector<uint8_t> raw{std::istreambuf_iterator<char>(n), {}};
        names = ParseUniStrDb(raw);
    }
    for (const char* car : {"hcvrn", "h2s2n", "hnsxn", "hprvn", "z0414", "m2min", "t2cyn", "n2snn"}) {
        const auto made = ComputedCarOf(t, names, *CatalogueCarConfig(t, PackCarId(car)), true);
        Check(made.vtec == vtec::EngineOf(PackCarId(car)).factory, std::string(car) + ": the sound does not know its cams");
        double all[2], high[2];
        for (const int big : {0, 1}) {
            audio::ComputedEngines e;
            e.Add(0, audio::computed::DescriptionOf(made));
            audio::ComputedEngineState s;
            s.rpm = made.vtec, s.throttle = 1, s.left = s.right = 1, s.bigCam = float(big);
            e.Set(0, s);
            std::vector<float> x(44100 * 2);
            e.MixStream(x.data(), 44100);
            double sum = 0, top = 0, low = 0;
            for (size_t i = 22050; i < 44100; i++) low += .16 * (x[i * 2] - low), sum += x[i * 2] * x[i * 2], top += (x[i * 2] - low) * (x[i * 2] - low);
            all[big] = 10 * std::log10(sum), high[big] = 10 * std::log10(top);
        }
        std::printf("%s computed, big cams against the small ones: %+.1f dB, above 1 kHz %+.1f dB\n", car, all[1] - all[0], high[1] - high[0]);
        Check(all[1] - all[0] > 1 && all[1] - all[0] < 9, std::string(car) + ": the change is not heard, or a shock");
    }
    if (argc > 3) dyno::SetStore({}), CheckRace(argv[3]);
    std::puts("vtec checks passed");
    return 0;
} catch (const std::exception& e) {
    std::cerr << "FAILED: " << e.what() << '\n';
    return 1;
}
