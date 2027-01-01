# What this version changes

This is a modification of [Gran Turismo 2 PC](https://github.com/dubrovskiy-yevhen-stakelogic/gt-2-pc) 1.3.0 by Yevhen Dubrovskyi
and contributors. The original code and the changes are both under the [MIT License](LICENSE).

No game data is included, and no car model, recording or logo taken from another game. Cars and courses come from the
player's own Gran Turismo 2 disc and, through the import tools of the original project, from their own Gran Turismo 4 disc.
The screenshots and the release workflow of the original project are left out; its readme is
[here](https://github.com/dubrovskiy-yevhen-stakelogic/gt-2-pc/blob/v1.3.0/README.md).

## Added
- **Dyno and ECU tuning**: a simple and an advanced screen with map tables, knock, engine heat and power runs that are kept; cars
  without an ECU have their screws and jets instead.
- **Wear of engine, turbo, tyres, brakes, gearbox and other parts**, faults with a scanner, a Workshop for repairs; pit work in long races; yellow flags.
- **Tuning Shop, Body Shop and Wheel Shop** on one city map, gauges, fuel and ignition parts, drift parts, Backyard Mods.
- **Used-car adverts with test drives, B-Spec driver, special events, quarter mile, achievements**, circuits of an imported GT4 disc.
- **Computed engine sound** (F10 > Sound > Engine sound > Danger to Manifold): gas flow through the valves and pipes of each engine, calculated live. No recordings.
- **Street physics** (F10), variable valve timing, fuel use and refuelling, soft tyre smoke, exhaust smoke and flames, looking around with
  the right stick, a time difference to the best lap, a photo mode and a television camera in replays.
- **Gauges and pause menu switches of each decade.**
- **Steering wheels**: force feedback from our physics, an H-shifter and a settings page with a description of every slider
  ([docs/WHEELS.md](docs/WHEELS.md)). Not yet tried on a real wheel.
- **Banger Cup**, a race for cheap worn-out cars; money shifts, semi-automatic gearboxes and kickdown.
- **Rally sticker look** of our pages, dealers, shops, pause menu, results, settings and maps. `scripts/rally` and `scripts/race_words` make its
  letters, icons and pages.
- **Music of both games in turn** (F10 > Sound), and new defaults that only a new install gets.
- **Radio in the pause menu**, blinking ABS, TC and ESP lights, ABS and ESP on the d-pad, and our own races inside the race menus of GT2.
- **Joke names for the brands of parts and ECUs** (`src/gt2formats/brand_names.h`), put on when the data is loaded, so old saves keep working.
- **"Did you know" cards** on the loading screens, 80 of them, drawn for this mod.
- **Worn gearboxes** grind and miss gears, a worn driveshaft shakes the car. The cockpit view is there only in cars with a real interior.
- **The conversion of a GT4 disc** is faster and carries on after an interruption.

Not every feature has been tested with this public version yet.

## Sounds
- Blow-offs and diesel exhaust shots are cut from two CC0 recordings: freesound.org/s/496171 (editboy23) and freesound.org/s/659544 (EwanPenman11).
- Petrol exhaust shots are computed by `tools/art/make_pop_shots.py`.
- `src/game/audio/recorded_engine.*` can play the player's own files from a `silniki` folder (or `GT2_ENGINE_SOUNDS`). None are included.

## Pictures
The map, menu pages, icons and garage rooms are drawings and Blender renders made for this mod. `tools/art` holds the scripts of the
map and the tuning pages. The fonts in them are listed in [THIRD_PARTY.md](THIRD_PARTY.md), all under the SIL Open Font License
(texts in `third_party`).

## Trademarks
Gran Turismo is a trademark of Sony Interactive Entertainment. Car and part names belong to their owners.
This project is not affiliated with or endorsed by any of them.
