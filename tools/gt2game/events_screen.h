#pragma once
// Our races on the GT4 courses (events_page.h) with the current garage car: the page, the race, prizes, history and wear.
#include "gt4_track_menu.h"
#include "gt2formats/car_info.h"
#include "game/career/adverts.h"
#include "game/career/career_state.h"
#include "game/career/special_events.h"

namespace gt2game {
// Once round the block in a car from the adverts; true when it came all the way back.
bool RunTestDrive(GameWindow& window, const gt2::DiscImage& disc, const gt2::GtfsVolume& vol, const ArcadeModeOptions& options, gt2::career::CareerState& state, const gt2::career::Advert& advert);
void RunOwnEvents(GameWindow& window, const gt2::DiscImage& disc, const gt2::GtfsVolume& vol, const ArcadeModeOptions& options, gt2::career::CareerState& state);
// A race of ours from the menus, then what it did to the car; null = the Banger Cup with its own pages.
void RunOwnRace(GameWindow& window, const gt2::DiscImage& disc, const gt2::GtfsVolume& vol, const ArcadeModeOptions& options, gt2::career::CareerState& state, const gt2::career::SpecialEvent* event, uint32_t seed);
}
