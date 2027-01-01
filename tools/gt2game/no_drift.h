#pragma once
// A front-driven car is turned away from the drift contest and from the B-Spec drift show, with one of two jokes.
// A four-wheel drive car may go in, and only hears what the paddock thinks of it.
#include <iterator>
#include <random>
#include <string>
#include <vector>

#include "gt2formats/translate.h"

namespace gt2game {
inline constexpr int kFrontDriven = 1, kFourWheel = 2; // the drive of a garage car (weightDrive >> 13) and of a car's body

inline std::vector<std::string> NoDriftWords() { // two lines in the player's language; the jokes take turns, the first one is drawn
    static constexpr const char* kWords[] = {"No handbrake heroes here. Come back with a proper drift car.", "We've run out of McRonald's trays. Come back with a proper drift car."};
    static unsigned turn = std::random_device{}();
    const std::string words(gt2::lang::Tr(kWords[turn++ & 1]));
    const size_t stop = words.find(". ");
    if (stop == std::string::npos) return {words};
    return {words.substr(0, stop + 1), words.substr(stop + 2)};
}
inline std::string FourWheelWords() { // for lines::Comment
    static constexpr const char* kWords[] = {"AWD at a drift event. Bold. All four tyres are crying already.", "That's not drifting, that's a rally that took a wrong turn.",
                                             "Four driven wheels? Ken would smile. The judges won't."};
    static unsigned turn = std::random_device{}();
    turn += 1 + std::random_device{}() % (std::size(kWords) - 1); // any but the last one
    return std::string(gt2::lang::Tr(kWords[turn % std::size(kWords)]));
}
} // namespace gt2game
