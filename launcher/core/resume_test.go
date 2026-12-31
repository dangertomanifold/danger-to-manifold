package core

import (
	"os"
	"path/filepath"
	"testing"
)

func TestCarryOn(t *testing.T) {
	in, err := Open(t.TempDir())
	if err != nil {
		t.Fatal(err)
	}
	s := &Setup{In: in}
	mk := func(p ...string) {
		f := in.Path(p...)
		os.MkdirAll(filepath.Dir(f), 0o755)
		os.WriteFile(f, []byte("{}"), 0o644)
	}
	work := in.Path("versions", "0.9.6", "work")
	os.MkdirAll(work, 0o755)
	mk("versions", "0.9.2", "work", "g11.preparing", "vol", "x") // stopped too early
	mk("versions", "0.9.2", "work", "gt4-tools", "x")
	if out := s.carryOn(work); out != "" {
		t.Fatal(out)
	}
	mk("versions", "0.9.2", "work", "g22.preparing", "modelsets", "gt4", "provenance.json") // as 0.9.2 leaves it
	mk("versions", "0.9.2", "work", "g22.preparing", "gt4-models.tar.1.partial")
	if out := s.carryOn(work); out != filepath.Join(work, "g22") {
		t.Fatal(out)
	}
	if _, err := os.Stat(filepath.Join(work, "g22.preparing", "modelsets", "gt4", "provenance.json")); err != nil {
		t.Fatal(err)
	}
	if l, _ := filepath.Glob(filepath.Join(work, "g22.preparing", "*.partial")); len(l) > 0 {
		t.Fatal(l)
	}
	if a, _ := in.Need(nil); a >= gt4Space {
		t.Fatal("still wants the space for the whole conversion")
	}
}
