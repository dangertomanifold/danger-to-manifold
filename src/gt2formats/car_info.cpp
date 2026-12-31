#include "gt2formats/car_info.h"
#include "gt2formats/withdrawn_cars.h"
#include <unordered_map>
#include <unordered_set>

#include <algorithm>
#include <initializer_list>
#include <map>
#include <array>
#include <atomic>
#include <cstring>
#include <stdexcept>

namespace gt2 {
namespace {

constexpr size_t kTableOffset = 8;
constexpr size_t kRecordSize = 8;

} // namespace

uint32_t PackCarId(const std::string& id) {
    if (id.size() != 5) throw std::runtime_error("car id must have 5 characters: " + id);
    uint32_t packed = 0;
    for (char c : id) {
        uint32_t v;
        if (c == '-') v = 0;
        else if (c >= '0' && c <= '9') v = uint32_t(c - '0') + 1;
        else if (c >= 'a' && c <= 'z') v = uint32_t(c - 'a') + 11;
        else throw std::runtime_error("car id has an unsupported character: " + id);
        packed = (packed << 6) | v;
    }
    return packed;
}

bool ForgottenCar(uint32_t carId) { // the four FSO Polonez, the Citroen C15 and its body kit, both Fiat 126p, the M140i, the M135i, the Punto Evo, both Leons, the E36 328i and M3, the M3 E30, the street AE86:
                                    // their 3D models had no licence. Their rows stay in the tables; a car with a new model is taken off this list.
    static const std::unordered_set<uint32_t> cars = [] {
        std::unordered_set<uint32_t> out;
        for (const char* id : {"zfs1n", "zfs2n", "zfs8n", "zfs9n", "zct5n", "zct5r", "zft6n", "zft2n", "zbh5n", "zbj5n", "zfp1n",
                               "zse1n", "zse2n", "zbe8n", "zbe8r", "zbf8n", "zbf8r", "zbm3n", "zmt3n", "zto6n"}) out.insert(PackCarId(id));
        return out;
    }();
    return cars.contains(carId);
}

namespace {
std::atomic<bool> gt4Present{false};
}
void SetGt4CarsPresent(bool present) { gt4Present = present; }

uint32_t Gt4CarFor(uint32_t carId) {
    static const auto map = [] {
        std::unordered_map<uint32_t, uint32_t> out;
        for (const auto& [disc, gt4] : withdrawn::kSameCar) out[PackCarId(disc)] = PackCarId(gt4);
        return out;
    }();
    const auto at = map.find(carId);
    return !gt4Present || at == map.end() ? carId : at->second;
}

uint32_t DiscCarFor(uint32_t gt4Car) {
    static const auto map = [] {
        std::unordered_map<uint32_t, uint32_t> out;
        for (const auto& [disc, gt4] : withdrawn::kSameCar) out.emplace(PackCarId(gt4), PackCarId(disc));
        return out;
    }();
    const auto at = map.find(gt4Car);
    return at == map.end() ? gt4Car : at->second;
}

bool WithdrawnCar(uint32_t carId) { // the lists: withdrawn_cars.h
    static const std::unordered_set<uint32_t> cars = [] {
        std::unordered_set<uint32_t> out;
        const std::string list = withdrawn::kCars;
        for (size_t at = 0; at + 5 <= list.size(); at += 6) out.insert(PackCarId(list.substr(at, 5)));
        return out;
    }();
    return cars.contains(carId) || ForgottenCar(carId) || Gt4CarFor(carId) != carId;
}

uint32_t StandInFor(uint32_t carId, StandIn where) {
    static const auto maps = [] {
        std::array<std::unordered_map<uint32_t, uint32_t>, 3> out;
        const auto fill = [&](StandIn to, const auto& pairs) { for (const auto& [gone, now] : pairs) out[size_t(to)][PackCarId(gone)] = PackCarId(now); };
        fill(StandIn::kRival, withdrawn::kRivals), fill(StandIn::kPrize, withdrawn::kPrizes), fill(StandIn::kLicence, withdrawn::kLicences);
        return out;
    }();
    const auto at = maps[size_t(where)].find(carId);
    return Gt4CarFor(at == maps[size_t(where)].end() ? carId : at->second);
}

const char* UnlockedCar(uint32_t carId) { // by the first four letters: a road car and its racing modification
    static const std::map<uint32_t, const char*> cars = [] {
        std::map<uint32_t, const char*> m;
        for (const auto& [code, name] : std::initializer_list<std::pair<const char*, const char*>>{
                 {"bvas", ""}, {"bvcd", ""}, {"bvco", ""}, {"bvii", ""}, {"bvti", ""}, {"bvve", ""}, // Vauxhall
                 {"fp26", ""}, {"fp2w", ""}, {"fp4t", ""}, {"gmd2", "Mercedes-Benz CLK Race Car"}, {"gvp6", "Volkswagen Polo 1.4 16V"},
                 {"h2ig", ""}, {"h2ir", "Honda Integra Type R '98"}, {"hinr", "Honda Integra Type R '95"}, {"hins", ""},
                 {"hnsb", "Honda NSX '97"}, {"hnsn", "Honda NSX Type S Zero"}, {"hnsr", "Honda NSX Type R '92"}, {"hnss", "Honda NSX Type S"}, {"hnsx", "Honda NSX '90"},
                 {"nzx3", "Nissan Fairlady Z Ver.S '94"}, {"nzxs", "Nissan Fairlady Z Turbo '94"}, {"nzxv", "Nissan Fairlady Z 2by2 '94"},
                 {"t22g", ""}, {"t2g8", ""}, {"t2g9", ""}, {"us35", ""}, {"us50", ""}})
            for (const char* end : {"n", "r"}) m[PackCarId(std::string(code) + end)] = name;
        return m;
    }();
    const auto found = cars.find(carId);
    return found == cars.end() ? nullptr : found->second;
}

std::string UnpackCarId(uint32_t packed) {
    std::string id(5, '?');
    for (int i = 4; i >= 0; i--, packed >>= 6) {
        uint32_t v = packed & 0x3F;
        id[size_t(i)] = v == 0 ? '-' : v <= 10 ? char('0' + v - 1) : v <= 36 ? char('a' + v - 11) : '?';
    }
    return id;
}

CarInfo::CarInfo(std::vector<uint8_t> data) : data_(std::move(data)) {
    if (data_.size() < kTableOffset || std::memcmp(data_.data(), "CAR\0", 4) != 0)
        throw std::runtime_error("carinfo: bad magic");
    count_ = size_t(data_[4] | (data_[5] << 8));
    if (kTableOffset + count_ * kRecordSize > data_.size()) throw std::runtime_error("carinfo: table out of bounds");
}

uint32_t CarInfo::PackedIdAt(size_t index) const {
    const uint8_t* r = &data_.at(kTableOffset + index * kRecordSize);
    return uint32_t(r[0] | (r[1] << 8) | (r[2] << 16) | (uint32_t(r[3]) << 24));
}

std::optional<CarInfoEntry> CarInfo::Lookup(const std::string& carId, std::span<const uint8_t> cdpPaintIds) const {
    const uint32_t key = PackCarId(carId);
    for (size_t i = 0; i < count_; i++) {
        if (PackedIdAt(i) != key) continue;
        const uint8_t* r = &data_[kTableOffset + i * kRecordSize];
        // Directory offsets occupy 18 bits; expanded catalogues cross 64 KiB.
        size_t pos = size_t(r[4] | (r[5] << 8) | ((r[6] & 3) << 16));
        const size_t n = cdpPaintIds.size();

        CarInfoEntry e;
        e.flags = uint16_t(r[6] | (r[7] << 8));
        if (pos + 3 * n + 2 > data_.size()) throw std::runtime_error("carinfo: entry out of bounds for " + carId);
        for (size_t p = 0; p < n; p++, pos += 2) e.chipColors.push_back(uint16_t(data_[pos] | (data_[pos + 1] << 8)));
        e.paintIds.assign(data_.begin() + pos, data_.begin() + pos + n);
        pos += n;
        if (!std::equal(e.paintIds.begin(), e.paintIds.end(), cdpPaintIds.begin()))
            throw std::runtime_error("carinfo: paint ids disagree with the .cdp for " + carId);
        e.code = data_[pos++];
        if (pos & 1) pos++;
        while (pos < data_.size() && data_[pos] != 0) e.name.push_back(char(data_[pos++]));
        return e;
    }
    return std::nullopt;
}

} // namespace gt2
