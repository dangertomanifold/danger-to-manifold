package core

import (
	"archive/zip"
	"bufio"
	"context"
	"crypto/sha256"
	"encoding/hex"
	"errors"
	"fmt"
	"io"
	"os"
	"os/exec"
	"path"
	"path/filepath"
	"regexp"
	"runtime"
	"slices"
	"strconv"
	"strings"
	"sync"
	"time"
)

// Rough needs, on top of the program itself. The converter works on a full copy of the GT4 data first.
const (
	gt2Space   = int64(2) << 30
	gt4Space   = int64(25) << 30
	gt4Rest    = int64(10) << 30  // when the cars are converted already
	toolsDown  = int64(380) << 20 // Python, numpy, Pillow and the .NET SDK that the converter fetches
	packUnpack = int64(1100) << 20
)

// Hide lets the Windows side start helper programs without a black window.
var Hide = func(*exec.Cmd) {}

func (in *Install) GT2Ready() bool {
	_, a := os.Stat(in.Path("data", "simulation", "disc.raw2352"))
	_, b := os.Stat(in.Path("data", "simulation", "disc.json"))
	return a == nil && b == nil
}

func (in *Install) GT4Ready() bool {
	_, a := os.Stat(in.Path("data", "simulation", "expansions", "gt4", "catalogue.version"))
	_, b := os.Stat(in.Path("data", "modelsets", "gt4"))
	return a == nil && b == nil
}

func (in *Install) TexturesReady() bool {
	_, err := os.Stat(in.Path("data", "textures", "simulation"))
	return err == nil
}

// Need returns the free space the rest of the installation wants and what it will download.
func (in *Install) Need(m *Manifest) (space, down int64) {
	if m != nil && !in.Has(m.Version) {
		d := in.Download(m)
		space, down = m.Size()+d, d
	}
	if !in.GT2Ready() {
		space += gt2Space
	}
	if !in.GT4Ready() {
		if len(in.halfway()) > 0 {
			space += gt4Rest
		} else {
			space += gt4Space
		}
		down += toolsDown
	}
	if m != nil && m.Textures != nil && !in.TexturesReady() {
		space += m.Textures.Size + packUnpack
		down += m.Textures.Size
	}
	return
}

type part struct {
	weight, frac float64
}

// Setup builds the game: program, GT2 disc, GT4 disc and textures. Every part that is already done is skipped, so it
// carries on where it was interrupted.
type Setup struct {
	In    *Install
	M     *Manifest
	Log   *Log
	Show  func(progress float64, step, left string)
	mu    sync.Mutex
	parts [4]part
	step  string
	left  string
}

func (s *Setup) set(i int, frac float64) {
	s.mu.Lock()
	s.parts[i].frac = max(s.parts[i].frac, min(max(frac, 0), 1))
	var a, b float64
	for _, p := range s.parts {
		a, b = a+p.weight*p.frac, b+p.weight
	}
	step, left := s.step, s.left
	s.mu.Unlock()
	s.Show(a/b, step, left)
}

func (s *Setup) say(step, left string) {
	s.Log.Line("== " + step)
	s.mu.Lock()
	s.step, s.left = step, left
	s.mu.Unlock()
	s.set(0, 0)
}

