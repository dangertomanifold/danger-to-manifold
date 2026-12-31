// The car check: argv[1] = the pack's assets, argv[2] = a folder with .carinfoa, argv[3] = a folder for the pictures.
#include "../tools/gt2game/car_review.h"
#include "gt2export/png_writer.h"
#include <cstring>
#include <iostream>
#include <iterator>
#include <set>
using namespace gt2;
using namespace gt2::career;
using namespace gt2game::review;
static void Check(bool ok, const std::string& what) { if (!ok) throw std::runtime_error(what); }
static std::vector<uint8_t> Bytes(const std::string& p) { std::ifstream f(p, std::ios::binary); return {std::istreambuf_iterator<char>(f), {}}; }
static std::vector<uint8_t> Gtdt() {
    std::vector<uint8_t> file(8 + 6 * 8, 0);
    std::memcpy(file.data(), "GTDT", 4);
    const auto put = [&](size_t at, uint32_t v, size_t n) { std::memcpy(file.data() + at, &v, n); };
    put(6, 6, 2);
    for (size_t i = 0; i < 6; i++) { const size_t n = i < 3 ? 0 : 2; put(8 + i * 8, uint32_t(file.size()), 4), put(12 + i * 8, uint32_t(n), 4); file.resize(file.size() + n, 0); }
    return file;
}
int main(int argc, char** argv) {
    try {
        Check(argc > 3, "assets, carinfo folder, pictures");
        const std::string dir = argv[1], out = argv[3];
        CareerData d{CarParamTables(Bytes(dir + "/carparam/usa_gtmode_data.dat.gz")), CarInfoDirectory(Bytes(std::string(argv[2]) + "/.carinfoa")), GtModeRaceData(Gtdt())};
        d.strict = false, d.exe.base = 0x80092000u, d.exe.bytes.assign(0x1000, 0);
        MenuPages pages;
        pages.LoadShowroom(Bytes(dir + "/carparam/gt4_expansion.json"));
        store = std::filesystem::path(out) / "saves" / "car-review.txt";
        std::filesystem::remove_all(store.parent_path());
        const auto save = [&](const List& l, const std::string& n) {
            const auto px = Draw(l, d, 0);
            std::vector<uint8_t> b(px.size() * 4);
            std::memcpy(b.data(), px.data(), b.size());
            WritePngRgba(out + "/" + n, 1280, 720, b);
        };
        List l(d, pages);
        int kinds[3]{}, same = 0, close = 0, only = 0, race = 0;
        std::set<uint32_t> seen;
        for (const Entry& e : l.cars) {
            Check(seen.insert(e.id).second, "listed twice: " + e.code);
            kinds[e.kind]++;
            const auto s = StatusOf(e).first;
            same += s == "GT4 HAS THIS CAR", close += s == "GT4 HAS A CLOSE VERSION", only += s == "ONLY IN GT2", race += s == "GT2 RACE CAR";
        }
        std::printf("GT2 %d, GT4 %d, ours %d; same %d, close %d, only %d, race %d; first marks: remove %d, keep %d\n", kinds[0], kinds[1], kinds[2], same, close, only, race, l.Count(kRemove), l.Count(kKeep));
        for (std::string_view list : {std::string_view(kFirstRemove), std::string_view(kFirstKeep), std::string_view(kSame), std::string_view(kClose)})
            for (size_t i = 0; i + 5 <= list.size(); i += 6)
                if (!seen.contains(PackCarId(std::string(list.substr(i, 5))))) std::printf("not listed: %s\n", std::string(list.substr(i, 5)).c_str());
        for (const Entry& e : l.cars) if (e.mark == kRemove || e.mark == kKeep) std::printf("%c %s %s\n", char(e.mark), e.code.c_str(), e.name.c_str());
        save(l, "all.png");
        const int before = l.Count(kNone);
        Check(l.NextUnmarked() && l.Set(kImprove) && l.Count(kNone) == before - 1, "mark");
        const uint32_t id = l.Current()->id;
        Check(l.Move(40) && l.Set(kRemove) && l.Set(kRemove) && l.Current()->mark == kNone, "mark off");
        { std::ofstream(store, std::ios::app) << "R qqqqn A car of another version\n"; }
        List again(d, pages);
        Check(again.Count(kImprove) == 1 && again.Count(kRemove) == l.Count(kRemove) && again.Count(kKeep) == l.Count(kKeep), "read back");
        again.Save();
        const auto text = Bytes(store.string());
        Check(std::string(text.begin(), text.end()).find("R qqqqn A car of another version") != std::string::npos, "lost another version's mark");
        for (int i = 0; i < kFilters; i++) {
            if (again.filter == kOnlyGt2) again.Move(200), save(again, "gt2.png");
            if (again.filter == kOnlyGt4) again.Move(30), save(again, "gt4.png");
            if (again.filter == kToImprove) Check(again.shown.size() == 1 && again.Current()->id == id, "filter"), save(again, "improve.png");
            again.NextFilter();
        }
        Check(again.filter == kAll && again.shown.size() == again.cars.size(), "filters go round");
        std::puts("ok");
    } catch (const std::exception& e) { std::cerr << "FAILED: " << e.what() << '\n'; return 1; }
}
