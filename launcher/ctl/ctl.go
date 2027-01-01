// Package ctl connects the screens with the work. It knows nothing about Windows: that part comes in as a Host.
package ctl

import (
	"context"
	"dtm/lang"
	"errors"
	"fmt"
	"math"
	"os"
	"path/filepath"
	"runtime"
	"strconv"
	"strings"
	"sync"
	"time"

	"dtm/app"
	"dtm/core"
	"dtm/ui"
)

type Host interface {
	Tongue() string                                   // the language of Windows, "pl" or "en"
	PickFile(title, name, pattern, dir string) string // "" when cancelled
	PickFolder(title, dir string) string
	Open(path string)                                                           // in Explorer or the default program, also a web or mailto address
	Reveal(path string)                                                         // the folder, with this file picked
	Copy(text string)                                                           // to the clipboard
	About(r *core.Report)                                                       // Windows, graphics card and the like
	Free(path string) int64                                                     // free bytes on that drive
	SearchDirs() []string                                                       // where discs usually are, best first
	Folder(need int64) string                                                   // a good place to install
	Remember(root string)                                                       // so that Setup finds a broken installation again
	Finish(root string) error                                                   // shortcuts and the entry in Windows settings
	Uninstall(root string) error                                                // asks the player, in a program of its own
	Guard(on bool)                                                              // no sleep, and helpers end with this program
	Slow(path string) string                                                    // "a hard disk" or the like when that drive is a slow one, else empty
	Moved() (uint64, bool)                                                      // bytes read and written so far by this program and all it started, ended ones too
	Watch(ctx context.Context, root string, wrote func(name string, lost bool)) // tells every file that appears
	Helpers() []Helper                                                          // the programs that this one started, and those that they started
	Launch(exe, dir string, args, env []string, out *os.File) (wait func() error, err error)
	Show(bool)
	Minimize()
	Quit()
	Redraw()
}

// Helper is a running helper program: what it has used since its start.
type Helper struct {
	ID   uint32
	Name string
	CPU  time.Duration
	IO   uint64 // bytes read and written
}

type Ctl struct {
	Host Host
	Self string // this program's own file

	mu    sync.Mutex
	s     app.State
	hits  []ui.Hit
	in    *core.Install
	m     *core.Manifest // the newest one known
	stop  context.CancelFunc
	copy  []core.Copy
	toast int
	leave time.Time
	asked string     // the version that was recommended already
	seen  time.Time  // when the last look for updates began
	from  app.Screen // where About was opened
	came  app.Screen // where the report page was opened
	setup bool
}

func New(h Host, self, remembered string) *Ctl {
	c := &Ctl{Host: h, Self: self}
	c.s.Discs = [2]app.Disc{
		{Name: "Gran Turismo 2", Need: "Simulation disc, USA v1.2. Files: BIN and CUE", Note: "Searching this PC…"},
		{Name: "Gran Turismo 4", Need: "USA v1.01. File: ISO", Note: "Searching this PC…"}}
	root := filepath.Dir(self)
	if !core.IsInstall(root) {
		root = remembered
	}
	if root != "" && core.IsInstall(root) {
		if in, err := core.Open(root); err == nil {
			c.in = in
			c.tongue()
			if in.Conf().Done["setup"] {
				c.home()
				return c
			}
		}
	}
	c.begin()
	return c
}

// change edits the state safely and asks for a redraw.
func (c *Ctl) change(f func(s *app.State)) {
	c.mu.Lock()
	f(&c.s)
	c.mu.Unlock()
	c.Host.Redraw()
}

func (c *Ctl) Draw(cv *ui.Canvas, w, h int) {
	c.mu.Lock()
	defer c.mu.Unlock()
	cv.Begin(w, h)
	c.s.Draw(cv)
	c.hits = append(c.hits[:0], cv.Hits...)
	if c.s.Focus != "" && !c.has(c.s.Focus) {
		c.s.Focus = ""
	}
}

func (c *Ctl) has(id string) bool {
	for _, h := range c.hits {
		if h.ID == id {
			return true
		}
	}
	return false
}

func (c *Ctl) At(x, y float64) string {
	c.mu.Lock()
	defer c.mu.Unlock()
	for i := len(c.hits) - 1; i >= 0; i-- {
		if h := c.hits[i]; x >= h.X && x < h.X+h.W && y >= h.Y && y < h.Y+h.H {
			return h.ID
		}
	}
	return ""
}

func (c *Ctl) Hover(id string) {
	c.mu.Lock()
	same := c.s.Hover == id
	c.s.Hover = id
	if id != "" {
		c.s.Focus = ""
	}
	c.mu.Unlock()
	if !same {
		c.Host.Redraw()
	}
}

func (c *Ctl) say(t string) {
	c.mu.Lock()
	c.toast++
	n := c.toast
	c.s.Toast = t
	c.mu.Unlock()
	c.Host.Redraw()
	time.AfterFunc(4*time.Second, func() {
		c.mu.Lock()
		if c.toast == n {
			c.s.Toast = ""
		}
		c.mu.Unlock()
		c.Host.Redraw()
	})
}

// ---- keyboard and pad

