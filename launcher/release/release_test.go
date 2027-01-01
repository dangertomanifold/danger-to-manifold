package release

import (
	"archive/zip"
	"bytes"
	"context"
	"crypto/rand"
	"crypto/sha256"
	"encoding/hex"
	"errors"
	"net/http"
	"net/http/httptest"
	"os"
	"path/filepath"
	"strings"
	"testing"
	"time"

	"dtm/core"
)

func put(t *testing.T, p string, b []byte) {
	t.Helper()
	os.MkdirAll(filepath.Dir(p), 0o755)
	if err := os.WriteFile(p, b, 0o755); err != nil {
		t.Fatal(err)
	}
}

func noise(n int) []byte { b := make([]byte, n); rand.Read(b); return b }

// gt2install and PowerShell are played by small scripts; everything else is the real code.
const fakeGT2 = `#!/bin/sh
for a; do case $a in --data-root=*) d=${a#*=};; esac; done
echo "progress 0.05 Copying"; mkdir -p "$d/simulation" "$d/saves/simulation"; echo x >"$d/simulation/disc.raw2352"; echo {} >"$d/simulation/disc.json"
echo "progress 1 Ready"`
const fakePS = `#!/bin/sh
[ -n "$FAIL" ] && { echo "Preparation failed: <urlopen error [Errno 11001] getaddrinfo failed>"; echo "GT4 import failed (exit code 1). Keep the output and log; do not delete them."; exit 1; }
while [ $# -gt 0 ]; do [ "$1" = -Runtime ] && r=$2; shift; done
echo "Converting 2 models"; echo "Converted 1/2: a"; echo "Converted 2/2: b"
mkdir -p "$r/simulation/expansions/gt4" "$r/modelsets/gt4"; echo 1 >"$r/simulation/expansions/gt4/catalogue.version"`

type world struct {
	t        *testing.T
	srv      string
	prog     string
	launcher string
	hits     map[string]int
	latest   string
}

func (w *world) publish(o Options) *core.Manifest {
	w.t.Helper()
	o.Program, o.Launcher, o.Date, o.Contact = w.prog, w.launcher, "2 January 2027", "mod@example.org"
	o.Out = filepath.Join(w.srv, "download", "v"+o.Version)
	m, err := Build(o)
	if err != nil {
		w.t.Fatal(err)
	}
	if !o.Beta {
		w.latest = m.Tag
	}
	return m
}

func setup(t *testing.T) *world {
	d := t.TempDir()
	w := &world{t: t, srv: d + "/srv", prog: d + "/prog", launcher: d + "/dtm.exe", hits: map[string]int{}}
	put(t, w.launcher, noise(400<<10))
	put(t, w.prog+"/tools/gt2game.exe", noise(900<<10))
	put(t, w.prog+"/tools/gt2install.exe", noise(10))
	put(t, w.prog+"/tools/gt2install", []byte(fakeGT2))
	put(t, w.prog+"/scripts/import-gt4-models.ps1", noise(500))
	put(t, w.prog+"/LICENSE", []byte("MIT"))
	put(t, w.prog+"/docs/same.txt", []byte("MIT"))
	put(t, d+"/bin/powershell.exe", []byte(fakePS))
	t.Setenv("PATH", d+"/bin:"+os.Getenv("PATH"))
	s := httptest.NewServer(http.HandlerFunc(func(q http.ResponseWriter, r *http.Request) {
		p := strings.Replace(r.URL.Path, "/latest/download/", "/download/"+w.latest+"/", 1)
		w.hits[filepath.Base(p)]++
		http.ServeFile(q, r, w.srv+p)
	}))
	t.Cleanup(s.Close)
	core.Feed, core.List = s.URL, s.URL+"/list.json"
	return w
}

func (w *world) install(root string) *core.Install {
	in, err := core.Open(root)
	if err != nil {
		w.t.Fatal(err)
	}
	return in
}

var ctx = context.Background()

func none(float64) {}

