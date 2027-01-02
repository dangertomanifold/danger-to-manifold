#include "game/career/car_history.h"

#include <algorithm>
#include <array>
#include <cmath>
#include <iterator>
#include <cstdlib>
#include <fstream>
#include <map>
#include <mutex>
#include <sstream>
#include <stdexcept>

#include "game/career/career_state.h"
#include "gt2formats/car_info.h"

#include "gt2formats/fuel_parts.h"

namespace gt2::career::history {
namespace {
struct Book { uint32_t carId = 0; std::vector<Entry> entries; };
std::mutex storeMutex;
std::filesystem::path storePath;
std::map<uint16_t, Book> books;

std::string Join(const std::vector<int>& v) {
    std::string s;
    for (int n : v) s += (s.empty() ? "" : ",") + std::to_string(n);
    return s.empty() ? "-" : s;
}
std::vector<int> Split(const std::string& s) {
    std::vector<int> v;
    if (s == "-") return v;
    std::istringstream in(s);
    for (std::string part; std::getline(in, part, ',');) v.push_back(std::atoi(part.c_str()));
    return v;
}
// number, car, kind, day, power, hot, percent, position, laps, value, parts, torque, text
std::string Line(uint16_t number, uint32_t carId, const Entry& e) {
    std::ostringstream out;
    out << number << '\t' << UnpackCarId(carId) << '\t' << char(e.kind) << '\t' << e.day << '\t' << e.power << '\t' << e.hotPower << '\t' << e.percent << '\t'
        << e.position << '\t' << e.laps << '\t' << e.value << '\t' << Join(e.parts) << '\t' << Join(e.torque10) << '\t';
    for (char c : e.text) out << (uint8_t(c) < 0x20 ? ' ' : c);
    out << "\t."; // a line cut short by a crash has no end
    return out.str();
}
void Read(const std::string& line) {
    std::vector<std::string> f;
    std::istringstream in(line);
    for (std::string s; std::getline(in, s, '\t');) f.push_back(s);
    if (f.size() == 14 && f.back() == ".\r") f.back() = ".";
    if (f.size() != 14 || f.back() != "." || f[1].size() != 5 || f[2].size() != 1) return;
    const int number = std::atoi(f[0].c_str());
    if (number < 1 || number > 0xFFFF) return;
    const uint32_t carId = PackCarId(f[1]);
    Book& book = books[uint16_t(number)];
    if (book.entries.empty()) book.carId = carId;
    if (book.carId != carId) return;
    Entry e;
    e.kind = f[2][0], e.day = uint32_t(std::strtoul(f[3].c_str(), nullptr, 10));
    e.power = std::atof(f[4].c_str()), e.hotPower = std::atof(f[5].c_str()), e.percent = std::atof(f[6].c_str());
    e.position = std::atoi(f[7].c_str()), e.laps = std::atoi(f[8].c_str()), e.value = std::atoi(f[9].c_str());
    e.parts = Split(f[10]), e.torque10 = Split(f[11]), e.text = f[12];
    book.entries.push_back(std::move(e));
}
const Book* Find(const GarageCar& car) {
    const auto found = books.find(car.config.word7E);
    return car.config.word7E && found != books.end() && found->second.carId == car.carId ? &found->second : nullptr;
}
} // namespace

void SetStore(const std::filesystem::path& path) {
    const std::lock_guard lock(storeMutex);
    storePath = path;
    books.clear();
    std::ifstream in(path);
    for (std::string line; std::getline(in, line);) Read(line);
}

std::vector<Entry> Of(const GarageCar& car) {
    const std::lock_guard lock(storeMutex);
    const Book* book = Find(car);
    std::vector<Entry> all;
    if (book) std::ranges::copy_if(book->entries, std::back_inserter(all), [](const Entry& e) { return e.kind != Entry::kChassis && e.kind != Entry::kLoose; });
    return all;
}

namespace {
// What the others are recognised by: another part on the car is another state.
std::array<int, chassis::kMore> RowsOf(const CarConfig& c) {
    return {c.gearbox, c.lsd, c.propellerShaft, c.suspension, c.muffler, c.intercooler, fuel::Fitted(c, fuel::kFuel), fuel::Fitted(c, fuel::kIgnition)};
}
} // namespace
// parts: the row of the front tyres, of the brakes, then front, rear, pads and discs in 1/1000, 1 = old rubber; from v218 on the rows of the others and their wear.
chassis::Wear ChassisOf(const GarageCar& car) {
    const std::lock_guard lock(storeMutex);
    chassis::Wear w;
    bool tyres = false, brakes = false;
    const auto rows = RowsOf(car.config);
    uint32_t missing = (1u << chassis::kMore) - 1;
    if (const Book* book = Find(car))
        for (auto e = book->entries.rbegin(); e != book->entries.rend() && !(tyres && brakes && !missing); ++e) {
            if (e->kind != Entry::kChassis || e->parts.size() < 7) continue;
            const auto share = [&](size_t i) { return std::clamp(e->parts[i] / 1000.0, 0.0, 1.0); };
            if (!tyres && e->parts[0] == car.config.tyresFront) tyres = true, w.front = share(2), w.rear = share(3), w.old = e->parts[6] == 1;
            if (!brakes && e->parts[1] == car.config.brakes) brakes = true, w.pads = share(4), w.discs = share(5);
            for (size_t i = 0; i < chassis::kMore && e->parts.size() >= 7 + 2 * chassis::kMore; i++)
                if ((missing >> i & 1) && e->parts[7 + i] == rows[i]) missing &= ~(1u << i), w.more[i] = share(7 + chassis::kMore + i);
        }
    return w;
}

void KeepChassis(GarageCar& car, const chassis::Wear& w, uint32_t day) {
    const auto k = [](double v) { return int(std::lround(std::clamp(v, 0.0, 1.0) * 1000)); };
    const auto was = ChassisOf(car);
    if (std::ranges::equal(was.more, w.more, {}, k, k) && k(was.front) == k(w.front) && k(was.rear) == k(w.rear) && k(was.pads) == k(w.pads) && k(was.discs) == k(w.discs) && was.old == w.old) return;
    Entry e;
    e.kind = Entry::kChassis, e.day = day, e.parts = {car.config.tyresFront, car.config.brakes, k(w.front), k(w.rear), k(w.pads), k(w.discs), w.old};
    for (int row : RowsOf(car.config)) e.parts.push_back(row);
    for (double v : w.more) e.parts.push_back(k(v));
    Add(car, e);
}

// parts: the mod, the trouble and whether it is known, for each; laps: the event + 1 (0 = none), position its mod, value a running number.
std::vector<Loose> LooseOn(const GarageCar& car) {
    const std::lock_guard lock(storeMutex);
    std::vector<Loose> all;
    if (const Book* book = Find(car))
        for (auto e = book->entries.rbegin(); e != book->entries.rend(); ++e) {
            if (e->kind != Entry::kLoose) continue;
            for (size_t i = 0; i + 2 < e->parts.size(); i += 3) all.push_back({e->parts[i], e->parts[i + 1], e->parts[i + 2] != 0});
            break;
        }
    return all;
}

void KeepLoose(GarageCar& car, const std::vector<Loose>& loose, uint32_t day, int event, int mod) {
    if (event < 0 && LooseOn(car) == loose) return;
    Entry e;
    e.kind = Entry::kLoose, e.day = day, e.laps = event + 1, e.position = mod;
    for (const Loose& l : loose) e.parts.insert(e.parts.end(), {l.mod, l.trouble, l.known});
    {
        const std::lock_guard lock(storeMutex);
        for (const auto& [number, book] : books)
            for (const Entry& o : book.entries) if (o.kind == Entry::kLoose) e.value = std::max(e.value, o.value);
        e.value++;
    }
    Add(car, e);
}

int LastEvent() {
    const std::lock_guard lock(storeMutex);
    int at = 0, event = -1;
    for (const auto& [number, book] : books)
        for (const Entry& e : book.entries) if (e.kind == Entry::kLoose && e.laps && e.value > at) at = e.value, event = e.laps - 1;
    return event;
}

bool HadEvent(const GarageCar& car, int mod, uint32_t day) {
    const std::lock_guard lock(storeMutex);
    const Book* book = Find(car);
    return book && std::ranges::any_of(book->entries, [&](const Entry& e) { return e.kind == Entry::kLoose && e.laps && e.position == mod && e.day == day; });
}

void FindAgain(GarageCar& car, const std::vector<uint16_t>& others) {
    const std::lock_guard lock(storeMutex);
    int found = 0;
    car.config.word7E = 0;
    for (const auto& [number, book] : books)
        if (book.carId == car.carId && std::ranges::find(others, number) == others.end()) found++, car.config.word7E = number;
    if (found != 1) car.config.word7E = 0;
}

double Km(const GarageCar& car) {
    const std::lock_guard lock(storeMutex);
    double km = 0;
    if (const Book* book = Find(car))
        for (const Entry& e : book->entries) km += e.kind == Entry::kRace ? e.value / 10.0 : e.kind == Entry::kArrived ? e.laps * 100.0 : 0;
    return km;
}

bool TurnedBack(const GarageCar& car) {
    const std::lock_guard lock(storeMutex);
    const Book* book = Find(car);
    return book && std::ranges::any_of(book->entries, [](const Entry& e) { return e.kind == Entry::kArrived && e.position == 1; });
}

void Add(GarageCar& car, const Entry& entry) {
    const std::lock_guard lock(storeMutex);
    if (!Find(car)) {
        const int next = books.empty() ? 1 : books.rbegin()->first + 1;
        if (next > 0xFFFF) return; // full: the car goes without
        car.config.word7E = uint16_t(next);
        books[uint16_t(next)] = Book{car.carId, {}};
    }
    if (!storePath.empty()) {
        std::error_code ignored;
        std::filesystem::create_directories(storePath.parent_path(), ignored);
        std::ofstream out(storePath, std::ios::app);
        out << Line(car.config.word7E, car.carId, entry) << '\n';
        if (!out.flush()) throw std::runtime_error("cannot write " + storePath.string());
    }
    books[car.config.word7E].entries.push_back(entry);
}

std::optional<Entry> BestQuarter(const GarageCar& car) {
    std::optional<Entry> best;
    for (const Entry& e : Of(car))
        if (e.kind == Entry::kQuarter && e.value > 0 && (!best || e.value < best->value)) best = e;
    return best;
}

std::vector<Quarter> Quarters() {
    const std::lock_guard lock(storeMutex);
    std::vector<Quarter> all, board;
    for (const auto& [number, book] : books)
        for (const Entry& e : book.entries)
            if (e.kind == Entry::kQuarter && e.value > 0 && !ForgottenCar(book.carId)) all.push_back({number, book.carId, e});
    std::stable_sort(all.begin(), all.end(), [](const Quarter& a, const Quarter& b) { return a.entry.value != b.entry.value ? a.entry.value < b.entry.value : a.entry.day < b.entry.day; });
    for (Quarter& run : all) {
        const Entry& e = run.entry;
        if (std::none_of(board.begin(), board.end(), [&](const Quarter& q) {
                return q.number == run.number && q.entry.power == e.power && q.entry.text == e.text && (q.entry.value == e.value || !e.text.empty());
            }))
            board.push_back(std::move(run));
    }
    return board;
}

std::vector<Quarter> Drifts(const std::string& course) {
    const std::lock_guard lock(storeMutex);
    std::vector<Quarter> all;
    for (const auto& [number, book] : books)
        for (const Entry& e : book.entries)
            if (e.kind == Entry::kDrift && e.value > 0 && e.text == course && !ForgottenCar(book.carId)) all.push_back({number, book.carId, e});
    std::stable_sort(all.begin(), all.end(), [](const Quarter& a, const Quarter& b) { return a.entry.value != b.entry.value ? a.entry.value > b.entry.value : a.entry.day < b.entry.day; });
    return all;
}

bool Known(const std::string& arrival) {
    const std::lock_guard lock(storeMutex);
    for (const auto& [number, book] : books)
        for (const Entry& e : book.entries)
            if (e.kind == Entry::kArrived && e.text == arrival) return true;
    return false;
}

} // namespace gt2::career::history