func (c *Ctl) Move(dx, dy int) {
	c.mu.Lock()
	var from *ui.Hit
	cur := c.s.Focus
	if cur == "" {
		cur = c.s.Hover
	}
	var list []ui.Hit
	for _, h := range c.hits {
		if h.ID == "min" || h.ID == "close" {
			continue
		}
		list = append(list, h)
		if h.ID == cur {
			from = &list[len(list)-1]
			f := *from
			from = &f
		}
	}
	if len(list) > 0 {
		c.s.Hover = ""
		if from == nil {
			c.s.Focus = first(list)
		} else {
			best := math.Inf(1)
			x, y := from.X+from.W/2, from.Y+from.H/2
			for _, h := range list {
				u, v := h.X+h.W/2-x, h.Y+h.H/2-y
				along, side := u*float64(dx)+v*float64(dy), math.Abs(u*float64(dy))+math.Abs(v*float64(dx))
				if h.ID == from.ID || along <= 1 {
					continue
				}
				if d := along + 2*side; d < best {
					best, c.s.Focus = d, h.ID
				}
			}
			if c.s.Focus == "" {
				c.s.Focus = from.ID
			}
		}
	}
	c.mu.Unlock()
	c.Host.Redraw()
}

func first(list []ui.Hit) string {
	for _, want := range []string{"play", "next", "install", "go", "retry", "mail"} {
		for _, h := range list {
			if h.ID == want {
				return want
			}
		}
	}
	return list[0].ID
}

func (c *Ctl) Tab(back bool) {
	c.mu.Lock()
	var ids []string
	at := -1
	for _, h := range c.hits {
		if h.ID == "min" || h.ID == "close" {
			continue
		}
		if h.ID == c.s.Focus {
			at = len(ids)
		}
		ids = append(ids, h.ID)
	}
	if n := len(ids); n > 0 {
		if back {
			at = (max(at, 0) + n - 1) % n
		} else {
			at = (at + 1) % n
		}
		c.s.Focus, c.s.Hover = ids[at], ""
	}
	c.mu.Unlock()
	c.Host.Redraw()
}

func (c *Ctl) Enter() {
	c.mu.Lock()
	id := c.s.Focus
	if id == "" {
		id = c.s.Hover
	}
	if id == "" || !c.has(id) {
		id = ""
		if len(c.hits) > 0 {
			c.s.Focus = first(c.hits)
		}
	}
	c.mu.Unlock()
	if id != "" {
		c.Click(id)
	} else {
		c.Host.Redraw()
	}
}

func (c *Ctl) Back() {
	c.mu.Lock()
	ok := c.has("back") || c.s.Screen == app.Ask
	c.mu.Unlock()
	if ok {
		c.Click("back")
	}
}

// ---- clicks

func (c *Ctl) Click(id string) {
	c.mu.Lock()
	scr, busy, running := c.s.Screen, c.s.Busy, c.s.Running
	c.mu.Unlock()
	kind, arg, _ := strings.Cut(id, ":")
	switch kind {
	case "min":
		c.Host.Minimize()
	case "close":
		c.Close()
	case "back":
		c.change(func(s *app.State) {
			switch {
			case s.Screen == app.About:
				s.Screen = c.from
			case s.Screen == app.Report:
				s.Screen = c.came
			case s.Screen == app.Notice:
				s.Screen = app.Place
			case s.Screen == app.Place:
				s.Screen = app.Discs
			default:
				s.Screen = app.Home
			}
			s.Focus, s.Hover = "", ""
		})
	case "about":
		c.change(func(s *app.State) {
			c.from, s.Installed = s.Screen, s.Screen == app.Home
			s.Screen, s.Focus, s.Hover = app.About, "", ""
		})
	case "uninstall":
		if c.in != nil && c.Host.Uninstall(c.in.Root) == nil {
			c.Close()
		}
	case "versions", "saves", "graphics", "news":
		to := map[string]app.Screen{"versions": app.Versions, "saves": app.Saves, "graphics": app.Graphics, "news": app.News}[kind]
		c.refresh()
		c.change(func(s *app.State) { s.Screen, s.Focus, s.Hover = to, "", "" })
	case "disc0", "disc1":
		c.pick(int(kind[4] - '0'))
	case "lang":
		c.language(arg)
	case "own":
		c.change(func(s *app.State) { s.Owned = !s.Owned })
	case "next":
		c.change(func(s *app.State) { s.Screen, s.Focus, s.Hover = app.Place, "", "" })
		c.place()
	case "folder":
		if d := c.Host.PickFolder("Choose the install folder for Danger to Manifold", c.s.Folder); d != "" {
			if !strings.EqualFold(filepath.Base(d), "Danger to Manifold") && !core.IsInstall(d) {
				d = filepath.Join(d, "Danger to Manifold")
			}
			c.change(func(s *app.State) { s.Folder = d })
			c.place()
		}
	case "install":
		c.change(func(s *app.State) { s.Screen, s.Focus, s.Hover = app.Notice, "go", "" })
	case "go":
		c.install()
	case "report":
		c.change(func(s *app.State) {
			c.came, s.Screen, s.Focus, s.Hover, s.Toast = s.Screen, app.Report, "", "", ""
			if c.came == app.Failed {
				s.Topic = 3
			}
		})
	case "topic":
		c.change(func(s *app.State) { s.Topic = int(arg[0]-'0') % len(app.Topics) })
	case "mail", "issue", "seereport", "showreport":
		c.report(kind)
	case "copymail":
		c.mu.Lock()
		to := c.s.Email
		c.mu.Unlock()
		c.Host.Copy(to)
		c.say("Address copied.")
	case "discs":
		c.change(func(s *app.State) { s.Screen, s.Focus, s.Hover, s.Err = app.Discs, "", "", "" })
	case "release":
		c.Host.Open(core.Repo + "/releases")
	case "security":
		c.Host.Open("windowsdefender://threat/")
	case "retry":
		c.work()
	case "log":
		if c.in != nil {
			c.Host.Open(c.in.LogPath())
		}
	case "home":
		c.home()
	case "play":
		if busy {
			c.say("Wait until the update is finished.")
		} else if !running {
			if scr == app.Done {
				c.home()
				if c.in.Unfinished() {
					return
				}
			}
			if c.recommend() {
				return
			}
			c.play()
		}
	case "playnow":
		c.change(func(s *app.State) { s.Screen, s.Focus, s.Hover = app.Home, "play", "" })
		if !busy && !running {
			c.play()
		}
	case "check":
		c.mu.Lock()
		on := c.s.Checking
		c.mu.Unlock()
		if !busy && !on {
			c.seek()
		}
	case "update":
		if scr == app.Ask {
			c.change(func(s *app.State) { s.Screen, s.Focus, s.Hover = app.Home, "play", "" })
		}
		if !busy {
			c.update(c.m)
		}
	case "use":
		if !busy {
			c.act(func() (string, error) { return "Play now starts version " + arg + ".", c.in.Select(arg) })
		}
	case "get":
		if !busy {
			c.get(arg)
		}
	case "channel":
		if !busy {
			c.act(func() (string, error) {
				err := c.in.Change(func(q *core.Conf) {
					if q.Channel == "beta" {
						q.Channel = "stable"
					} else {
						q.Channel = "beta"
					}
				})
				go c.look()
				return "", err
			})
		}
	case "backup":
		c.act(func() (string, error) { _, err := c.in.Backup("manual backup"); return "Backup created.", err })
	case "restore":
		if n, err := strconv.Atoi(arg); err == nil && n < len(c.copy) {
			q := c.copy[n]
			c.act(func() (string, error) {
				err := c.in.Restore(q)
				lang.Save(c.in.Saves(), lang.Get()) // the choice of today, not the one in the backup
				return "Backup restored. Your previous saves were added to the list.", err
			})
		}
	case "savefolder":
		os.MkdirAll(c.in.Saves(), 0o755)
		c.Host.Open(c.in.Saves())
	case "opt":
		c.option(arg)
	}
}