func (s *Setup) Run(ctx context.Context) error {
	ctx, stop := context.WithCancel(ctx)
	defer stop()
	s.parts = [4]part{{weight: 6}, {weight: 6}, {weight: 70}, {weight: 18}}
	if s.M.Textures == nil {
		s.parts[3].weight = 0
	}
	s.say("Downloading files", "Step 1 of 4")
	if err := s.In.Add(ctx, s.M, func(f float64) { s.set(0, f) }); err != nil {
		return err
	}
	if err := s.In.Change(func(c *Conf) { c.Version = s.M.Version }); err != nil {
		return err
	}

	// The textures come down while the discs are being read. They are nice to have: if it does not work out, the
	// launcher fetches them later and nobody has to do anything about it.
	tex := make(chan error, 1)
	go func() { tex <- s.In.Textures(ctx, s.M.Textures, s.Log, func(f float64) { s.set(3, f) }) }()

	s.say("Reading the Gran Turismo 2 disc image", "Step 2 of 4")
	if err := s.gt2(ctx); err != nil {
		stop()
		<-tex
		return err
	}
	s.set(1, 1)
	s.say("Converting cars and tracks from Gran Turismo 4", "Step 3 of 4. This step takes the longest.")
	if err := s.gt4(ctx); err != nil {
		stop()
		<-tex
		return err
	}
	s.set(2, 1)
	s.say("Finishing installation", "Step 4 of 4.")
	if err := s.In.After(ctx, s.Log, func(t string) { s.say(t, "Step 4 of 4.") }); err != nil {
		if ctx.Err() != nil {
			<-tex
			return ctx.Err()
		}
		s.Log.Line("the step for the converted data is left for later: " + err.Error())
	}
	if err := <-tex; err != nil {
		if ctx.Err() != nil {
			return ctx.Err()
		}
		s.Log.Line("textures left for later: " + err.Error())
	}
	if err := s.In.Check(s.M.Version); err != nil {
		return err
	}
	if s.In.SpareMissing(s.M.Version) {
		s.Log.Line("warning: the spare copy of the launcher is missing, probably blocked by an antivirus")
	}
	if !s.In.GT2Ready() || !s.In.GT4Ready() {
		return errors.New("some files are missing after reading the disc images")
	}
	s.set(3, 1)
	return s.In.Change(func(c *Conf) { c.Done["setup"] = true })
}

// run starts a helper program, writes all it says to the log and hands every line over.
func (s *Setup) run(ctx context.Context, dir string, line func(string), name string, args ...string) error {
	s.Log.Line("> " + name + " " + strings.Join(args, " "))
	c := exec.CommandContext(ctx, name, args...)
	c.Dir = dir
	Hide(c)
	c.WaitDelay = 10 * time.Second
	r, w, err := os.Pipe()
	if err != nil {
		return err
	}
	c.Stdout, c.Stderr = w, w
	if err := c.Start(); err != nil {
		r.Close()
		w.Close()
		return err
	}
	w.Close()
	done := make(chan struct{})
	go func() {
		b := bufio.NewReaderSize(r, 1<<16)
		for {
			t, err := b.ReadString('\n')
			if t = strings.TrimSpace(t); t != "" {
				s.Log.Line("  " + t)
				line(t)
			}
			if err != nil {
				break
			}
		}
		close(done)
	}()
	err = c.Wait()
	select {
	case <-done:
	case <-time.After(5 * time.Second): // something left running still holds the pipe
	}
	r.Close()
	if ctx.Err() != nil {
		return ctx.Err()
	}
	return err
}

func (s *Setup) tool(name string) string {
	if runtime.GOOS == "windows" {
		name += ".exe"
	}
	return filepath.Join(s.In.Program(s.M.Version), "tools", name)
}

func (s *Setup) gt2(ctx context.Context) error {
	if s.In.GT2Ready() {
		return nil
	}
	disc := s.In.Conf().Discs[0]
	if _, err := CheckDisc(0, disc); err != nil {
		return err
	}
	if err := os.MkdirAll(s.In.Data(), 0o755); err != nil {
		return err
	}
	why := ""
	err := s.run(ctx, s.In.Root, func(l string) {
		if q := strings.Fields(l); len(q) > 1 && q[0] == "progress" {
			if f, err := strconv.ParseFloat(q[1], 64); err == nil {
				s.set(1, f)
			}
			return
		}
		why = l
	}, s.tool("gt2install"), "prepare", "--game="+disc, "--data-root="+s.In.Data())
	if err != nil {
		if ctx.Err() != nil {
			return err
		}
		return fmt.Errorf("Gran Turismo 2 could not be read (%v). %s", err, why)
	}
	return nil
}

// shell is Windows' own PowerShell, not whatever else is on the PATH.
func shell() string {
	p := filepath.Join(os.Getenv("SystemRoot"), "System32", "WindowsPowerShell", "v1.0", "powershell.exe")
	if _, err := os.Stat(p); err == nil && runtime.GOOS == "windows" {
		return p
	}
	return "powershell.exe"
}

