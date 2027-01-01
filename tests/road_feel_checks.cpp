#include "gt2formats/road_feel.h"
#include <cstdio>
#include <cstring>
#include <functional>
#include <stdexcept>
#include <string>
#include <vector>
using namespace gt2;
using feel::Road;
static void Check(bool ok, const std::string& what) { if (!ok) throw std::runtime_error(what); }
int main() {
    try {
        chassis::Kit kit;
        kit.has = 0xFF, kit.drive = 0;
        // Everything a lap has in it: a bend under power, a bump, a stop, a straight.
        const auto lap = [](int step) {
            feel::Now n;
            const int at = step % 240;
            n.speed = 30, n.throttle = at < 160 ? 1 : 0, n.brake = at >= 180 ? .8 : 0, n.revs = .9, n.boost = true, n.load = {3, 3, 3, 3};
            if (at < 40) n.skids = {true, false, true, false}, n.slip = {0, 0, .3, .05};
            if (at > 60 && at < 80) n.load = at & 1 ? std::array<double, 4>{1, 1, 5, 5} : std::array<double, 4>{5, 5, 1, 1};
            return n;
        };
        const auto said = [&](const chassis::Wear& w, const chassis::Kit& k, bool test, const std::function<void(feel::Now&)>& also = {}) {
            Road r;
            std::vector<std::pair<int, std::string>> out;
            int board = 0;
            for (int i = 0; i < 240 * 40; i++) {
                auto n = lap(i);
                if (also) also(n);
                if (const auto s = r.Step(n, w, k, i < board, test)) {
                    Check(i >= board, "a message over another");
                    if (!out.empty() && !also) Check(i - out.back().first >= 400, "two messages close together");
                    board = i + 180, out.push_back({i, s->title});
                    Check(std::strlen(s->title) <= 52 && std::strlen(s->text) <= 60, std::string("too long: ") + s->title);
                    if (test) for (const char* part : {"Worn", "Warped", "exhaust", "intercooler", "glow plugs", "Workshop"}) Check(!std::strstr(s->title, part) && !std::strstr(s->text, part), std::string("the test drive gives the part away: ") + s->title);
                }
            }
            return out;
        };
        Check(said({}, kit, false).empty(), "a good car complains");
        chassis::Wear bad{.95, .95, .95, .95};
        bad.more.fill(.95);
        for (const bool test : {false, true}) {
            const auto all = said(bad, kit, test);
            Check(all.size() == 8, "a wreck says " + std::to_string(all.size()) + " things, not 8"); // tyres 2, pads, discs, diff, dampers, exhaust, intercooler
            for (size_t i = 0; i < all.size(); i++) for (size_t k = 0; k < i; k++) Check(all[i].second != all[k].second, "said twice: " + all[i].second);
        }
        const auto one = [&](const char* title, const std::function<void(chassis::Wear&, chassis::Kit&)>& set, const std::function<void(feel::Now&)>& also = {}) {
            chassis::Wear w;
            chassis::Kit k = kit;
            set(w, k);
            const auto out = said(w, k, false, also);
            Check(out.size() == 1 && out[0].second.find(title) == 0, std::string(title) + ": " + (out.empty() ? "nothing" : out[0].second));
        };
        one("IT PUSHES WIDE", [](auto& w, auto&) { w.front = .9; });
        one("THE TAIL", [](auto& w, auto&) { w.rear = .9; });
        one("IT SLIDES EARLY", [](auto& w, auto&) { w.old = true; });
        one("LONG STOPS", [](auto& w, auto&) { w.pads = .8; });
        one("BRAKES JUDDER", [](auto& w, auto&) { w.discs = .8; });
        one("ONE WHEEL", [](auto& w, auto&) { w.more[chassis::kDiff] = .9; });
        one("THE CAR HOPS", [](auto& w, auto&) { w.more[chassis::kDampers] = .8; });
        one("DOWN ON POWER     Leaking", [](auto& w, auto&) { w.more[chassis::kExhaust] = .8; });
        one("CHECK ENGINE     Boost", [](auto& w, auto&) { w.more[chassis::kCooler] = .8; });
        one("WEAK WHEN COLD", [](auto& w, auto& k) { w.more[chassis::kPlugs] = .9, k.diesel = true; });
        one("DOWN ON POWER     A backyard", [](auto&, auto& k) { k.odd.power = 5; });
        one("WEAK BRAKES", [](auto&, auto& k) { k.odd.brakes = 25; });
        const auto none = [](auto&, auto&) {};
        one("STOP ENGINE", none, [](auto& n) { n.lowOil = true; });
        one("ENGINE HOT     The coolant", none, [](auto& n) { n.hotCoolant = true; });
        one("EXHAUST TOO HOT", none, [](auto& n) { n.hotManifold = true; });
        one("KNOCK", none, [](auto& n) { n.longKnock = true; });
        one("ENGINE HOT     Too long", none, [](auto& n) { n.longPush = true; });
        chassis::Kit without = kit; // a part the car does not have
        without.has = 0;
        chassis::Wear parts;
        parts.more.fill(1);
        Check(said(parts, without, false).empty(), "a part the car does not have complains");
        std::puts("road feel checks passed");
    } catch (const std::exception& e) { std::printf("FAILED: %s\n", e.what()); return 1; }
}