// act does a quick job off the window's thread and tells how it went.
func (c *Ctl) act(f func() (string, error)) {
	c.change(func(s *app.State) { s.Busy, s.Progress = true, 0 })
	go func() {
		t, err := f()
		if errors.Is(err, core.ErrNoSaves) {
			t, err = "No saves found.", nil
		}
		c.change(func(s *app.State) { s.Busy = false })
		c.refresh()
		if err != nil {
			t = core.Explain(err)
		}
		if t != "" {
			c.say(t)
		}
	}()
}

// Close asks once more when something is still being done.
func (c *Ctl) Close() {
	c.mu.Lock()
	busy, scr, ask := c.s.Busy, c.s.Screen, time.Since(c.leave) > 4*time.Second
	c.leave = time.Now()
	stop := c.stop
	c.mu.Unlock()
	if (busy || scr == app.Working) && ask {
		if scr == app.Working {
			c.say("Installation is in progress. Close the window again to stop. It will continue from this point next time.")
		} else {
			c.say("An operation is in progress. Close the window again to stop it.")
		}
		return
	}
	if stop != nil {
		stop()
	}
	c.Host.Quit()
}

// ---- installer

func (c *Ctl) begin() {
	c.setup = true
	if c.in == nil {
		lang.Set(c.Host.Tongue())
	} else if _, ok := lang.Load(c.in.Saves()); !ok {
		lang.Set(c.Host.Tongue())
	}
	c.s.Screen = app.Discs
	need, _ := (&core.Install{Root: os.TempDir()}).Need(nil)
	c.s.Folder = c.Host.Folder(need)
	if c.in != nil { // an installation that was interrupted
		q := c.in.Conf()
		c.s.Folder, c.s.Owned = c.in.Root, q.Owned != ""
		for i, p := range q.Discs {
			if p != "" {
				c.check(i, p)
			}
		}
	}
	go func() {
		core.FindDiscs(c.Host.SearchDirs(), 25*time.Second, func(i int, p string) {
			c.change(func(s *app.State) {
				if s.Discs[i].State == "" {
					s.Discs[i].State, s.Discs[i].Path = "ok", p
				}
			})
		})
		c.change(func(s *app.State) {
			for i := range s.Discs {
				if s.Discs[i].State == "" {
					s.Discs[i].Note = "Not found. Choose the file."
				}
			}
		})
	}()
	go c.manifest()
}

func (c *Ctl) manifest() error {
	ctx, stop := context.WithTimeout(context.Background(), time.Minute)
	defer stop()
	m, err := core.Latest(ctx, "stable")
	if err == nil {
		c.mu.Lock()
		c.m, c.s.Email = m, m.Contact
		c.mu.Unlock()
	}
	c.place()
	return err
}