// stage is one part of the Gran Turismo 4 step. The converter names each part when it starts. Most parts keep quiet
// until they are done, so what they have finished is counted in their folder.
type stage struct {
	text     string // in a line of the converter; the part begins there
	from, to float64
	say      string // for the player, "" keeps what is there
	dir      string // one entry for every finished thing, inside the converter's folder
	what     string
	all      int // how many there will be, 0 for the number of car models
}

var (
	reCount = regexp.MustCompile(`^(Converted|GT4 bundle:|GT4 install:) (\d+)/(\d+)`)
	reCars  = regexp.MustCompile(`^Converting (\d+) models`)
	stages  = []stage{
		{"Downloading python", 0, .02, "Downloading the converter", "", "", 0},
		{"Python ready", .03, .1, "Copying data from the Gran Turismo 4 disc image", "", "", 0},
		{"GT4 disc extraction", .1, .12, "Comparing the car lists of both games", "", "", 0},
		{"Converting ", .12, .42, "Converting cars", "", "cars", 0},
		{"build_gt4_materials.py", .42, .47, "Converting windows and lights", "alignment/rows", "cars", 0},
		{"build_gt4_native.py", .47, .8, "Converting car bodies, colours and interiors", "native/rows", "cars", 0},
		{"gt4specdbexport", .8, .81, "Converting engine sounds and music", "", "", 0},
		{"build_gt4_showroom.py", .81, .82, "Converting wheels", "", "", 0},
		{"Exporting GT4 circuits", .83, .93, "Converting tracks", "modelsets/gt4/gt4-tracks.preparing/tracks", "tracks", 81},
		{"GT4 expansion prepared", .93, .96, "Checking the converted files", "", "files", 0},
		{"GT4 bundle verified", .97, .99, "Copying cars and tracks to the game folder", "", "", 0},
		{"GT4 files checked", .97, .99, "Copying cars and tracks to the game folder", "", "files", 0},
		{"GT4 INSTALLATION COMPLETE", 1, 1, "", "", "", 0},
	}
)

const (
	third  = "Step 3 of 4."
	slower = "This step takes the longest. Antivirus scanning can slow it down."
)

// follow turns what the converter says and writes into progress. Its folder is known only while it converts.
type follow struct {
	s    *Setup
	dir  string
	mu   sync.Mutex
	at   int // the stage, -1 before the first
	cars int
}

func (f *follow) line(l string) {
	f.mu.Lock()
	defer f.mu.Unlock()
	if m := reCars.FindStringSubmatch(l); m != nil {
		f.cars, _ = strconv.Atoi(m[1])
	}
	if m := reCount.FindStringSubmatch(l); m != nil {
		a, _ := strconv.Atoi(m[2])
		b, _ := strconv.Atoi(m[3])
		if m[1] == "Converted" {
			f.cars = b
		}
		f.count(a, b)
		return
	}
	for i := f.at + 1; i < len(stages); i++ {
		q := stages[i]
		if strings.HasPrefix(l, q.text) || (strings.HasPrefix(l, "Running:") && strings.Contains(l, q.text)) {
			f.at = i
			if q.say != "" {
				f.s.say(q.say, third+" "+slower)
			}
			f.s.set(2, q.from)
			return
		}
	}
}

func (f *follow) count(a, b int) {
	if f.at < 0 || a <= 0 || b <= 0 {
		return
	}
	q := stages[f.at]
	a = min(a, b)
	if q.what != "" {
		f.s.mu.Lock()
		f.s.left = fmt.Sprintf("%s %s: %d of %d. %s", third, strings.ToUpper(q.what[:1])+q.what[1:], a, b, slower)
		f.s.mu.Unlock()
	}
	f.s.set(2, q.from+(q.to-q.from)*float64(a)/float64(b))
}

