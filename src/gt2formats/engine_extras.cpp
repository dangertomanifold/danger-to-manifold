#include "gt2formats/engine_extras.h"

#include <cmath>
#include <initializer_list>

#include "gt2formats/backyard_mods.h"

namespace gt2::extras {
Drive DriveOf(std::string_view name) {
    const auto any = [&](std::initializer_list<const char*> words) {
        for (const char* w : words) if (name.find(w) != std::string_view::npos) return true;
        return false;
    };
    if (any({"RX-7", "RX-8", "RX7", "110S", "Cosmo", "787B"})) return Drive::kNone;
    // Nissan: the RB and the VG have belts, the SR, the KA and the VQ chains; the first S13 had the CA with a belt.
    if (any({"SILVIA", "Silvia", "240SX", "180SX", "270R", "ileighty", "SILEIGHTY"})) return any({"'88", "1800cc", "CSP311", "240RS", "GT '99", "JGTC"}) ? Drive::kAny : Drive::kChain;
    if (any({"350Z", "G35", "Z33", "GTi-R", "VZ-R"})) return Drive::kChain;
    if (any({"KPGC", "S54", "S50", "300GT", "350GT", "RS-X", "Turbo RS", "BLRA"})) return Drive::kAny;
    if (any({"300ZX", "Skyline GT", "SKYLINE GT", "25GT", "Stagea", "STAGEA", "400R", "Supra", "SUPRA", "MR2", "Celica GT-Four", "CELICA GT-FOUR", "TRUENO", "Trueno", "LEVIN", "Levin"})) return Drive::kBelt;
    if (any({"Lancer Evo", "Galant VR", "Legnum VR", "3000GT", "Impreza", "IMPREZA", "Legacy", "LEGACY", "Forester", "Miata", "MX-5"})) return Drive::kBelt;
    // Honda: belts until the K and the S2000's F.
    if (any({"S2000", "RSX", "DC5", "(EP)", "Euro-R '02"})) return Drive::kChain;
    if (any({"NSX", "INTEGRA", "Integra", "PRELUDE", "Prelude", "CR-X", "CRX", "del Sol", "(EK)", "(EG)", "Civic EG", "Civic Type", "Civic Si"})) return Drive::kBelt;
    if (any({"Alfa 1", "Alfa Romeo 1", "GTV", "Delta HF", "DELTA HF", "Fiat Punto", "Clio 16V", "Saxo", "Peugeot 106", "Peugeot 306", "Peugeot 206", "TDI"})) return Drive::kBelt;
    if (any({"Mercedes", "M Coupe", "BMW M", "BMW 33", "Corvette", "CORVETTE", "Camaro", "VIPER", "Viper", "MINI COOPER", "MINI ONE", "RUF"})) return Drive::kChain;
    return Drive::kAny;
}

bool Sells(uint32_t carId, std::string_view carName, const dyno::Parts& p, int part) {
    switch (part) {
    case kFilter: return true;
    case kThrottle: return !p.diesel && !p.carburettor;
    case kTiming: return DriveOf(carName) != Drive::kNone;
    case kPump: return !backyard::AirCooled(carId);
    default: return false;
    }
}

double Torque(const dyno::Parts& p, double revs) {
    const double top = std::clamp((revs - .35) / .65, 0.0, 1.0), low = std::clamp(1 - revs / .45, 0.0, 1.0);
    double gain = 1;
    if (Has(p, kFilter)) gain *= 1 + (p.cams ? .012 : .022) * top + .004; // an NA tune brings most of an intake with it
    if (Has(p, kThrottle) && !p.ownThrottles) gain *= 1 + (p.cams ? .022 : p.Turbo() ? .012 : .015) * top - .006 * low;
    return gain;
}

double WearShare(const dyno::Parts& p, double topRpm) {
    double share = 1;
    if (Has(p, kTiming)) share *= .9 - .25 * std::clamp((topRpm - 5500) / 3000, 0.0, 1.0);
    if (Has(p, kPump)) share *= p.Turbo() ? .82 : .93;
    return share;
}

double TurboWearShare(const dyno::Parts& p) { return Has(p, kPump) ? .9 : 1; }

void Apply(sim::CarParams& p, const dyno::Parts& parts) {
    if (!(parts.extras & (1 << kFilter | 1 << kThrottle))) return;
    for (int i = 0; i < std::min<int>(p.torquePointCount, 16); i++) {
        const double revs = p.revLimitRpm100 ? double(p.torqueRpm100[i]) / p.revLimitRpm100 : .5;
        p.torque[i] = uint16_t(std::clamp(std::lround(p.torque[i] * Torque(parts, revs)), 1L, 65535L));
    }
}
} // namespace gt2::extras
