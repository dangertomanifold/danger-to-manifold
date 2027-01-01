package core

import (
	"encoding/binary"
	"os"
	"path/filepath"
	"strings"
	"testing"
)

// fake makes a tiny ISO9660 image with one executable in the root.
func fake(t *testing.T, name string, sector int, exe string) string {
	const n = 40
	flat := make([]byte, n*2048)
	pvd := flat[16*2048:]
	copy(pvd, "\x01CD001\x01")
	binary.LittleEndian.PutUint32(pvd[158:], 20)
	binary.LittleEndian.PutUint32(pvd[166:], 2048)
	r := flat[20*2048:]
	id := exe + ";1"
	r[0], r[32] = byte(33+len(id)+1), byte(len(id))
	binary.LittleEndian.PutUint32(r[2:], 21)
	binary.LittleEndian.PutUint32(r[10:], 2048)
	copy(r[33:], id)
	out := flat
	if sector == 2352 {
		out = make([]byte, n*2352)
		for i := 0; i < n; i++ {
			copy(out[i*2352:], "\x00\xff\xff\xff\xff\xff\xff\xff\xff\xff\xff\x00")
			out[i*2352+15] = 2
			copy(out[i*2352+24:], flat[i*2048:(i+1)*2048])
		}
	}
	p := filepath.Join(t.TempDir(), name)
	os.WriteFile(p, out, 0o644)
	return p
}

func TestCheckDisc(t *testing.T) {
	for _, c := range []struct {
		slot, sector    int
		file, exe, want string
	}{
		{0, 2352, "a.bin", "SCUS_944.55", "Arcade"},
		{0, 2352, "a.bin", "SCES_123.80", "European"},
		{0, 2352, "a.bin", "SCUS_944.88", "Wrong version"},
		{0, 2048, "a.bin", "SCUS_944.88", "BIN and CUE"},
		{0, 2048, "a.iso", "SCUS_973.28", "Choose the Gran Turismo 2"},
		{1, 2352, "a.bin", "SCUS_944.88", "Choose Gran Turismo 4"},
		{1, 2048, "a.iso", "SCES_517.19", "European"},
		{1, 2048, "a.iso", "SCUS_973.28", "damaged"},
		{1, 2048, "a.iso", "SLUS_200.01", "different game"},
	} {
		_, err := CheckDisc(c.slot, fake(t, c.file, c.sector, c.exe))
		if _, ok := err.(Refused); !ok || !strings.Contains(err.Error(), c.want) {
			t.Errorf("%+v: %v", c, err)
		}
	}
	d := t.TempDir()
	os.WriteFile(d+"/x.cue", []byte("FILE \"gone.bin\" BINARY\n"), 0o644)
	os.WriteFile(d+"/junk.bin", make([]byte, 5000), 0o644)
	for p, w := range map[string]string{"x.cue": "missing", "a.7z": "Extract", "no.bin": "File not found", "junk.bin": "too small"} {
		if _, err := CheckDisc(0, d+"/"+p); err == nil || !strings.Contains(err.Error(), w) {
			t.Error(p, err)
		}
	}
	os.WriteFile(d+"/y.cue", []byte("FILE \"a.bin\" BINARY\r\n  TRACK 01 MODE2/2352\r\n"), 0o644)
	os.Rename(fake(t, "a.bin", 2352, "SCUS_944.55"), d+"/a.bin")
	if _, err := CheckDisc(0, d+"/y.cue"); err == nil || !strings.Contains(err.Error(), "Arcade") {
		t.Error(err)
	}
}
