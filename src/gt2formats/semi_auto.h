#pragma once
// Ours: cars that left the factory without a clutch pedal: automated manuals, paddle-shifted racing cars, and automatics with a manual
// mode. Their computer refuses a downshift the engine could not take, so they never end in a money shift (tools/gt2game/gear_guard.h).
#include "gt2formats/car_info.h"
#include <unordered_set>

namespace gt2 {
inline bool SemiAutomatic(uint32_t carId) {
    static const std::unordered_set<uint32_t> cars = [] {
        std::unordered_set<uint32_t> out;
        for (const char* id : {
                 // automated manuals
                 "z0798", "z0812", "z0865", "z1047",
                 // racing and rally cars with paddles
                 "z0121", "z0454", "z0455", "z0056", "z0944", "z0953", "z1046",
                 // automatics and CVTs with a manual mode, never sold with a pedal
                 "z0085", "z0089", "z0090", "z0132", "z0155", "z0157", "z0171", "z0198", "z0200", "z0209", "z0285", "z0306", "z0319", "z0337",
                 "z0339", "z0438", "z0439", "z0457", "z0458", "z0461", "z0466", "z0469", "z0504", "z0544", "z0560", "z0564", "z0574", "z0585",
                 "z0590", "z0595", "z0599", "z0602", "z0603", "z0678", "z0715", "z0752", "z0754", "z0815", "z0833", "z0834", "z0840", "z0925",
                 "z0926", "z0955", "z0956", "z1031", "z1032", "z1033", "z1071",
                 // the same of the disc; its racing modification ends in r
                 "acoen", "acoer", "acosn", "acosr", "bjk8n", "bjkrn", "dcien", "dcier", "gm32n", "gmc4n", "gme5n", "s2irr", "ssv4n", "ssv4r", "ssvxn",
                 "ssvxr", "t2a1n", "t2a1r", "t2a3n", "t2a3r", "t2lgn", "t2lgr", "t2lsn", "t2lsr", "t2prn", "t2prr", "t2s3n", "t2s3r"}) out.insert(PackCarId(id));
        return out;
    }();
    return cars.contains(carId);
}
} // namespace gt2