func (c *Ctl) check(i int, p string) {
	c.change(func(s *app.State) { s.Discs[i].State, s.Discs[i].Path = "checking", p })
	go func() {
		q, err := core.CheckDisc(i, p)
		c.change(func(s *app.State) {
			if err != nil {
				s.Discs[i].State, s.Discs[i].Note = "bad", core.Explain(err)
			} else {
				s.Discs[i].State, s.Discs[i].Path = "ok", q
			}
		})
	}()
}

func (c *Ctl) pick(i int) {
	c.mu.Lock()
	dir := filepath.Dir(c.s.Discs[i].Path)
	c.mu.Unlock()
	if dir == "." {
		dir = ""
	}
	p := ""
	if i == 0 {
		p = c.Host.PickFile("Choose your Gran Turismo 2 Simulation disc image", "Gran Turismo 2 (BIN, CUE)", "*.bin;*.cue;*.img;*.iso", dir)
	} else {
		p = c.Host.PickFile("Choose your Gran Turismo 4 disc image", "Gran Turismo 4 (ISO)", "*.iso;*.bin", dir)
	}
	if p != "" {
		c.check(i, p)
	}
}

// language changes everything at once and keeps the choice where the game looks for it, too.
func (c *Ctl) language(l string) {
	lang.Set(l)
	if c.in != nil {
		if err := lang.Save(c.in.Saves(), l); err != nil {
			c.say(core.Explain(err))
		}
	}
	c.refresh() // what is new in a version is kept in both languages
	c.Host.Redraw()
}

// tongue reads the choice again: the game may have changed it.
func (c *Ctl) tongue() {
	if c.in != nil {
		if l, ok := lang.Load(c.in.Saves()); ok {
			lang.Set(l)
		}
	}
}

func size(n int64) string {
	g := float64(n) / (1 << 30)
	switch {
	case n <= 0:
		return "0 MB"
	case g >= 10:
		return fmt.Sprintf("%.0f GB", math.Ceil(g))
	case g >= 1:
		return fmt.Sprintf("%.1f GB", g)
	}
	return fmt.Sprintf("%.0f MB", math.Ceil(float64(n)/(1<<20)))
}

// place works out the numbers on the folder page.
func (c *Ctl) place() {
	c.mu.Lock()
	root, m := c.s.Folder, c.m
	c.mu.Unlock()
	need, down := (&core.Install{Root: root}).Need(m)
	free, slow := c.Host.Free(root), c.Host.Slow(root)
	msg := ""
	switch {
	case len(root) > 90:
		msg = "This path is too long. Choose a folder with a shorter path."
	case strings.HasPrefix(root, `\\`):
		msg = "Network folders are not supported. Choose a folder on this PC."
	case free < 0:
		msg = "This drive cannot be used. Choose another one."
	case free < need:
		msg = "Not enough free space. Free up " + size(need-free) + " or choose another drive."
	}
	c.change(func(s *app.State) {
		s.NeedStr, s.Free, s.Down, s.Err, s.Slow = size(need), size(free), size(down), msg, slow
		if m == nil {
			s.NeedStr, s.Down = "about 30 GB", "about 2 GB"
		}
	})
}

func (c *Ctl) install() {
	c.mu.Lock()
	root, discs := c.s.Folder, [2]string{c.s.Discs[0].Path, c.s.Discs[1].Path}
	c.mu.Unlock()
	in, err := core.Open(root)
	if err == nil {
		err = in.Change(func(q *core.Conf) {
			q.Discs = discs
			if q.Owned == "" {
				q.Owned = time.Now().Format("2006-01-02 15:04")
			}
		})
	}
	if err == nil {
		err = CopySelf(c.Self, filepath.Join(root, core.LauncherFile))
	}
	if err != nil {
		c.change(func(s *app.State) {
			s.Screen, s.Err = app.Place, "No permission to write to this folder. Choose another one."
		})
		return
	}
	c.in = in
	lang.Save(in.Saves(), lang.Get())
	c.Host.Remember(root)
	c.work()
}

func (c *Ctl) work() {
	ctx, stop := context.WithCancel(context.Background())
	c.mu.Lock()
	c.stop = stop
	c.s.Screen, c.s.Progress, c.s.Step, c.s.Left, c.s.Card, c.s.Focus, c.s.Hover, c.s.Err = app.Working, 0, "Preparing", "", 0, "", "", ""
	c.s.Ran, c.s.Quiet, c.s.Pulse = 0, 0, nil
	c.s.Files, c.s.Made, c.s.Over, c.s.Rate = nil, 0, false, 0
	c.mu.Unlock()
	c.Host.Redraw()
	c.Host.Guard(true)
	log := c.in.OpenLog()
	fl := &flow{}
	go c.Host.Watch(ctx, c.in.Root, fl.wrote)
	go c.pulse(ctx, log, fl)
	go func() {
		t := time.NewTicker(10 * time.Second) // a new card
		defer t.Stop()
		for {
			select {
			case <-ctx.Done():
				return
			case <-t.C:
				c.change(func(s *app.State) { s.Card++ })
			}
		}
	}()
	go func() {
		defer log.Close()
		defer stop()
		err := error(nil)
		if c.m == nil {
			err = c.manifest()
		}
		if err == nil {
			if need, _ := c.in.Need(c.m); c.Host.Free(c.in.Root) < need {
				err = core.ErrNoSpace
			}
		}
		if err == nil {
			shown := -1
			q := core.Setup{In: c.in, M: c.m, Log: log, Show: func(p float64, step, left string) {
				c.mu.Lock()
				n := int(p * 1000)
				same := n == shown && step == c.s.Step
				shown, c.s.Progress, c.s.Step, c.s.Left = n, p, step, left
				c.mu.Unlock()
				if !same {
					c.Host.Redraw()
				}
			}}
			err = q.Run(ctx)
		}
		if err == nil {
			err = c.own()
		}
		if err == nil {
			err = c.Host.Finish(c.in.Root)
		}
		c.Host.Guard(false)
		if err != nil {
			log.Line("stopped: " + err.Error())
			c.change(func(s *app.State) {
				s.Screen, s.Err, s.Blocked, s.Focus = app.Failed, core.Explain(err), core.BlockedFile(err), "retry"
			})
			return
		}
		log.Line("done")
		c.setup = false
		c.change(func(s *app.State) { s.Screen, s.Version, s.Focus = app.Done, c.in.Conf().Version, "play" })
		c.Host.Show(true)
		c.sweep()
	}()
}

