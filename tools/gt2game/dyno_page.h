#pragma once
// The dyno: the state of a visit (maps, pulls, the hired tuner) and its 1280 x 720 page, without a window.
#include <array>
#include <cstdint>
#include <functional>
#include <optional>
#include <string>
#include <vector>

#include "game/menu/menu_car.h"
#include "gt2formats/garage_words.h"
#include "gt2formats/car_params.h"
#include "gt2formats/dyno_log.h"
#include "gt2formats/dyno_tune.h"

namespace gt2game {
namespace page { struct Canvas; }

struct DynoRun {
    struct Point { int rpm; double torqueNm, power; };
    std::vector<Point> cold, hot; // the pull itself and the same engine after a few laps
    const char* camName = "";
    std::vector<Point> fixedCam;  // the pull with the turning intake cam held still (vtec.h); empty = the car has none
    std::array<gt2::dyno::Reading, gt2::dyno::kZones> zones{};
    double peakPower = 0, peakTorque = 0, hotPower = 0, percent = 0;
    int powerRpm = 0, torqueRpm = 0;
};

struct DynoLive { double power = 0, torqueNm = 0, boost = 0, afr = 0, knock = 0; bool load = false; };

class DynoSmoke;

// What moves on the page. `reveal` 0..1: how much of the pull has run, 1 = finished.
struct DynoFrame { double reveal = 1, rpm = 800, turn = 0; const DynoSmoke* smoke = nullptr; double flash = -1; /* 0..1: the map on its way into the ECU, below 0 = not now */ double load = -1; /* the same for a base map on its way from the server */ };

// The camera of the 3D car in the test cell, in the menus' 512 x 480 frame (MenuCarView::Append). The scales are the page's
// share of the window against a 16:9 one, 1 on such a window.
gt2::menu::MenuCarProjection DynoView(double scaleX, double scaleY);

// What a mixture is worth in one cell: torque, less the price of knock and a glowing manifold.
inline double MixtureValue(const gt2::dyno::Reading& z) { return z.multiplier - .1 * std::max(0.0, z.knock - gt2::dyno::kKnockShown + .15) - .002 * std::max(0.0, z.exhaustTemp - gt2::dyno::kWarmExhaust); }
constexpr int kMixtureOff = 2; // Target AFR x 10: closer than this to the best is right

class DynoVisit {
public:
    // `random` gives a number in [0, 1).
    DynoVisit(const gt2::CarParamTables& tables, uint32_t carId, const gt2::CarConfig& config, std::string carName, std::function<double()> random);

    enum Row { kBoost, kIgnition, kFuel, kCams, kRevLimit, kButtons, kRows, kLaunch, kGears /* on the Advanced pages only */ };
    enum Button { kPull, kBase, kTuner, kMaps, kSave, kHistory, kLeave, kButtonCount };

    void Move(int dx, int dy);
    void Change(int by); // the selected cell
    Button Selected() const { return Button(column_); }
    bool OnButtons() const { return screen_ == kClassic ? row_ == kButtons : screen_ == kList && listButtons_; }

    // ---- Simple or Advanced, and the Advanced pages (dyno_tables.cpp)
    enum Screen { kClassic, kChooser, kList, kTable };
    Screen Page() const { return screen_; }
    void AskMode();            // the question on the way in; cars without an ECU to tune are not asked
    void ChooseMode(int dx);   // the other one
    void EnterMode();
    void OpenMap();            // the list's entry
    bool OpenCells(int row, int first); // the entry with these cells, if this car has it
    void CloseMap();
    void MoveCell(int dx, int dy, bool mark); // `mark` stretches the block of cells
    void SmoothCells();
    void AutoAfr();            // the wideband does the mixture, all of its table; the tuner does not work on tables
    void CellsToBase();
    void ToggleSurface() { surface_ = !surface_; }
    void ToggleLive();         // the dyno brake holds the engine at the cell
    void ToggleDrive();        // the maps show the last drive instead of the last pull
    bool HasDrive() const { return bool(drivenLog_); }
    struct Held { bool on = false, reached = true; double rpm = 0, load = 0, throttle = 0, torqueNm = 0, power = 0; gt2::dyno::Reading now; };
    Held Holding() const;
    bool Advanced() const { return bool(map_.tables); }

