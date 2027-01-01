#pragma once
#include <cmath>
#include <cstdint>
#include <string>

namespace gt2 {

// Power units: Auto shows PS on a GT2+ disc (the mod's metric-horsepower patch) and the US build's hp otherwise;
// hp / PS force one. Display only: stored, simulated and verified values stay in PS because that is what the
// executable's tables carry.
enum class PowerUnits : uint8_t { kAuto, kHp, kPs, kKw };
inline PowerUnits powerUnits = PowerUnits::kAuto;
inline bool gt2PlusDisc = false; // the disc's executable is GT2+ Complete (set when it is loaded, exe_profile.h)
inline bool metricPower = false;
inline bool kilowatts = false;
inline bool pounds = false; // weights in lb instead of kg: display only, as the power
inline bool footPounds = false, psi = false, fahrenheit = false; // torque, boost and temperatures: the same

inline void ApplyPowerUnits() {
    kilowatts = powerUnits == PowerUnits::kKw;
    metricPower = powerUnits == PowerUnits::kPs || (powerUnits == PowerUnits::kAuto && gt2PlusDisc);
}

// The original shows (PS * 1000) / 1014 with the "%dhp" strings.
inline double PowerShown(double ps) { return kilowatts ? ps * .73549875 : metricPower ? ps : ps * 1000 / 1014; }
inline int DisplayPower(int ps) { return kilowatts ? int(std::lround(PowerShown(ps))) : metricPower ? ps : ps * 1000 / 1014; }
inline const char* PowerWord() { return kilowatts ? "kW" : metricPower ? "PS" : "hp"; }
inline const char* PowerWordUp() { return kilowatts ? "kW" : metricPower ? "PS" : "HP"; }
// The car's history keeps the power of a quarter mile or a drift in hp, whatever the unit was then.
inline int HistoryPower(int ps) { return ps * 1000 / 1014; }
inline int FromHistoryPower(int hp) { return kilowatts || metricPower ? int(std::lround(PowerShown(hp * 1.014))) : hp; }

inline int DisplayWeight(int kg) { return pounds ? int(std::lround(kg * 2.20462262)) : kg; }
inline const char* WeightWord() { return pounds ? "lb" : "kg"; }
inline std::string WeightText(int kg) { // "1,245 kg"
    std::string s = std::to_string(DisplayWeight(kg));
    for (int i = int(s.size()) - 3; i > 0; i -= 3) s.insert(size_t(i), ",");
    return s + " " + WeightWord();
}
// Each horsepower's share of the weight.
inline double LoadShown(int kg, int ps) { return (pounds ? kg * 2.20462262 : double(kg)) / (DisplayPower(ps) > 1 ? DisplayPower(ps) : 1); }

inline double TorqueShown(double nm) { return footPounds ? nm * .73756215 : nm; }
inline int DisplayTorque(int nm) { return int(std::lround(TorqueShown(nm))); }
inline const char* TorqueWord() { return footPounds ? "lb-ft" : "Nm"; }
inline double BoostShown(double bar) { return psi ? bar * 14.5037738 : bar; }
inline const char* BoostWord() { return psi ? "psi" : "bar"; }
inline double HeatShown(double celsius) { return fahrenheit ? celsius * 1.8 + 32 : celsius; }
inline int DisplayHeat(int celsius) { return int(std::lround(HeatShown(celsius))); }
inline const char* HeatWord() { return fahrenheit ? "°F" : "°C"; }

// Preserve the disc's format and spacing while matching its power label to the selected unit.
inline std::string DisplayPowerText(std::string text) {
    if (!metricPower && !kilowatts) return text;
    for (size_t i = 0; i + 1 < text.size(); ++i)
        if ((text[i] == 'h' || text[i] == 'H') && (text[i + 1] == 'p' || text[i + 1] == 'P')) {
            text[i] = kilowatts ? 'k' : 'P'; text[i + 1] = kilowatts ? 'W' : 'S'; ++i;
        }
    return text;
}

} // namespace gt2
