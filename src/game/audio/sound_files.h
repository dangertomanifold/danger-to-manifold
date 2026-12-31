#pragma once
// Sounds beside the program, in the folder of the recorded engines (recorded_engine.h): each takes the place of the built-in one.
// The program comes without them. <kit>-whine.adpcm, turbo-air.adpcm and turbo-<n>.adpcm are SPU ADPCM at 31183 Hz, pop-<n>.pcm
// and diesel-shot-<n>.pcm 16-bit samples at that rate.
#include <cstdint>
#include <span>
#include <string>

namespace gt2::audio {
std::span<const uint8_t> SoundFile(const std::string& name); // read once and kept; empty when there is none
}