    // ---- the guide (dyno_guide.cpp)
    enum StepState { kDone, kTodo, kTrouble };
    struct GuideStep { std::string name; std::vector<std::string> lines; std::string now; StepState state = kDone; int row = -1, table = -1, zone = -1; bool part = false; }; // row -1: nothing to open; zone: the rpm it is about
    std::vector<GuideStep> Guide() const;
    // The panel of the four maps: what each one is for, and whether it is there
    struct MapCard { int mode; const char* name; const char* use; std::string state; bool ready = false, on = false; double power = 0; };
    std::array<MapCard, 4> MapCards() const;
    int NextStep() const; // the one to do now
    int StepHere() const;               // the one the cursor is on, -1 = none
    void GoOn();                        // the cursor to what has to be done next
    void ShowTutorial(bool on) { tutorial_ = on; }
    bool Tutorial() const { return tutorial_; }
    bool Changed() const;               // since the last pull
    // What a cell of the open table does. way: 1 = more, -1 = less, 0 = leave it. gain: % of torque for one step more
    struct CellTip { bool path = false; StepState state = kDone; int way = 0; double gain = 0; std::string text; gt2::dyno::Reading now, up, down; };
    double Potential() const; // what the page shows: run_.percent, or 100 on the map or setup the car was built with
    std::string PotentialText() const;
    bool AsBuilt() const;
    CellTip TipOf(int row, int column) const;
    int BestMixture(int row, int column) const; // Target AFR x 10 that pulls best in this cell, as Auto AFR finds it
    bool OnPath(int row, int column, int table = -1) const; // -1: of the open table; the engine ran here in the last pull
    bool NextCell();
    int WantedCell() const; // column * rows + row of the next one to change, -1 = none
    int OpenTable() const; // -1 = none
    int CellRow() const { return cellRow_; }
    int CellColumn() const { return cellColumn_; }

    void Pull();
    // The first pull is drawn over an earlier one, `label`; later ones over the pull before.
    void ShowBefore(DynoRun run, std::string label) { previous_ = std::move(run), hasPrevious_ = !previous_.cold.empty(), before_ = std::move(label); }
    DynoRun FactoryRun() const; // the car as it was sold
    void LoadBaseMap();
    std::vector<std::string> PartsList() const; // what the server is told
    int TunerPrice() const;
    // The three maps for the D-pad: the tuner sets them up once for each car, after that the button picks the one the car starts with.
    bool Flashed() const { return bool(stored_.sets) && Saved(); } // the maps are in the ECU: the D-pad finds them
    bool Saved() const;
    bool Kept() const { return (parts_.computer || parts_.Mechanical()) && !Dirty() && (Flashed() || !map_.sets); } // nothing new to store
    void NextMode();
    // Lets the tuner work for `money`; true when the map got better and the price is due. Sets the message.
    bool HireTuner(int money);
    // The tuner starts from a base map that was loaded in this visit. False, with the message, while it was not; what he refuses anyway is his to say.
    bool TunerReady();
    // False after tuning that is not in the ECU: the message says so and the cursor stands on the button that stores it.
    bool MayLeave();
    // Stores the map and returns its number, 0 when refused (see Message()).
    uint16_t Store();

    bool Dirty() const { return !(map_ == stored_); }
    const gt2::dyno::Map& Map() const { return map_; }
    const gt2::dyno::Parts& Parts() const { return parts_; }
    const DynoRun& Last() const { return run_; }
    void Say(std::string text) { message_ = std::move(text); }
    const std::string& Message() const { return message_; }
    std::string Next() const { return Remarks() ? next_ : std::string(); }
    std::string Quote() const { return Remarks() ? quote_ : std::string(); }
    double Percent(const gt2::dyno::Map& map) const; // of the gain the parts allow, on a hot engine

