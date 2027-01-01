// After his work the tuner says whether another session is worth its price, and what he says is true.
#include <cstdio>
#include <fstream>
#include <iostream>
#include <random>
#include "../tools/gt2game/dyno_page.h"
#include "../tools/gt2game/page_canvas.h"
#include "game/career/garage.h"
#include "game/career/tuning.h"
#include "gt2formats/car_info.h"
#include "gt2formats/dyno_tune.h"
#include "gt2formats/fuel_parts.h"
using namespace gt2;
using gt2game::DynoVisit;
static void Check(bool ok, const std::string& what) { if (!ok) throw std::runtime_error(what); }

int main(int argc, char** argv) {
    try {
        Check(argc > 1, "assets folder");
        std::ifstream f(std::string(argv[1]) + "/carparam/usa_gtmode_data.dat.gz", std::ios::binary);
        CarParamTables t(std::vector<uint8_t>{std::istreambuf_iterator<char>(f), {}});
        std::mt19937 rng(7);
        auto random = [&] { return std::uniform_real_distribution<double>(0, 1)(rng); };
        const auto wide = [](const std::string& s) { return gt2game::page::Canvas::Width(gt2game::page::font::kSmall, s); };
        int again = 0, done = 0, held = 0, needless = 0, widest = 0, jobs = 0, drops = 0;
        double worst = 0;
        const int part = argc > 3 ? std::atoi(argv[2]) : 0, parts = argc > 3 ? std::max(1, std::atoi(argv[3])) : 1; // "1 4": the second quarter of the cars
        int car_ = -1;
        for (const char* id : {"zbc3n", "zpa6n", "zct5n", "zcx2n", "zmc2n", "zpd3n", "zbcdn", "zbd0n", "zse1n", "efesr", "hcvrn", "t2ssn", "nr34n", "zbe8n", "z0456", "z0757", "n180n", "t2can", "siptn", "zfs8n", "zhc3n"})
            for (int stage = 0; stage <= 4; stage++) for (int fed = 0; fed < 2; fed++) {
                if (stage == 0 && fed == 0) car_++;
                if (car_ % parts != part) continue;
                const auto car = PackCarId(id);
                const auto sold = CatalogueCarConfig(t, car);
                if (!sold) { if (!stage && !fed) std::printf("%s: not there\n", id); continue; }
                auto own = *sold;
                if (!own.pad82) own.pad82 = dyno::kNoMap; // as in a garage
                if (const int ecu = career::PartRow(t, 6, car); ecu > 0) own.computer = uint16_t(ecu);
                if (stage) {
                    const int kit = career::PartRow(t, 0x2D + stage, car);
                    if (kit <= 0) continue;
                    own.turboKit = uint16_t(kit);
                    const auto r = t.Row(kTableTurboKit, own.turboKit);
                    own.turboBoost10 = r[10], own.turboSpoolRpm100 = r[11], own.turboSpoolRate10 = r[12];
                }
                if (fed) fuel::Fit(own, fuel::kIgnition, 2), fuel::Fit(own, fuel::kFuel, 2);
                const std::string who = std::string(id) + " stage " + std::to_string(stage) + (fed ? " fed" : "");
                for (int k = 0; k < 3; k++) {
                    DynoVisit v(t, car, own, id, random);
                    v.Say("-");
                    bool promised = false, finished = false;
                    std::string said;
                    double share = 0;
                    int n = 0;
                    while (true) {
                        const double before = v.Percent(v.Map()), power = v.Last().hotPower;
                        const bool worked = v.HireTuner(99999);
                        const double now = v.Percent(v.Map());
                        Check(now <= 80.5 || now <= before + 1e-9, who + ": the tuner went past his 80, " + std::to_string(before) + " > " + std::to_string(now));
                        if (promised) Check(worked && now > before + .5, who + ": he promised more and did not deliver, " + std::to_string(before) + " > " + std::to_string(now) + " " + v.Message());
                        if (worked && n) { jobs++; const double lost = 100 - 100 * v.Last().hotPower / power; if (lost > .3) { drops++; if (lost > worst) worst = lost, std::printf("  %s: %.0f > %.0f HP hot, %.0f > %.0f %%\n", who.c_str(), power, v.Last().hotPower, before, now); } }
                        if (finished && worked) { needless++; Check(now < before + 6, who + ": his limit was not his limit, " + std::to_string(before) + " > " + std::to_string(now)); }
                        if (!worked && !(n == 0 && !v.Next().empty())) break;
                        Check(++n < 40, who + ": he never ends");
                        promised = v.Message().find("Another session is needed") != std::string::npos, finished = !promised && v.Message().find("less than 1 HP") == std::string::npos;
                        Check(!v.Next().empty() && ((v.Next().find("One more session") != std::string::npos) == promised || v.Next().find("The clutch slips") != std::string::npos), who + ": the note and the line differ: " + v.Message() + " / " + v.Next());
                        Check(wide(v.Next()) <= 514 && wide(v.Message()) <= 850, who + ": too long, " + std::to_string(wide(v.Next())) + " " + std::to_string(wide(v.Message())) + ": " + v.Message());
                        widest = std::max(widest, wide(v.Message()));
                        const bool part = v.Message().find("holds it back") != std::string::npos || v.Message().find("hold it back") != std::string::npos;
                        promised ? again++ : part ? held++ : done++;
                        said = v.Message(), share = now;
                        if (!worked) break;
                    }
                    if (n && share < 75) std::printf("  LOW %s %.0f %%: %s\n", who.c_str(), share, said.c_str());
                    if (!k && n) std::printf("%-18s %d sessions, %.0f %%: %s\n", who.c_str(), n, share, said.c_str());
                }
            }
        std::printf("second and later sessions %d, less at the top %d, worst %.1f %%\n", jobs, drops, worst);
        std::printf("again %d, done %d, a part %d, hired for nothing much %d, widest %d\n", again, done, held, needless, widest);
        Check(again > 50 / parts && done > 50 / parts, "too few of either");
        std::cout << "tuner next checks passed\n";
        return 0;
    } catch (const std::exception& e) { std::cerr << "FAIL " << e.what() << "\n"; return 1; }
}
