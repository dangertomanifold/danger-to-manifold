// The driven line of the new asphalt (gt2view/driven_line.h): its shape by itself, and on every course of a disc image.
// gt2drivenlinechecks [disc image]
#include <cstdio>
#include <exception>

#include "gt2formats/track.h"
#include "gt2vfs/disc_image.h"
#include "gt2vfs/gtfs.h"
#include "gt2view/driven_line.h"

using namespace gt2;
static int failed = 0;
static void Check(bool ok, const char* what) { if (!ok) std::printf("FAILED: %s\n", what), ++failed; }

int main(int argc, char** argv) try {
    // A 100 m square's first side is straight; the line's own side is signed.
    std::vector<TrackRaceRecord> square(4);
    const int at[4][2] = {{0, 0}, {100, 0}, {100, -100}, {0, -100}};
    for (size_t i = 0; i < 4; ++i) square[i].x = at[i][0] * 4096, square[i].y = at[i][1] * 4096;
    const DrivenLine line(square);
    Check(line.Points().size() == 132, "a point every 3 m");
    Check(std::abs(line.Beside(50, 2) - 2) < .01f && std::abs(line.Beside(50, -2) + 2) < .01f, "signed metres beside the line");
    Check(line.Beside(50, 50) == DrivenLine::kFar && line.Beside(4000, 4000) == DrivenLine::kFar, "far away");
    Check(DrivenLine().Beside(0, 0) == DrivenLine::kFar && DrivenLine(std::vector<TrackRaceRecord>{}).Points().empty(), "no line");
    if (argc > 1) {
        const DiscImage disc(argv[1]);
        const GtfsVolume vol(disc);
        int courses = 0, lines = 0;
        for (const auto& f : vol.Files()) {
            if (f.path.rfind("crsobj/", 0) != 0 || f.path.find(".tro") == f.path.npos) continue;
            const auto bytes = vol.Read(f.path.substr(0, f.path.find(".tro") + 4));
            const Track track = ParseTrack(bytes);
            const DrivenLine driven(ParseTrackRaceData(bytes).lists[6]);
            ++courses;
            const auto& p = driven.Points();
            if (p.empty()) { std::printf("%s: no line\n", f.path.c_str()); continue; }
            ++lines;
            int sharp = 0, off = 0;
            for (size_t i = 0; i + 2 < p.size(); ++i) {
                const float turn = std::remainder(std::atan2(p[i + 2][1] - p[i + 1][1], p[i + 2][0] - p[i + 1][0]) - std::atan2(p[i + 1][1] - p[i][1], p[i + 1][0] - p[i][0]), 6.2831853f);
                sharp += std::abs(turn) > .7f;
            }
            for (const auto& chunk : track.chunks) off += std::abs(driven.Beside(float(chunk.centre[0]) / 65536, float(chunk.centre[2]) / 65536)) > 20;
            if (sharp > 2 || off * 10 > int(track.chunks.size())) std::printf("%s: %zu points, %d sharp joints, %d of %zu chunks far off\n", f.path.c_str(), p.size(), sharp, off, track.chunks.size());
        }
        std::printf("%d courses, %d with a line\n", courses, lines);
        Check(lines > 0, "the disc's courses have lines");
    }
    std::printf(failed ? "%d checks failed\n" : "driven line checks passed\n", failed);
    return failed != 0;
} catch (const std::exception& e) { std::printf("FAILED: %s\n", e.what()); return 1; }
