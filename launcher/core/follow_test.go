package core

import (
	"fmt"
	"os"
	"path/filepath"
	"testing"
)

// The lines are the converter's own (prepare-gt4-release.py, package-quest-gt4.py).
func TestFollow(t *testing.T) {
	var p float64
	var step, left string
	s := &Setup{Show: func(a float64, b, c string) {
		if a < p {
			t.Fatalf("went back from %v to %v at %s", p, a, b)
		}
		p, step, left = a, b, c
	}}
	s.parts = [4]part{{weight: 0}, {}, {weight: 1}, {}}
	f := &follow{s: s, at: -1, dir: t.TempDir()}
	is := func(want float64, st, l string) {
		t.Helper()
		if p < want-.001 || p > want+.001 || step != st || left != l {
			t.Fatalf("%.3f %q %q, not %.3f %q %q", p, step, left, want, st, l)
		}
	}
	f.look()
	f.line("Python ready: C:\\x\\python.exe")
	f.line("Converting 400 models from 390 sources with 4 workers")
	f.line("Converted 200/400: a/body.gltf")
	is(.27, "Converting the cars", longest+" 200 of 400 cars done. "+slower)
	f.line("Model conversion: 1500.0s")
	f.line(`Running: C:\t\python.exe C:\t\scripts\build_gt4_materials.py --pack`)
	is(.42, "Preparing glass and lights", longest+" "+slower)
	for i := range 100 {
		os.MkdirAll(filepath.Join(f.dir, "alignment", "native", fmt.Sprint(i)), 0o755)
	}
	f.look()
	is(.44, "Preparing glass and lights", longest+" 100 of 400 cars done. "+slower)
	f.line("alignment: 300.0s")
	f.line(`Running: C:\t\python.exe C:\t\scripts\build_gt4_native.py --pack`)
	is(.62, "Finishing the car bodies and interiors", longest+" "+slower)
	f.line("Exporting GT4 circuits and AI...")
	f.line(`Running: C:\t\python.exe C:\t\scripts\import_gt4_tracks.py --iso`)
	is(.83, "Building the tracks", longest+" "+slower)
	f.line("GT4 expansion prepared: C:\\x")
	f.line("GT4 bundle: 10000/20000 files.")
	is(.945, "Packing everything together", longest+" 10000 of 20000 files done. "+slower)
	f.line("GT4 bundle verified: 20000 files.")
	f.line("GT4 INSTALLATION COMPLETE ON PC / PCVR: x")
	is(1, "Putting the cars and tracks into the game", longest+" "+slower)
}