func TestUpdateRollbackBackup(t *testing.T) {
	w := setup(t)
	m1 := w.publish(Options{Version: "1.0", Notes: []string{"first"}})
	in := w.install(t.TempDir())
	if err := in.Update(ctx, m1, none); err != nil {
		t.Fatal(err)
	}
	save := filepath.Join(in.Saves(), "simulation", "career.bin")
	put(t, save, []byte("day 1"))

	put(t, w.prog+"/tools/gt2game.exe", noise(900<<10))
	put(t, w.prog+"/docs/new.txt", []byte("new"))
	prev := filepath.Join(w.srv, "download/v1.0/manifest.json")
	w.publish(Options{Version: "1.10", Notes: []string{"second"}, Previous: prev})
	m2, err := core.Latest(ctx, "stable")
	if err != nil || m2.Version != "1.10" || !core.Newer("1.10", "1.9") {
		t.Fatal(m2, err)
	}
	if n := in.Download(m2); n < 900<<10 || n > 950<<10 {
		t.Fatalf("update of %d bytes should hold only the changed game", n)
	}
	clear(w.hits)
	if err := in.Update(ctx, m2, none); err != nil {
		t.Fatal(err)
	}
	if len(w.hits) != 2 {
		t.Fatalf("downloaded more than what changed: %v", w.hits)
	}
	if c := in.Conf(); c.Version != "1.10" || c.Previous != "1.0" {
		t.Fatal(c)
	}
	if b := in.Backups(); len(b) != 1 || b[0].Reason != "before version 1.10" {
		t.Fatal(b)
	}
	put(t, save, []byte("day 2"))
	if err := in.Select("1.0"); err != nil {
		t.Fatal(err)
	}
	if err := in.Check("1.0"); err != nil {
		t.Fatal(err)
	}
	bs := in.Backups()
	if err := in.Restore(bs[len(bs)-1]); err != nil {
		t.Fatal(err)
	}
	if b, _ := os.ReadFile(save); string(b) != "day 1" {
		t.Fatalf("%s", b)
	}
	if b := in.Backups(); len(b) != 3 { // the saves replaced by the restore are kept too
		t.Fatal(b)
	}
	os.WriteFile(bs[0].Path, []byte("junk"), 0o644)
	if in.Restore(bs[0]) == nil {
		t.Fatal("a damaged backup was restored")
	}
	if b, _ := os.ReadFile(save); string(b) != "day 1" {
		t.Fatal("a damaged backup touched the saves")
	}
	// The spare copy of the launcher may be taken away by an antivirus. The version works without it, but a copy that
	// is there and is not the right one still counts as damaged.
	spare := filepath.Join(in.Program("1.10"), core.LauncherFile)
	whole, _ := os.ReadFile(spare)
	os.Remove(spare)
	if err := in.Check("1.10"); err != nil || !in.SpareMissing("1.10") {
		t.Fatal(err)
	}
	put(t, spare, []byte("something else"))
	if in.Check("1.10") == nil || in.SpareMissing("1.10") {
		t.Fatal("a changed launcher passed")
	}
	put(t, spare, whole)
	// A damaged file is noticed and fixed by installing the same version again.
	os.Remove(filepath.Join(in.Program("1.10"), "tools/gt2game.exe"))
	if in.Check("1.10") == nil {
		t.Fatal("damage not noticed")
	}
	if err := in.Update(ctx, m2, none); err != nil || in.Check("1.10") != nil {
		t.Fatal(err)
	}
}

func TestBadDownloadChangesNothing(t *testing.T) {
	w := setup(t)
	m1 := w.publish(Options{Version: "1.0", Notes: []string{"first"}})
	in := w.install(t.TempDir())
	if err := in.Update(ctx, m1, none); err != nil {
		t.Fatal(err)
	}
	put(t, w.prog+"/tools/gt2game.exe", noise(900<<10))
	m2 := w.publish(Options{Version: "1.1", Notes: []string{"x"}, Previous: filepath.Join(w.srv, "download/v1.0/manifest.json")})
	for i := range m2.Files {
		if m2.Files[i].Path == "tools/gt2game.exe" {
			m2.Files[i].SHA256 = strings.Repeat("0", 64)
		}
	}
	if in.Update(ctx, m2, none) == nil {
		t.Fatal("wrong checksum accepted")
	}
	if in.Conf().Version != "1.0" || in.Has("1.1") || in.Check("1.0") != nil {
		t.Fatal("the old version was disturbed")
	}
	core.Feed = "http://127.0.0.1:1"
	if _, err := core.Latest(ctx, "stable"); !errors.Is(err, core.ErrOffline) {
		t.Fatal(err)
	}
}

func TestBeta(t *testing.T) {
	w := setup(t)
	w.publish(Options{Version: "1.0", Notes: []string{"first"}})
	put(t, w.prog+"/docs/b.txt", []byte("b"))
	w.publish(Options{Version: "1.1-beta.1", Beta: true, Notes: []string{"b"}, Previous: filepath.Join(w.srv, "download/v1.0/manifest.json")})
	put(t, w.srv+"/list.json", []byte(`[{"tag_name":"v1.1-beta.1","assets":[{"name":"manifest.json"}]},{"tag_name":"v1.0","assets":[{"name":"manifest.json"}]}]`))
	a, _ := core.Latest(ctx, "stable")
	b, err := core.Latest(ctx, "beta")
	if err != nil || a.Version != "1.0" || b.Version != "1.1-beta.1" || !core.Newer("1.1", b.Version) || !core.Newer(b.Version, "1.0") {
		t.Fatal(a, b, err)
	}
}

