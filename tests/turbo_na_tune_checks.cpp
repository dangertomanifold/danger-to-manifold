#include "game/career/garage.h"
#include <cstring>
#include <iostream>
#include <memory>
#include <stdexcept>
using namespace gt2;
static void Check(bool ok, const char* msg) { if (!ok) throw std::runtime_error(msg); }
// A GTDT file of zeroed tables: { "GTDT", u16, u16 count, count x { u32 offset, u32 size } }.
static std::vector<uint8_t> Gtdt(const std::vector<size_t>& sizes) {
    std::vector<uint8_t> file(8 + sizes.size() * 8, 0);
    std::memcpy(file.data(), "GTDT", 4);
    const auto put = [&](size_t at, uint32_t v, size_t n) { std::memcpy(file.data() + at, &v, n); };
    put(6, uint32_t(sizes.size()), 2);
    for (size_t i = 0; i < sizes.size(); i++) {
        put(8 + i * 8, uint32_t(file.size()), 4);
        put(12 + i * 8, uint32_t(sizes[i]), 4);
        file.resize(file.size() + sizes[i], 0);
    }
    return file;
}
// Every car parameter table with three zeroed rows, except NA tune row 1 (+20 %), turbo row 1 (upgrade, +50 %)
// and turbo row 2 (a stock turbo: stage 0, +50 %).
static CarParamTables Tables() {
    std::vector<size_t> sizes(2 * kCarParamTableCount, 0);
    for (size_t i = 0; i < kCarParamTableCount; i++) sizes[i] = size_t(kCarParamRowSizes[i]) * 3;
    std::vector<uint8_t> file = Gtdt(sizes);
    const auto row = [&](size_t table, size_t index) {
        uint32_t offset;
        std::memcpy(&offset, file.data() + 8 + table * 8, 4);
        return file.data() + offset + index * kCarParamRowSizes[table];
    };
    reinterpret_cast<EngineTuneRow*>(row(kTableNaTune, 1))->powerPercent = 20;
    auto* turbo = reinterpret_cast<TurboKitRow*>(row(kTableTurboKit, 1));
    turbo->stage = 1; turbo->powerPercent = 50;
    reinterpret_cast<TurboKitRow*>(row(kTableTurboKit, 2))->powerPercent = 50;
    return CarParamTables(std::move(file));
}
// The NA tune and the turbo kit stay fitted together, in either order, and come off one at a time.
int main() { try {
    career::CareerData data{Tables(), CarInfoDirectory({'C', 'A', 'R', 0, 0, 0, 0, 0}), GtModeRaceData(Gtdt({0, 0, 0, 2, 2, 2}))};
    data.exe.base = 0x80092000u;
    data.exe.bytes.assign(0x1000, 0); // empty mapping tables: no row settings to copy
    auto sheet = std::make_unique<career::TuneSheet>();
    auto reset = [&] {
        std::memset(sheet.get(), 0, sizeof(*sheet));
        for (uint32_t i = 0; i < 4; i++) sheet->naTuneRow[i] = 100 + i;
        for (uint32_t i = 0; i < 5; i++) sheet->turboKitRow[i] = 200 + i;
        for (uint32_t i = 0; i < 3; i++) sheet->intercoolerRow[i] = 300 + i;
    };
    auto fitted = [&](int na, int turbo, int cooler) {
        return sheet->stage[career::kTuneNaTune] == na && sheet->stage[career::kTuneTurbo] == turbo && sheet->stage[career::kTuneIntercooler] == cooler &&
               sheet->config.naTune == 100 + na && sheet->config.turboKit == 200 + turbo && sheet->config.intercooler == 300 + cooler;
    };
    auto set = [&](int kind, int stage) { career::SetTuneStage(*sheet, kind, stage, data); };
    reset();
    set(career::kTuneNaTune, 0); set(career::kTuneTurbo, 3); set(career::kTuneIntercooler, 2); set(career::kTuneNaTune, 2);
    Check(fitted(2, 3, 2), "NA tune removed the turbo or the intercooler");
    set(career::kTuneNaTune, 0);
    Check(fitted(0, 3, 2), "removing the NA tune changed the turbo");
    reset();
    set(career::kTuneIntercooler, 0); set(career::kTuneNaTune, 3); set(career::kTuneTurbo, 4);
    Check(fitted(3, 4, 0), "turbo removed the NA tune");
    set(career::kTuneTurbo, 0);
    Check(fitted(3, 0, 0), "removing the turbo changed the NA tune");
    const auto power = [&](uint16_t na, uint16_t turbo) {
        CarConfig config{};
        config.naTune = na; config.turboKit = turbo;
        sim::CarParams record{};
        career::BuildMenuRecord(data.tables, config, record);
        return int(record.powerPercentTop);
    };
    const int stock = power(0, 0), na = power(1, 0), turbo = power(0, 1), both = power(1, 1), stockTurbo = power(1, 2);
    std::cout << "power x0.1 %: stock " << stock << ", NA " << na << ", turbo " << turbo << ", both " << both << ", NA on a stock turbo " << stockTurbo << "\n";
    Check(stock == 1000 && na == 1200 && turbo == 1500, "single parts changed");
    Check(both == 1650, "NA tune is not halved with a turbo upgrade");
    Check(stockTurbo == 1800, "NA tune on a stock turbo changed");
    std::cout << "Turbo and NA tune together passed\n";
    return 0;
} catch (const std::exception& e) { std::cerr << e.what() << "\n"; return 1; } }