    int RevLimit() const { return revLimit_; }
    // The gauges at `rpm` of the last pull; below 1500 rpm the engine idles.
    DynoLive Live(double rpm) const;
    // The rpm at a moment of the pull (0..1) and the idle after it.
    double PullRpm(double reveal) const;
    // The driven axles; the rollers stand under them. SetAxles: where the front and the rear wheels are (metres from the
    // car's origin, + = rear).
    bool Drives(size_t axle) const { return drive_ == 2 || (drive_ == 1) == (axle == 0); }
    void SetAxles(double front, double rear) { axles_ = {front, rear}; }
    static constexpr double kLimiterFrom = .87; // the end of the pull is held against the rev limiter
    bool Cutting(double reveal) const;          // the limiter cuts at this moment
    const gt2::dyno::Map& Pulled() const { return pulled_; }

    std::vector<uint32_t> Draw(int money, const DynoFrame& frame) const; // dyno_draw.cpp
    static constexpr int kWidth = 1280, kHeight = 720;
    static constexpr int kCarX = 40, kCarY = 69, kCarW = 615, kCarH = 300, kCarYaw = 0x5C0; // the test cell on the page

private:
    struct Tuning { // notes that the work in its scope changed the map
        explicit Tuning(DynoVisit& visit) : visit(visit), was(visit.map_) {}
        ~Tuning() { visit.tuned_ |= !(visit.map_ == was); }
        DynoVisit& visit;
        const gt2::dyno::Map was;
    };
    bool BaseFirst() const { return !based_ && !Advanced() && (parts_.computer || parts_.pump) && TiredParts().empty(); }
    bool TuneFor(int money, bool trial = false); // trial: straight to the best he can do, and nothing is said about it
    std::string HeldBy(const gt2::dyno::Map& safe) const; // the part that keeps his safe best low, and what helps; empty = none
    void TellNext(const std::string& held); // after his work: is it worth hiring him again
    void Stow();                // what was changed into the car's three maps
    void HoldBack();            // Simple ends at 90 % of the potential
    void ThreeMaps(bool saved); // of a car of before v197
    void TablesFromSimple();
    gt2::dyno::Map ServerMap() const; // safe with the parts that are on the car now, and far from what they can do
    void LeaveEco();            // it follows Normal: that is the one to change
    DynoRun Measure(const gt2::dyno::Map& map) const;
    std::vector<DynoRun::Point> Curve(const gt2::CarConfig& config, const gt2::dyno::Map* map, double heat, int* revLimit = nullptr) const;
    bool NeedsComputer();
    void ChangeCams(int by);
    void ChangeStart(int by); // kLaunch and kGears
    int GearCells() const;    // the forward gears, up to six
    int CamCells() const; // of the cams' row, 0 = this car has none
    std::string CamName() const { return parts_.camName; }
    int LastColumn() const; // of the selected row

    const gt2::CarParamTables& tables_;
    uint32_t carId_;
    double Worn() const;
    std::vector<uint8_t> FlashBytes() const; // the map as the animation shows it, not the format on disk
    std::string FlashFile() const;
    std::string LimiterText() const; // how much of the power is left at the limiter
    std::string WornText() const;
    static constexpr double kTunerNeeds = 80; // % of the engine, the turbo and the clutch that must be left for the hired tuner
    std::string TiredParts(bool percent = false) const;
    void Remark(const gt2::words::Say& list);
    void RemarkOnRefusal();
    void RemarkOnCar(); // after a good job
    bool Remarks() const { return !quote_.empty() && quoteFor_ == message_; }
    gt2::CarConfig config_;
    gt2::CarConfig fresh_; // the same car without its wear: a map is judged by what it does, not by how tired the engine is
    std::string name_;
    std::function<double()> random_;
    gt2::dyno::Parts parts_;
    gt2::dyno::Map best_, map_, stored_, pulled_;
    DynoRun run_, previous_;
    bool hasPrevious_ = false;
    double stockShare_ = 0, bestShare_ = 1; // mean power over the zones
    double springBest_ = 100;               // % of the potential within reach while the spring of the wastegate holds the boost
    std::string before_; // what the grey curves are, empty = the previous pull
    std::optional<gt2::CarConfig> stock_;
    int row_ = 0, column_ = 0, revLimit_ = 0;
    bool based_ = false, baseAsked_ = false; // in this visit: a base map was loaded; the tuner asked for one
    bool tuned_ = false;                     // since the map was last stored
    int drive_ = 0; // sim::CarParams::driveType: 0 FR, 1 FF, 2 4WD, 3 MR, 4 RR
    std::array<double, 2> axles_{-1.37, 1.37};
    std::string message_, next_, quote_, quoteFor_; // next_: under the remark, whether the tuner should come again; quote_: the tuner's remark, there as long as the message it came with