// look counts what the current part has written so far.
func (f *follow) look() {
	f.mu.Lock()
	defer f.mu.Unlock()
	if f.at < 0 || f.dir == "" || stages[f.at].dir == "" {
		return
	}
	q := stages[f.at]
	all := q.all
	if all == 0 {
		all = f.cars
	}
	d, err := os.Open(filepath.Join(f.dir, filepath.FromSlash(q.dir)))
	if err != nil {
		return
	}
	defer d.Close()
	names, _ := d.Readdirnames(-1)
	f.count(len(names), all)
}

// halfway lists the converter's folders that it can carry on with, the newest last. The converter decides for good.
func (in *Install) halfway() (out []string) {
	l, _ := filepath.Glob(in.Path("versions", "*", "work", "g*"))
	for _, p := range l {
		for _, f := range []string{"RESUME.json", "READY.json", "modelsets/gt4/provenance.json"} {
			if _, err := os.Stat(filepath.Join(p, filepath.FromSlash(f))); err == nil {
				out = append(out, p)
				break
			}
		}
	}
	slices.SortStableFunc(out, func(a, b string) int {
		x, _ := os.Stat(a)
		y, _ := os.Stat(b)
		if x == nil || y == nil {
			return 0
		}
		return x.ModTime().Compare(y.ModTime())
	})
	return
}

// carryOn brings an interrupted conversion to this version's work folder and returns the output name to give to
// the converter, "" when there is none.
func (s *Setup) carryOn(work string) string {
	l := s.In.halfway()
	if len(l) == 0 {
		return ""
	}
	from := l[len(l)-1]
	to := filepath.Join(work, filepath.Base(from))
	if from != to {
		var err error
		for i := 0; i < 5; i++ { // a scanner may hold a file for a moment
			if err = os.Rename(from, to); err == nil {
				break
			}
			time.Sleep(time.Duration(i+1) * 300 * time.Millisecond)
		}
		if err != nil {
			s.Log.Line("cannot carry on with " + from + ": " + err.Error())
			return ""
		}
	}
	if q, _ := filepath.Glob(filepath.Join(to, "*.partial")); len(q) > 0 {
		for _, p := range q {
			os.Remove(p)
		}
	}
	return strings.TrimSuffix(to, ".preparing")
}

func (s *Setup) gt4(ctx context.Context) error {
	err := s.convert(ctx, true)
	if err != nil && ctx.Err() == nil && errors.Is(err, errStale) {
		err = s.convert(ctx, false)
	}
	for _, d := range Waits {
		if ctx.Err() != nil || !errors.Is(err, errNoNet) {
			break
		}
		s.say("No internet connection. The installer will try again", third)
		if err := pause(ctx, d); err != nil {
			return err
		}
		s.say("Converting cars and tracks from Gran Turismo 4", "Step 3 of 4. This step takes the longest.")
		err = s.convert(ctx, true)
	}
	return err
}

// clear deletes old conversions, which takes minutes, and shows how far it is.
func (s *Setup) clear(ctx context.Context, old []string) {
	if len(old) == 0 {
		return
	}
	s.say("Deleting files from an unfinished conversion", third)
	n := 0
	var mu sync.Mutex
	for _, p := range old {
		clearOut(p, func() bool { return ctx.Err() == nil }, func(k int) {
			mu.Lock()
			n += k
			t := fmt.Sprintf("%s Files deleted: %d.", third, n)
			mu.Unlock()
			s.mu.Lock()
			s.left = t
			s.mu.Unlock()
			s.set(2, 0)
		})
	}
}

var errStale = errors.New("the interrupted conversion cannot be used")