// finish runs the step that this version has for the converted data. The game starts without it as well, so when it
// fails, it is tried again at the next start.
func (c *Ctl) finish(ctx context.Context) {
	if !c.in.Unfinished() {
		return
	}
	c.Host.Guard(true)
	defer c.Host.Guard(false)
	log := c.in.OpenLog()
	defer log.Close()
	c.change(func(s *app.State) {
		s.Doing, s.Since = "Updating the Gran Turismo 4 car data. This is done once.", 0
	})
	begun, done := time.Now(), make(chan struct{})
	go func() {
		t := time.NewTicker(time.Second)
		defer t.Stop()
		for {
			select {
			case <-done:
				return
			case <-t.C:
				c.change(func(s *app.State) { s.Since = time.Since(begun) })
			}
		}
	}()
	err := c.in.After(ctx, log, func(t string) { c.change(func(s *app.State) { s.Doing = t }) })
	close(done)
	c.change(func(s *app.State) { s.Doing = "" })
	if err != nil {
		log.Line("the step for the converted data is left for later: " + err.Error())
		if errors.Is(err, core.ErrNoGT4) {
			c.say("The Gran Turismo 4 disc image was not found. Put it back in its folder and start the launcher again.")
		} else if ctx.Err() == nil {
			c.say("The Gran Turismo 4 car data could not be updated. The launcher will try again at the next start.")
		}
		return
	}
	c.sweep()
}

// sweep deletes the leftovers of the installation behind the launcher. It stands still while the game runs, so that
// it takes nothing from it, and carries on at the next start when the launcher is closed.
func (c *Ctl) sweep() {
	c.mu.Lock()
	on := c.s.Sweeping || !c.in.Leftovers()
	if !on {
		c.s.Sweeping = true
	}
	c.mu.Unlock()
	if on {
		return
	}
	go func() {
		c.Host.Redraw()
		var shown time.Time
		c.in.Sweep(func() bool {
			for {
				c.mu.Lock()
				run := c.s.Running
				c.mu.Unlock()
				if !run {
					return true
				}
				time.Sleep(time.Second)
			}
		}, func(n int) {
			c.mu.Lock()
			c.s.Swept += n
			draw := time.Since(shown) > time.Second/2
			if draw {
				shown = time.Now()
			}
			c.mu.Unlock()
			if draw {
				c.Host.Redraw()
			}
		})
		c.change(func(s *app.State) { s.Sweeping = false })
	}()
}

// beat is how often pulse looks: often enough to be believed, rare enough to cost nothing on a slow PC.
var beat = time.Second

// pulse shows whether the work really goes on. It looks at what the helper programs use and at the progress, so
// it stops as soon as they do: an animation would keep turning over a program that hangs.
func (c *Ctl) pulse(ctx context.Context, log *core.Log, fl *flow) {
	t := time.NewTicker(beat)
	defer t.Stop()
	last, was := time.Now(), map[uint32]Helper{}
	seen, noted, busy := -1.0, time.Duration(0), 0.0
	moved, exact := c.Host.Moved()
	sum, rate, made := uint64(0), 0.0, 0
	for {
		select {
		case <-ctx.Done():
			return
		case <-t.C:
		}
		now := time.Now()
		dt := min(now.Sub(last), 5*time.Second) // the PC may have been asleep
		last = now
		var cpu time.Duration
		var io uint64
		is, names := map[uint32]Helper{}, []string{}
		for _, h := range c.Host.Helpers() {
			is[h.ID] = h
			names = append(names, h.Name)
			o := was[h.ID]
			if o.Name != h.Name || o.CPU > h.CPU || o.IO > h.IO {
				o = Helper{}
			}
			cpu, io = cpu+h.CPU-o.CPU, io+h.IO-o.IO
		}
		was = is
		// What programs that have ended moved counts too, where Windows keeps the total.
		if now, ok := c.Host.Moved(); ok && exact && now >= moved {
			moved, io = now, max(io, now-moved)
		}
		sum += io
		rate += (float64(io)/1e6/dt.Seconds() - rate) * .3
		names3, n, over := fl.now()
		share := min(cpu.Seconds()/dt.Seconds()/float64(runtime.NumCPU()), 1)
		busy += share
		var ran, quiet time.Duration
		c.change(func(s *app.State) {
			if cpu > dt/50 || io > 16<<10 || n != made || s.Progress != seen {
				s.Quiet = 0
			} else {
				s.Quiet += dt
			}
			if seen = s.Progress; s.Quiet == 0 {
				share = max(share, .06) // copying and downloading hardly use the processor
			}
			s.Ran += dt
			s.Files, s.Made, s.Over, s.Rate, made = names3, n, over, rate, n
			s.Pulse = append(s.Pulse, share)
			if n := len(s.Pulse) - app.PulseLen; n > 0 {
				s.Pulse = append([]float64(nil), s.Pulse[n:]...)
			}
			ran, quiet = s.Ran, s.Quiet
		})
		if ran-noted >= 2*time.Minute { // for the log that comes with a bug report
			log.Line(fmt.Sprintf("-- %s: processor %.0f%%, quiet for %s, %d files, %.1f MB/s, running: %s", ran.Round(time.Second), 100*busy/(ran-noted).Seconds(), quiet.Round(time.Second), n, float64(sum)/1e6/(ran-noted).Seconds(), strings.Join(names, ", ")))
			noted, busy, sum = ran, 0, 0
		}
	}
}

