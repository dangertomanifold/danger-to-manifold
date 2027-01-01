"""gold_laps.py <folder>: racing_licence_laps.inc out of the quickest lap of every test that gt2goldlap left there (*.gold.inc)."""
import glob, sys
best = {}
for path in glob.glob(sys.argv[1] + "/*.gold.inc"):
    head, pads = open(path).read().split("\n", 1)
    grade, number, ms, hold = map(int, head.split())
    if ms < best.get((grade, number), (10**9,))[0] and ms < 10**8: best[grade, number] = ms, hold, pads.strip().strip(",")
out = ["// The gold laps, written by scripts/gold_laps.py from what tests/gold_lap.cpp found: the pads of each, as a replay stream."]
for (g, n), (ms, hold, pads) in sorted(best.items()):
    v, lines = pads.split(","), []
    for i in range(0, len(v), 48): lines.append("    " + ",".join(v[i:i + 48]) + ",")
    out += ["constexpr uint8_t kPads%d%d[] = {" % (g, n)] + lines + ["};"]
out.append("constexpr std::array<GoldLap, %d> kGoldLaps = {{" % len(best))
out += ["    {%d, %d, %d, %d, kPads%d%d}," % (g, n, ms, hold, g, n) for (g, n), (ms, hold, _) in sorted(best.items())] + ["}};"]
open("src/game/career/racing_licence_laps.inc", "w").write("\n".join(out) + "\n")
print({k: v[:2] for k, v in best.items()})