func (s *Setup) convert(ctx context.Context, resume bool) error {
	if s.In.GT4Ready() {
		return nil
	}
	prog := s.In.Program(s.M.Version)
	work := filepath.Join(prog, "work")
	bundle, out := "", ""
	// Also what a different version left behind: an installation can be carried on with a newer installer.
	works := s.In.Path("versions", "*", "work")
	if l, _ := filepath.Glob(filepath.Join(works, "*", "gt4-models.tar")); len(l) > 0 {
		bundle = l[len(l)-1] // converted before, only the last step was missed
	}
	args := []string{"-NoProfile", "-NonInteractive", "-STA", "-ExecutionPolicy", "Bypass", "-File",
		filepath.Join(prog, "scripts", "import-gt4-models.ps1"), "-WithTracks", "-Target", "PC", "-Runtime", s.In.Data(), "-ToolsRoot", s.In.Path("converter")}
	if bundle != "" {
		args = append(args, "-Bundle", bundle)
	} else {
		disc := s.In.Conf().Discs[1]
		if _, err := CheckDisc(1, disc); err != nil {
			return err
		}
		if err := os.MkdirAll(work, 0o755); err != nil {
			return err
		}
		if resume {
			out = s.carryOn(work)
		}
		// What else an interrupted try left behind only takes up space.
		if l, _ := filepath.Glob(filepath.Join(works, "g*")); len(l) > 0 {
			var old []string
			for _, p := range l {
				if !strings.HasSuffix(p, "gt4-tools") && (out == "" || strings.TrimSuffix(p, ".preparing") != out) {
					old = append(old, p)
				}
			}
			s.clear(ctx, old)
		}
		if out == "" {
			resume = false
			out = filepath.Join(work, "g"+strconv.FormatInt(time.Now().Unix()%1e6, 10))
		}
		args = append(args, "-Iso", disc, "-Simulation", s.In.Path("data", "simulation"),
			"-Output", out)
	}
	why, stale, net := "", false, false
	f := &follow{s: s, at: -1}
	if out != "" {
		f.dir = out + ".preparing"
	}
	done := make(chan struct{})
	defer close(done)
	go func() {
		t := time.NewTicker(2 * time.Second)
		defer t.Stop()
		for {
			select {
			case <-done:
				return
			case <-t.C:
				f.look()
			}
		}
	}()
	err := s.run(ctx, prog, func(l string) {
		f.line(l)
		if resume && strings.Contains(l, "choose a new directory") {
			stale = true
		}
		if offline(l) {
			net = true
		}
		if strings.Contains(l, "failed") || strings.Contains(l, "Error") || strings.Contains(l, "error") {
			why = l
		}
	}, shell(), args...)
	if err != nil {
		if ctx.Err() != nil {
			return err
		}
		if stale {
			return errStale
		}
		if net {
			return fmt.Errorf("%w (%v). %s", errNoNet, err, why)
		}
		return fmt.Errorf("Gran Turismo 4 could not be prepared (%v). %s", err, why)
	}
	if !s.In.GT4Ready() {
		return errors.New("the Gran Turismo 4 cars are missing after conversion")
	}
	return nil // Sweep deletes the work folders later, behind the launcher
}

// Textures downloads the HD pack, resuming a broken download, checks it and unpacks what a PC needs.
func (in *Install) Textures(ctx context.Context, p *Pack, log *Log, progress func(float64)) error {
	if p == nil || in.TexturesReady() {
		progress(1)
		return nil
	}
	dir := in.Path("data", "textures")
	if err := os.MkdirAll(dir, 0o755); err != nil {
		return err
	}
	zipPath := filepath.Join(dir, ".pack.zip")
	var err error
	for try := 0; try < 4; try++ {
		if try > 0 {
			log.Line("textures: " + err.Error())
			select {
			case <-ctx.Done():
			case <-time.After(time.Duration(try*3) * time.Second):
			}
		}
		if ctx.Err() != nil {
			return ctx.Err()
		}
		if err = resume(ctx, p, zipPath, func(n int64) { progress(.85 * float64(n) / float64(p.Size)) }); err == nil {
			break
		}
	}
	if err != nil {
		return err
	}
	stage := filepath.Join(dir, ".new")
	if err := os.RemoveAll(stage); err != nil {
		return err
	}
	defer os.RemoveAll(stage)
	z, err := zip.OpenReader(zipPath)
	if err != nil {
		return err
	}
	for i, e := range z.File {
		if err = ctx.Err(); err != nil {
			break
		}
		name, ok := strings.CutPrefix(e.Name, p.Prefix)
		if !ok || strings.HasSuffix(name, "/") || skipped(name, p.Skip) {
			continue
		}
		if !filepath.IsLocal(filepath.FromSlash(name)) || strings.ContainsAny(name, `\:`) || (path.Ext(name) != ".png" && path.Ext(name) != ".astc") {
			err = errors.New("unexpected file in the texture pack: " + e.Name)
			break
		}
		if err = unzip(e, filepath.Join(stage, filepath.FromSlash(name))); err != nil {
			break
		}
		if i%200 == 0 {
			progress(.85 + .15*float64(i)/float64(len(z.File)))
		}
	}
	z.Close()
	if err != nil {
		return err
	}
	if err := os.Rename(stage, filepath.Join(dir, "simulation")); err != nil {
		return err
	}
	os.Remove(zipPath)
	progress(1)
	return in.SetSetting("generated_world", "1")
}

