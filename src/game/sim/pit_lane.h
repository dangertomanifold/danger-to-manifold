#pragma once
// Ours: the pit lane of an imported GT4 course. The import brings the lane as the course's line 3 but only a stand-in for the
// list 4 that the original's pit state machine (0x80036CA4) needs, along the start straight. FindPitLane measures where the
// lane leaves the racing line and writes the twelve records the original courses have:
//   0 the AI turns off, 1 the lane's entry, 2 slow from here, 3..8 the boxes, 9 full speed again, 10 the exit, 11 back on the line.
// The original marks the lane's road polygons for a human's entry; here InPitLane answers by position.
#include <cstdint>
#include <vector>

#include "gt2formats/course_data.h"

namespace gt2::sim {

struct RaceCourseData;

struct PitSample { // every 4 m from before the entry to the exit
    int32_t distance;            // 16.16 m, past the start line + the course length
    int32_t laneX, laneY, x, y;  // the lane's and the racing line's point, simulation plane 1/4096 m
};
struct PitLimit { int32_t from, to, speed; }; // the way in: 54 km/h at the narrow entry, slower round tight bends (1/4096 m/s)
struct PitLane {
    std::vector<TrackRaceRecord> records; // list 4; empty = the course has no lane of its own
    std::vector<PitSample> samples;
    std::vector<PitLimit> limits;
    int32_t entry = -1; // where the lane leaves the road
};
// The AI's speed on its way in, 1/4096 m/s, with room to brake before each limit; INT32_MAX = none ahead.
int32_t PitEntrySpeed(const std::vector<PitLimit>& limits, int32_t courseLength, int32_t distance);
PitLane FindPitLane(const RaceCourseData& course, int32_t courseLength);
bool NearPitLane(const std::vector<PitSample>& samples, int32_t courseLength, int32_t distance); // between the lane's ends
bool InPitLane(const std::vector<PitSample>& samples, int32_t courseLength, int32_t distance, int32_t x, int32_t y);
bool MissedPitLane(const std::vector<PitSample>& samples, int32_t entry, int32_t courseLength, int32_t distance, int32_t x, int32_t y); // past the entry, still on the road

} // namespace gt2::sim
