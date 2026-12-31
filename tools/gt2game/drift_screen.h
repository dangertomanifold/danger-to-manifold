#pragma once
// The drift contest with the current garage car on a course of the course menu.
#include <string>

#include "events_screen.h"

namespace gt2game {
void RunDriftContest(GameWindow& window, const gt2::DiscImage& disc, const gt2::GtfsVolume& vol, const ArcadeModeOptions& options, const gt2::CarParamTables& tables,
                     const gt2::CarInfoDirectory& cars, gt2::career::CareerState& state, const std::string& track, const std::string& course);
}