// own tells the game that the player has confirmed owning original copies, so it does not ask again.
func (c *Ctl) own() error {
	if c.in.Conf().Owned == "" {
		return nil
	}
	for _, d := range []string{c.in.Saves(), filepath.Join(c.in.Saves(), "simulation")} {
		if err := os.MkdirAll(d, 0o755); err != nil {
			return err
		}
		if err := core.WriteFile(filepath.Join(d, "before-you-play.txt"), []byte("confirmed in the installer "+c.in.Conf().Owned+"\n")); err != nil {
			return err
		}
	}
	return nil
}

// CopySelf puts this program at a path, even when an older copy of it is running from there.
func CopySelf(from, to string) error {
	if a, err := os.Stat(from); err == nil {
		if b, err := os.Stat(to); err == nil && os.SameFile(a, b) {
			return nil
		}
	}
	x, err := core.FileSum(from)
	if err != nil {
		return err
	}
	if y, err := core.FileSum(to); err == nil && x == y {
		return nil
	}
	b, err := os.ReadFile(from)
	if err != nil {
		return err
	}
	if err := os.WriteFile(to+".new", b, 0o755); err != nil {
		return err
	}
	old := to + ".old"
	os.Remove(old)
	if err := os.Rename(to, old); err != nil && !errors.Is(err, os.ErrNotExist) {
		return err
	}
	if err := os.Rename(to+".new", to); err != nil {
		os.Rename(old, to)
		return err
	}
	os.Remove(old) // fails while the old one runs; the next start removes it
	return nil
}

// ended describes how the game stopped; Windows gives a crash a number like 0xC0000005.
func ended(err error) string {
	var x interface{ ExitCode() int }
	if errors.As(err, &x) {
		return fmt.Sprintf("ended with code %#x", uint32(x.ExitCode()))
	}
	if err != nil {
		return "ended: " + err.Error()
	}
	return "closed normally"
}

// ---- bug reports

func (c *Ctl) report(what string) {
	c.mu.Lock()
	r := core.Report{Topic: app.Topics[c.s.Topic], Version: c.s.Version, Discs: "GT2 Simulation USA v1.2, GT4 USA v1.01"}
	if c.came == app.Failed {
		r.Error = c.s.Err
	}
	to := c.s.Email
	c.mu.Unlock()
	if c.in != nil && r.Version == "" {
		r.Version = c.in.Conf().Version
	}
	go func() {
		c.Host.About(&r)
		p, err := r.Write(c.in)
		if err != nil {
			c.say("The report file could not be saved. Check the free disk space.")
			return
		}
		switch what {
		case "seereport":
			c.Host.Open(p)
			return
		case "showreport":
			c.Host.Reveal(p)
			return
		}
		c.Host.Reveal(p)
		time.Sleep(700 * time.Millisecond) // so that the message ends up in front of the folder
		if what == "mail" {
			c.Host.Open(r.Mail(to))
		} else {
			c.Host.Open(r.Issue())
		}
		c.say("Drag " + core.ReportFile + " into your message.")
	}()
}

// ---- launcher

func (c *Ctl) home() {
	c.mu.Lock()
	c.s.Screen, c.s.Focus, c.s.Hover, c.s.Toast = app.Home, "play", "", ""
	c.mu.Unlock()
	c.renew()
	c.refresh()
	go c.look()
	if c.in.Unfinished() { // it did not work out last time
		ctx, stop := context.WithCancel(context.Background())
		c.mu.Lock()
		c.stop = stop
		c.mu.Unlock()
		c.act(func() (string, error) {
			defer stop()
			c.finish(ctx)
			return "", nil
		})
	} else {
		c.sweep()
	}
	go func() { // the HD textures, if they did not make it during the installation
		for _, m := range c.in.Installed() {
			if m.Version == c.in.Conf().Version {
				c.in.Textures(context.Background(), m.Textures, nil, func(float64) {})
			}
		}
	}()
}

