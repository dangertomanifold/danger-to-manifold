// The drift contest's points, its leader board and its pages: [out folder].
#include <cmath>
#include <cstdio>
#include <cstring>
#include <filesystem>

#include "drift_contest.h"
#include "game/career/car_history.h"
#include "game/career/career_state.h"
#include "gt2export/png_writer.h"
#include "gt2formats/car_info.h"

using namespace gt2;
using namespace gt2game;
using drift::Judge;
namespace {
int failed = 0;
void Check(bool ok, const std::string& what) {
    std::printf("%s  %s\n", ok ? "ok  " : "FAIL", what.c_str());
    failed += !ok;
}
void Go(Judge& j, double seconds, Judge::Sample s) { for (int i = 0; i < int(std::lround(seconds * 30)); i++) j.Step(s, 1 / 30.0); }
int Slide(double seconds, double angle, double kmh) {
    Judge j;
    Go(j, seconds, {angle, kmh}), Go(j, 2, {0, kmh});
    return j.Total().points;
}
bool Near(int a, int b) { return std::abs(a - b) <= b / 20 + 3; }
} // namespace

int main(int argc, char** argv) try {
    Check(Near(Slide(1, 30, 80), 100), "a second at 30 degrees and 80 km/h is worth 100 points");
    Check(Slide(1, -30, 80) == Slide(1, 30, 80), "left and right count the same");
    Check(Slide(1.5, 45, 80) > Slide(1.5, 20, 80) && Slide(1.5, 30, 120) > Slide(1.5, 30, 60), "a wider or faster slide earns more");
    Check(Slide(1, 80, 80) == Slide(1, 55, 80), "beyond 55 degrees it earns no more");
    Check(Slide(5, 8, 100) == 0 && Slide(5, 30, 25) == 0, "ordinary cornering and turning on the spot earn nothing");
    Check(Near(Slide(3, 30, 80), 600) && Near(Slide(6, 30, 80), 1800) && Near(Slide(15, 30, 80), 7500), "a longer slide is multiplied: x2 after 2 s, x3 after 5 s, x5 after 14 s");
    {
        Judge one, two;
        Go(one, 4, {30, 80}), Go(one, .6, {0, 80}), Go(one, 4, {-30, 80}), Go(one, 2, {0, 80});
        Go(two, 4, {30, 80}), Go(two, 1.4, {0, 80}), Go(two, 4, {-30, 80}), Go(two, 2, {0, 80});
        Check(one.Total().slides == 1 && two.Total().slides == 2 && one.Total().points > two.Total().points, "a quick change of direction keeps the slide going");
    }
    const auto lost = [&](Judge::Sample end, Judge::News why, const char* what) {
        Judge j;
        Go(j, 3, {30, 80}), Go(j, 2, {0, 80});
        const int safe = j.Total().points;
        Go(j, 3, {30, 80}), j.Step(end, 1 / 30.0);
        Check(safe > 0 && j.Last() == why && j.LastPoints() > 0 && !j.Sliding() && j.Total().points == safe && j.Total().lost == 1, what);
    };
    lost({130, 60}, Judge::News::kSpin, "a spin takes the running slide away, not the banked ones");
    lost({30, 80, true}, Judge::News::kWall, "so does a wall");
    lost({30, 80, false, true}, Judge::News::kOff, "and the grass");
    {
        Judge j;
        Go(j, 87, {0, 80}), Go(j, 10, {30, 80});
        Check(j.Done() && j.Left() <= 0 && Near(j.Total().points, 600), "the time ends the run, a slide over the end counts up to it");
        const int points = j.Total().points;
        Go(j, 5, {30, 80});
        Check(j.Total().points == points, "nothing is added afterwards");
    }

    const auto store = std::filesystem::temp_directory_path() / "drift-contest-checks.txt";
    std::filesystem::remove(store);
    career::history::SetStore(store);
    career::GarageCar bmw{}, viper{};
    bmw.carId = PackCarId("zbc3n"), viper.carId = PackCarId("dvpgn");
    const auto add = [](career::GarageCar& car, int points, uint32_t day, const char* course) {
        career::history::Entry e;
        e.kind = career::history::Entry::kDrift, e.value = points, e.day = day, e.position = points / 2, e.laps = 41, e.power = 231, e.percent = 7.4, e.text = course;
        career::history::Add(car, e);
    };
    add(bmw, 9000, 3, "Tor Poznan"), add(viper, 12000, 4, "Tor Poznan"), add(bmw, 15000, 5, "Tsukuba"), add(bmw, 12500, 6, "Tor Poznan");
    career::history::SetStore(store);
    const auto all = career::history::Drifts("Tor Poznan");
    Check(all.size() == 3 && all[0].entry.value == 12500 && all[1].entry.value == 12000 && all[1].carId == viper.carId && all[2].entry.value == 9000 && all[0].entry.percent == 7.4,
          "the leader board of a course is read back in order");
    Check(career::history::Quarters().empty() && !career::history::BestQuarter(bmw), "the quarter mile's stays its own");
    std::filesystem::remove(store);

    if (argc > 1) {
        const auto save = [&](const std::vector<uint32_t>& px, int w, int h, const char* name) {
            std::vector<uint8_t> bytes(px.size() * 4);
            std::memcpy(bytes.data(), px.data(), bytes.size());
            WritePngRgba((std::filesystem::path(argv[1]) / name).string(), w, h, bytes);
        };
        drift::Card card;
        card.car = "BMW 330Ci", card.course = "Tor Poznan", card.result = {12500, 4200, 47, 11.3, 38, 9, 3}, card.power = 231, card.before = 9000, card.place = 0;
        for (const auto& d : all) card.board.push_back({d.carId == viper.carId ? "Dodge Viper GTS" : "BMW 330Ci", d.entry.value, d.entry.position, double(d.entry.laps), d.entry.day, 231});
        for (int i = 0; i < 20; i++) card.board.push_back({"Toyota Sprinter Trueno GT Apex Tsuchiya", 8000 - i * 310, 2100 - i * 40, 35, 9, 217});
        save(drift::DrawCard(card), 1280, 720, "drift-card.png"), save(drift::DrawBoard(card, 0), 1280, 720, "drift-board.png");
        card.result = {}, card.before = 0, card.board.clear(), card.place = -1;
        save(drift::DrawCard(card), 1280, 720, "drift-card-empty.png");
        drift::Contest contest(9000);
        save(contest.Board(), 640, 64, "drift-banner-start.png");
        Go(contest.judge, 5.5, {34, 90});
        save(contest.Board(), 640, 64, "drift-banner-slide.png");
        Go(contest.judge, 1.2, {0, 90});
        save(contest.Board(), 640, 64, "drift-banner-banked.png");
        Go(contest.judge, 3, {34, 90}), Go(contest.judge, .1, {34, 90, true});
        save(contest.Board(), 640, 64, "drift-banner-wall.png");
    }
    std::printf(failed ? "%d drift contest checks failed\n" : "all drift contest checks passed\n", failed);
    return failed != 0;
} catch (const std::exception& e) {
    std::printf("FAIL  %s\n", e.what());
    return 1;
}
