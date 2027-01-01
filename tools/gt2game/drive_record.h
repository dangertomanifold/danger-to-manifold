#pragma once
// Ours: what a race's replay needs beside the pad (DriveLog), as bytes for a saved replay (ReplayFile::drive): what was turned at the
// wheel, what broke and wore out, the pit stops, the B-Spec driver. Records that grow later keep their size in front, so an older
// file fills what it knows.
#include <cstring>
#include <type_traits>

#include "race_view.h"

namespace gt2game {

inline bool NeedsDriveRecord(const DriveLog& d) {
    return !(d.switches.empty() && d.pits.empty() && d.trims.empty() && d.calls.empty() && d.faults.empty() && d.dry < 0);
}

namespace drive_record {
constexpr uint8_t kVersion = 1;
struct Out {
    std::vector<uint8_t> bytes;
    void U(uint32_t v) { for (; v >= 0x80; v >>= 7) bytes.push_back(uint8_t(v | 0x80)); bytes.push_back(uint8_t(v)); }
    void I(int32_t v) { U(uint32_t(v) << 1 ^ uint32_t(v >> 31)); }
    template <class T> void Raw(const T& v) {
        static_assert(std::is_trivially_copyable_v<T>);
        const auto* p = reinterpret_cast<const uint8_t*>(&v);
        U(uint32_t(sizeof(T))), bytes.insert(bytes.end(), p, p + sizeof(T));
    }
};
struct In {
    std::span<const uint8_t> bytes;
    size_t at = 0;
    uint8_t Byte() { if (at >= bytes.size()) throw std::runtime_error("replay: the drive record is cut short"); return bytes[at++]; }
    uint32_t U() { uint32_t v = 0; for (int s = 0; s < 35; s += 7) { const uint8_t b = Byte(); v |= uint32_t(b & 0x7F) << s; if (!(b & 0x80)) return v; } throw std::runtime_error("replay: bad drive record"); }
    int32_t I() { const uint32_t v = U(); return int32_t(v >> 1 ^ (0u - (v & 1))); }
    uint32_t Count() { const uint32_t n = U(); if (n > bytes.size()) throw std::runtime_error("replay: bad drive record"); return n; } // each takes a byte at least
    template <class T> T Raw() {
        T v{};
        const uint32_t size = Count();
        if (at + size > bytes.size()) throw std::runtime_error("replay: the drive record is cut short");
        std::memcpy(static_cast<void*>(&v), bytes.data() + at, std::min<size_t>(size, sizeof(T)));
        at += size;
        return v;
    }
};
inline void Put(Out& o, const gt2::sim::RaceSim::PitWork& w) {
    o.I(w.frames), o.I(w.clutch), o.I(w.spoolRpm), o.I(w.boost), o.U(w.limpEnds), o.I(w.limpRevs);
    for (int32_t t : w.torque) o.I(t);
}
inline gt2::sim::RaceSim::PitWork Work(In& i) {
    gt2::sim::RaceSim::PitWork w;
    w.frames = i.I(), w.clutch = i.I(), w.spoolRpm = i.I(), w.boost = i.I(), w.limpEnds = i.U() != 0, w.limpRevs = i.I();
    for (int32_t& t : w.torque) t = i.I();
    return w;
}
} // namespace drive_record

inline std::vector<uint8_t> PackDriveRecord(const DriveLog& d) { // empty = the pad says it all
    if (!NeedsDriveRecord(d)) return {};
    drive_record::Out o;
    o.U(drive_record::kVersion);
    o.I(d.dry);
    gt2::sim::AiPersona persona = d.persona;
    persona.craft = nullptr;
    o.Raw(persona);
    o.U(uint32_t(d.switches.size()));
    for (const auto& s : d.switches) o.I(s.step), o.U(s.driven), o.U(s.looseRear);
    o.U(uint32_t(d.pits.size()));
    for (const auto& p : d.pits) o.I(p.step), drive_record::Put(o, p.work);
    o.U(uint32_t(d.trims.size()));
    for (const auto& t : d.trims) o.I(t.step), o.Raw(t.trim);
    o.U(uint32_t(d.calls.size()));
    for (int step : d.calls) o.I(step);
    o.U(uint32_t(d.faults.size()));
    for (const auto& f : d.faults) {
        o.I(f.step), o.U(uint32_t(f.car)), o.I(f.misfire), o.I(f.surge), o.U((f.pits ? 1 : 0) | (f.work ? 2 : 0) | (f.chassis ? 4 : 0) | (f.grind ? 8 : 0) | (f.stops ? 16 : 0));
        if (f.work) drive_record::Put(o, *f.work);
        if (f.chassis) o.Raw(*f.chassis);
    }
    return o.bytes;
}

inline DriveLog UnpackDriveRecord(std::span<const uint8_t> bytes) { // throws on a damaged one
    DriveLog d;
    if (bytes.empty()) return d;
    drive_record::In i{bytes};
    if (i.U() != drive_record::kVersion) throw std::runtime_error("replay: its drive record is of a newer game");
    d.dry = i.I();
    d.persona = i.Raw<gt2::sim::AiPersona>(), d.persona.craft = nullptr;
    for (uint32_t n = i.Count(); n--;) { DriveSwitch s{}; s.step = i.I(), s.driven = i.U() != 0, s.looseRear = uint8_t(i.U()); d.switches.push_back(s); }
    for (uint32_t n = i.Count(); n--;) { PitOrder p{}; p.step = i.I(), p.work = drive_record::Work(i); d.pits.push_back(p); }
    for (uint32_t n = i.Count(); n--;) { DriveLog::Trim t{}; t.step = i.I(), t.trim = i.Raw<gt2::dyno::Trim>(); d.trims.push_back(t); }
    for (uint32_t n = i.Count(); n--;) d.calls.push_back(i.I());
    for (uint32_t n = i.Count(); n--;) {
        DriveLog::Fault f{};
        f.step = i.I(), f.car = i.U(), f.misfire = i.I(), f.surge = i.I();
        if (f.car >= gt2::sim::kMaxCars) throw std::runtime_error("replay: bad drive record");
        const uint32_t has = i.U();
        f.pits = has & 1, f.grind = has & 8, f.stops = has & 16;
        if (has & 2) f.work = drive_record::Work(i);
        if (has & 4) f.chassis = i.Raw<gt2::sim::RaceSim::Chassis>();
        d.faults.push_back(std::move(f));
    }
    return d;
}

} // namespace gt2game