// renew keeps the launcher itself as new as the newest version on this PC.
func (c *Ctl) renew() {
	if l := c.in.Installed(); len(l) > 0 {
		from := filepath.Join(c.in.Program(l[0].Version), core.LauncherFile)
		if _, err := os.Stat(from); err == nil {
			to := filepath.Join(c.in.Root, core.LauncherFile)
			os.Remove(to + ".old")
			CopySelf(from, to)
		}
	}
}

// look asks for the newest version. When there is no answer, what was known stays.
func (c *Ctl) look() error {
	c.mu.Lock()
	c.seen = time.Now()
	c.mu.Unlock()
	ctx, stop := context.WithTimeout(context.Background(), 40*time.Second)
	defer stop()
	ch := c.in.Conf().Channel
	m, err := core.Latest(ctx, ch)
	if err == nil && ch == c.in.Conf().Channel { // the player may have switched meanwhile, with a look of its own
		c.mu.Lock()
		c.m = m
		c.mu.Unlock()
	}
	c.refresh()
	return err
}

// How old the last look may be: while the launcher just stays open, and when the player comes back to it.
const Often, Return = 15 * time.Minute, 2 * time.Minute

// Peek looks for updates again when the last look is older than that. It is silent, and it leaves the installer, a
// running game and an update at work alone.
func (c *Ctl) Peek(old time.Duration) {
	c.mu.Lock()
	ok := c.in != nil && !c.seen.IsZero() && time.Since(c.seen) >= old && !c.s.Busy && !c.s.Running && !c.s.Checking
	if ok {
		c.seen = time.Now()
	}
	c.mu.Unlock()
	if ok {
		go c.look()
	}
}

// seek is the button: the same look, but it tells how it went.
func (c *Ctl) seek() {
	c.change(func(s *app.State) { s.Checking = true })
	go func() {
		err := c.look()
		found := false
		c.change(func(s *app.State) {
			s.Checking, found = false, s.Update != nil
			if found && s.Screen == app.Home && s.Focus == "check" {
				s.Focus = "update"
			}
		})
		if err != nil {
			c.say("Could not check for updates. Check your internet connection.")
		} else if !found {
			c.say("You have the newest version.")
		}
	}()
}

var options = []struct {
	key, name, help, def string
	values, labels       []string
}{
	{"window", "Display mode", "Press Alt+Enter in the game to switch.", "full", []string{"full", "window"}, []string{"Full screen", "Windowed"}},
	{"render_height", "Resolution", "Choose a lower resolution if the game runs slowly.", "0", []string{"720", "1080", "0", "1440", "2160"}, []string{"720p, fastest", "1080p", "Same as the screen", "1440p", "4K, for fast graphics cards"}},
	{"msaa", "Anti-aliasing", "Smooths jagged edges. Lowers performance slightly.", "2", []string{"1", "2", "4", "8"}, []string{"Off", "2x", "4x", "8x"}},
	{"draw_distance", "View distance", "How far the track is drawn.", "all", []string{"original", "all"}, []string{"Original", "Maximum"}},
	{"vsync", "Vertical sync", "Prevents screen tearing. Turn it off to reduce input delay.", "1", []string{"0", "1"}, []string{"Off", "On"}},
}

func (c *Ctl) value(i int) string {
	if options[i].key == "window" {
		if c.in.Conf().Windowed {
			return "window"
		}
		return "full"
	}
	if v := c.in.Setting(options[i].key); v != "" {
		return v
	}
	return options[i].def
}

func (c *Ctl) option(arg string) {
	key, dir, _ := strings.Cut(arg, ":")
	for i, o := range options {
		if o.key != key {
			continue
		}
		at := 0
		for j, v := range o.values {
			if v == c.value(i) {
				at = j
			}
		}
		if dir == "-" {
			at--
		} else {
			at++
		}
		if at < 0 || at >= len(o.values) {
			return
		}
		var err error
		if key == "window" {
			err = c.in.Change(func(q *core.Conf) { q.Windowed = o.values[at] == "window" })
		} else {
			err = c.in.SetSetting(key, o.values[at])
		}
		if err != nil {
			c.say(core.Explain(err))
		}
	}
	c.refresh()
}

func when(t time.Time) string {
	n := time.Now()
	day := func(t time.Time) int { return t.Year()*400 + t.YearDay() }
	switch day(n) - day(t) {
	case 0:
		return "Today, " + t.Format("15:04")
	case 1:
		return "Yesterday, " + t.Format("15:04")
	}
	return t.Format("2 January")
}