func skipped(name string, skip []string) bool {
	for _, s := range skip {
		if strings.HasPrefix(name, s+"/") {
			return true
		}
	}
	return false
}

func resume(ctx context.Context, p *Pack, to string, progress func(int64)) error {
	f, err := os.OpenFile(to, os.O_CREATE|os.O_RDWR, 0o644)
	if err != nil {
		return err
	}
	defer f.Close()
	at, err := f.Seek(0, io.SeekEnd)
	if err != nil {
		return err
	}
	if at > p.Size {
		at = 0
	}
	if at < p.Size {
		r, err := get(ctx, p.URL, at)
		if err != nil {
			return err
		}
		defer r.Body.Close()
		if r.StatusCode != 206 {
			at = 0
		}
		if err := f.Truncate(at); err != nil {
			return err
		}
		if _, err := f.Seek(at, io.SeekStart); err != nil {
			return err
		}
		base := at
		if _, err := io.Copy(f, &counter{r: io.LimitReader(r.Body, p.Size-at+1), f: func(n int64) { progress(base + n) }}); err != nil {
			if ctx.Err() != nil {
				return ctx.Err()
			}
			return err
		}
	}
	if _, err := f.Seek(0, io.SeekStart); err != nil {
		return err
	}
	h := sha256.New()
	n, err := io.Copy(h, f)
	if err != nil {
		return err
	}
	if n < p.Size {
		return errors.New("the texture download was interrupted")
	}
	if hex.EncodeToString(h.Sum(nil)) != p.SHA256 {
		f.Truncate(0)
		return errors.New("the texture pack was not downloaded completely")
	}
	return nil
}

// Explain turns an error into a sentence for the player.
func Explain(err error) string {
	var r Refused
	t := strings.ToLower(err.Error())
	switch {
	case errors.As(err, &r):
		return r.Text
	case errors.Is(err, ErrNoSpace), strings.Contains(t, "no space left"), strings.Contains(t, "not enough space"), strings.Contains(t, "disk is full"), strings.Contains(t, "winerror 112"):
		return "The drive is full. Free up some space, then press Try again."
	case Guarded(err):
		return "Your antivirus blocked a file of this mod. Open your antivirus and check its history to see which file it was. Then press Try again. If the error returns, press Report a bug."
	case errors.Is(err, errNoNet):
		return "The converter for Gran Turismo 4 could not be downloaded. Check your internet connection. If you use a VPN, check that it is connected, then press Try again."
	case strings.Contains(t, "gran turismo 2 could not"):
		return "The Gran Turismo 2 disc image could not be read completely. Make a new copy from your disc, or choose another file."
	case strings.Contains(t, "gran turismo 4 could not"):
		return "The Gran Turismo 4 cars and tracks could not be converted. Press Try again. If the error returns, press Report a bug."
	case errors.Is(err, ErrOffline):
		return "The download server is not responding. Check your internet connection. If you use a VPN, check that it is connected, then press Try again."
	case errors.Is(err, os.ErrPermission), strings.Contains(t, "access is denied"), strings.Contains(t, "used by another process"):
		return "The installer could not write a file. Close the game, check that your antivirus is not blocking Danger to Manifold, then press Try again."
	}
	return "Error: " + err.Error()
}

var ErrNoSpace = errors.New("not enough free space")