    struct Entry { const char* name; const char* about; int table; int row = 0, first = 0, count = 0; }; // table: -1 cells of the simple page, -2 a heading
    const Entry* Opened() const;
    void MakeList();
    void MoveList(int dx, int dy);
    void ChangeCells(int by);
    void TellCells();
    template <class F> void EditCells(F&& value);
    void FindTrouble();
    double HeldZone() const;
    double HeldLoad(bool* reached) const;
    std::string CellText(int row, int column) const;
    void DrawChooser(page::Canvas& c, int money) const;
    void DrawAdvanced(page::Canvas& c, int money, const DynoFrame& frame) const;
    void DrawList(page::Canvas& c) const;
    void DrawTable(page::Canvas& c, const DynoFrame& frame) const;
    void DrawPower(page::Canvas& c, int x, int y, int w, int h, const DynoFrame& frame) const;
    void DrawReadings(page::Canvas& c, int x, int y, int w, int h, const DynoFrame& frame) const;
    Screen screen_ = kClassic;
    void DrawCellCoach(page::Canvas& c, int x, int y, int w, int h) const;
    bool advancedChosen_ = false, listButtons_ = false, surface_ = false, live_ = false, placed_ = false;
    std::vector<Entry> entries_;
    int entry_ = 1, cellRow_ = 0, cellColumn_ = 7, markRow_ = 0, markColumn_ = 7; // the cursor and the other corner of the block
    gt2::dyno::Tables base_;   // what the changed cells are compared with
    std::shared_ptr<const gt2::dyno::Tables> untouched_; // the tables as they came from Simple
    gt2::dyno::Map liveMap_;   // the map and its curve when the rollers took hold
    std::vector<DynoRun::Point> liveCurve_;
    std::vector<std::array<double, 2>> trace_; // zone and load of the last pull
    std::array<std::vector<int>, gt2::dyno::kTables> trouble_;
    std::optional<gt2::dyno::Datalog> drivenLog_; // of the map in the car, or of the one before it
    bool showDrive_ = false;
    void MeasureMaps();
    std::array<double, gt2::dyno::kModes> mapPower_{}; // on the chooser, 0 = there is none
    uint32_t seen_ = 0; // the steps View has been to since the last pull
    gt2::dyno::Reading HeldAt(gt2::dyno::Table t, int row, int column, int by, double aside = 0) const; // the cell on the rollers with `by` more in it
    std::vector<gt2::dyno::Reading> AlongPull(const gt2::dyno::Tables& tables) const; // of the map with these tables, hot, at every tenth of a zone up to the limiter
    int RoomFor(gt2::dyno::Table t, int row, int column) const; // how much more this cell takes, when every other arrow of the table is followed too
    int CellNear(gt2::dyno::Table t, double zone, double load) const; // its number in the table
    double KnockIn(int row, int column) const; // of the ignition table: what a pull of the map as it is now would hear nearest to this cell
    void NewPlan() const;                      // the map has changed: forget what was worked out
    mutable std::vector<double> knockIn_;
    mutable gt2::dyno::Map planFor_;
    mutable std::array<std::vector<int>, gt2::dyno::kTables> plan_;
    mutable gt2::dyno::Map bestFor_;       // the map bestMixture_ was worked out for
    mutable std::vector<int> bestMixture_; // 0 = not yet
    bool tutorial_ = true; // the coach is on the Advanced pages
    std::array<std::vector<gt2::dyno::LogCell>, gt2::dyno::kTables> logged_; // while it is shown
};

} // namespace gt2game