// refresh reads from the disk what the launcher shows.
func (c *Ctl) refresh() {
	if c.in == nil {
		return
	}
	q, here, copies := c.in.Conf(), c.in.Installed(), c.in.Backups()
	c.mu.Lock()
	m := c.m
	c.mu.Unlock()
	var rel []app.Release
	seen := map[string]bool{}
	add := func(n core.Note) {
		if !seen[n.Version] {
			seen[n.Version] = true
			rel = append(rel, app.Release{Version: n.Version, Date: n.Date, Notes: n.In(lang.Get()), Installed: c.in.Has(n.Version)})
		}
	}
	all := here
	if m != nil {
		all = append([]*core.Manifest{m}, here...)
	}
	for _, x := range all {
		for _, n := range x.History {
			add(n)
		}
	}
	sortReleases(rel)
	var opts []app.Option
	for i, o := range options {
		p := app.Option{Key: o.key, Name: o.name, Help: o.help, Values: o.values, Labels: o.labels}
		v, ok := c.value(i), false
		for j := range o.values {
			if o.values[j] == v {
				p.Cur, ok = j, true
			}
		}
		if !ok { // something set in F10 that is not on this list: show it as it is
			p.Values, p.Labels, p.Cur = append([]string{v}, o.values...), append([]string{v}, o.labels...), 0
		}
		opts = append(opts, p)
	}
	c.change(func(s *app.State) {
		c.copy = copies
		s.Version, s.Releases, s.Options, s.Beta = q.Version, rel, opts, q.Channel == "beta"
		s.Update = nil
		if m != nil {
			s.Email = m.Contact
			if core.Newer(m.Version, q.Version) && !c.in.Has(m.Version) {
				s.Update, s.UpdSize = &app.Release{Version: m.Version}, "Nothing to download"
				if d := c.in.Download(m); d > 0 {
					s.UpdSize = size(d) + " download"
				}
			}
		} else if len(here) > 0 {
			s.Email = here[0].Contact
		}
		s.Backup, s.Backups = "", nil
		for _, b := range copies {
			s.Backups = append(s.Backups, b.Label())
		}
		if len(copies) > 0 {
			s.Backup = when(copies[0].When)
		}
	})
}

func sortReleases(r []app.Release) {
	for i := range r {
		for j := i; j > 0 && core.Newer(r[j].Version, r[j-1].Version); j-- {
			r[j], r[j-1] = r[j-1], r[j]
		}
	}
}

func (c *Ctl) update(m *core.Manifest) {
	if m == nil {
		return
	}
	ctx, stop := context.WithCancel(context.Background())
	c.mu.Lock()
	c.stop = stop
	c.mu.Unlock()
	c.act(func() (string, error) {
		defer stop()
		if d := c.in.Download(m); c.Host.Free(c.in.Root) < 2*d+m.Size() {
			return "", core.ErrNoSpace
		}
		shown := -1
		err := c.in.Update(ctx, m, func(p float64) {
			if n := int(p * 100); n != shown {
				shown = n
				c.change(func(s *app.State) { s.Progress = p })
			}
		})
		if err == nil {
			c.renew()
			c.finish(ctx)
		}
		if err == nil && c.in.SpareMissing(m.Version) {
			return "Version " + m.Version + " is installed, but your antivirus blocked the new launcher.", nil
		}
		return "Version " + m.Version + " is installed. Your saves were backed up.", err
	})
}

func (c *Ctl) get(v string) {
	tag := ""
	c.mu.Lock()
	if c.m != nil {
		for _, n := range c.m.History {
			if n.Version == v {
				tag = n.Tag
			}
		}
	}
	c.mu.Unlock()
	if tag == "" {
		c.say("This version cannot be downloaded at the moment.")
		return
	}
	c.change(func(s *app.State) { s.Busy, s.Progress = true, 0 })
	go func() {
		m, err := core.Release(context.Background(), tag)
		if err != nil {
			c.change(func(s *app.State) { s.Busy = false })
			c.say(core.Explain(err))
			return
		}
		c.update(m)
	}()
}

// recommend shows the waiting update before the game starts, once for each version while the launcher is open. An update that is
// not known, because there is no connection or the check is still going on, holds nobody up.
func (c *Ctl) recommend() bool {
	show := false
	c.change(func(s *app.State) {
		if s.Update != nil && c.asked != s.Update.Version {
			show, c.asked = true, s.Update.Version
			s.Screen, s.Focus, s.Hover = app.Ask, "update", ""
		}
	})
	return show
}

func (c *Ctl) play() {
	q := c.in.Conf()
	if !c.in.Has(q.Version) {
		c.say("The game files are missing. Run the installer again.")
		return
	}
	data := c.in.Data()
	args := []string{"--player", "--data-root", data, "--save-root", c.in.Saves()}
	if q.Windowed {
		args = append(args, "--windowed")
	}
	start, out := time.Now(), c.in.OpenGameLog()
	wait, err := c.Host.Launch(filepath.Join(c.in.Program(q.Version), "tools", "gt2game.exe"), data, args, []string{"GT2_RELEASE=" + q.Version}, out)
	if err != nil {
		if out != nil {
			fmt.Fprintf(out, "did not start: %v\r\n", err)
			out.Close()
		}
		c.say("The game did not start. Check that your antivirus is not blocking it.")
		return
	}
	c.change(func(s *app.State) { s.Running = true })
	time.AfterFunc(1500*time.Millisecond, func() {
		c.mu.Lock()
		on := c.s.Running
		c.mu.Unlock()
		if on {
			c.Host.Show(false)
		}
	})
	go func() {
		err := wait()
		if out != nil {
			fmt.Fprintf(out, "\r\n== version %s ran for %s, %s\r\n", q.Version, time.Since(start).Round(time.Second), ended(err))
			out.Close()
		}
		c.change(func(s *app.State) { s.Running = false })
		c.tongue()
		c.Host.Show(true)
		c.refresh()
		c.Peek(Return)
		if err != nil { // the game ends with an error only when something broke
			c.change(func(s *app.State) { s.Topic = 0 })
			c.say("The game closed unexpectedly. Press Report a bug to report it.")
		}
	}()
}