func TestRefuses(t *testing.T) {
	w := setup(t)
	o := Options{Program: w.prog, Launcher: w.launcher, Out: t.TempDir(), Version: "1.0", Date: "x", Notes: []string{"x"}}
	if _, err := Build(o); err == nil || !strings.Contains(err.Error(), "e-mail") {
		t.Fatal(err)
	}
	o.Contact = "mod@example.org"
	put(t, w.prog+"/data/game.iso", nil)
	if _, err := Build(o); err == nil {
		t.Fatal("a disc image got in")
	}
	for _, p := range []string{"../x", "a/../../x", `a\b`, "C:/x", "/x"} {
		m := `{"format":1,"version":"1.0","files":[{"path":` + strings.ReplaceAll(`"`+p+`"`, `\`, `\\`) + `,"release":"v1","asset":"a.gz","sha256":"` + strings.Repeat("0", 64) + `"}]}`
		if _, err := core.ParseManifest([]byte(m)); err == nil {
			t.Fatal(p)
		}
	}
}

func TestSetupResumes(t *testing.T) {
	w := setup(t)
	var zb bytes.Buffer
	z := zip.NewWriter(&zb)
	for _, n := range []string{"README.txt", "textures/simulation/_shared/a.png", "textures/simulation/_sponsors/b.png", "textures/simulation/_gpu/c.astc"} {
		f, _ := z.Create(n)
		f.Write(noise(3000))
	}
	z.Close()
	sum := sha256.Sum256(zb.Bytes())
	put(t, w.srv+"/pack.zip", zb.Bytes())
	pack := *HD
	pack.URL, pack.Size, pack.SHA256 = core.Feed+"/pack.zip", int64(zb.Len()), hex.EncodeToString(sum[:])
	m := w.publish(Options{Version: "1.0", Notes: []string{"first"}, Textures: &pack})
	in := w.install(t.TempDir())
	// Discs that pass the check cannot be made up, so the parts already read stand in for them.
	put(t, in.Path("data/simulation/disc.raw2352"), nil)
	put(t, in.Path("data/simulation/disc.json"), nil)
	put(t, in.Path("versions/1.0/x"), nil)
	os.RemoveAll(in.Path("versions"))
	put(t, in.Path("data/textures/.pack.zip"), zb.Bytes()[:4000]) // a broken download carries on
	last := 0.0
	s := &Setup{in, m}
	run := func() error {
		return (&core.Setup{In: s.in, M: s.m, Log: in.OpenLog(), Show: func(p float64, _, _ string) { last = p }}).Run(ctx)
	}
	if err := run(); err == nil || !strings.Contains(core.Explain(err), "File not found") {
		t.Fatal(err)
	}
	// Converted before, only the last step was missed.
	put(t, filepath.Join(in.Program("1.0"), "work/g1/gt4-models.tar"), nil)
	t.Setenv("FAIL", "1")
	core.Waits = []time.Duration{time.Millisecond, time.Millisecond}
	if err := run(); err == nil || !strings.Contains(core.Explain(err), "internet") {
		t.Fatal(err)
	}
	t.Setenv("FAIL", "")
	if err := run(); err != nil {
		t.Fatal(err)
	}
	if last != 1 || !in.GT4Ready() || !in.TexturesReady() || !in.Conf().Done["setup"] || in.Setting("generated_world") != "1" {
		t.Fatal(last, in.Conf())
	}
	for p, want := range map[string]bool{"_shared/a.png": true, "_sponsors/b.png": true, "_gpu": false} {
		if _, err := os.Stat(in.Path("data/textures/simulation", p)); (err == nil) != want {
			t.Fatal(p)
		}
	}
	in.Sweep(func() bool { return true }, func(int) {})
	if _, err := os.Stat(filepath.Join(in.Program("1.0"), "work")); err == nil {
		t.Fatal("leftovers")
	}
	if a, b := in.Need(m); a != 0 || b != 0 {
		t.Fatal(a, b)
	}
}

type Setup struct {
	in *core.Install
	m  *core.Manifest
}

func TestSettings(t *testing.T) {
	in, _ := core.Open(t.TempDir())
	p := in.Path("data/saves/simulation/settings.txt")
	put(t, p, []byte("# x\r\nmsaa=1\r\nunits=kmh\r\n"))
	in.SetSetting("msaa", "4")
	in.SetSetting("render_height", "1080")
	b, _ := os.ReadFile(p)
	if string(b) != "# x\r\nmsaa=4\r\nunits=kmh\r\nrender_height=1080\n" || in.Setting("msaa") != "4" {
		t.Fatalf("%q", b)
	}
	_ = time.Now
}
