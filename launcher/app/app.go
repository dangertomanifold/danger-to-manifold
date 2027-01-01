// Package app holds the screens of the launcher and the installer.
package app

import (
	"dtm/lang"

	"fmt"
	"strings"
	"time"

	. "dtm/ui"
)

type Screen int

const (
	Home Screen = iota
	Versions
	News
	Graphics
	Saves
	About
	Discs
	Place
	Notice // "work in progress", right before the installation starts
	Working
	Done
	Failed
	Report
	Ask // Play was pressed while an update is waiting
)

// Topics are what a bug report can be about.
var Topics = []string{"The game closed unexpectedly", "Graphics or sound", "Car or race", "Installer or launcher", "Other"}

type Disc struct {
	Name, Need string
	Path       string // what the player chose
	State      string // "", "checking", "ok", "bad"
	Note       string // why it was refused, in plain words
}

type Release struct {
	Version, Date string
	Notes         []string
	Installed     bool
}

type Option struct {
	Key, Name, Help string
	Values, Labels  []string
	Cur             int
}

type State struct {
	Screen Screen
	Focus  string
	Hover  string
	Discs  [2]Disc
	Owned  bool
	Folder string
	// Installed: the page about the mod was opened from the launcher, so there is something to uninstall.
	Installed bool
	Free      string
	NeedStr   string
	Down      string

	Progress float64 // 0..1
	Step     string
	Left     string
	Card     int
	Ran      time.Duration // since the installation started
	Quiet    time.Duration // since anything last moved
	Pulse    []float64     // how busy the helper programs were, moment by moment
	Files    []string      // the last few that were written, newest last
	Made     int           // files written so far
	Over     bool          // more than that: some came too fast to be counted
	Rate     float64       // megabytes read and written in a second
	Slow     string        // what makes the chosen drive a slow one, empty when it is not

	Version  string // the one Play starts
	Releases []Release
	Update   *Release
	UpdSize  string
	Backup   string
	Backups  []string
	Options  []Option
	Toast    string
	Err      string
	Blocked  string // the file an antivirus took away, when that is what stopped the installation
	Busy     bool
	Checking bool // the player asked for updates and the answer is not here yet
	Email    string
	Beta     bool          // which updates the player gets
	Running  bool          // the game is open
	Sweeping bool          // leftovers of the installation are being deleted
	Swept    int           // files so far
	Doing    string        // what is being added to the converted data, once after an update
	Since    time.Duration // for how long
	Topic    int           // picked on the report page
}

const Tagline = "You’re still playing Gran Turismo 2. Danger to Manifold just takes it further."
const Legal = "Unofficial fan mod for Gran Turismo 2. Not affiliated with Sony or Polyphony Digital."

func (s *State) hot(id string) bool { return s.Hover == id || (s.Hover == "" && s.Focus == id) }

func hit(c *Canvas, id string, x, y, w, h float64) {
	c.Hits = append(c.Hits, Hit{ID: id, X: x, Y: y, W: w, H: h})
}

// The scene behind every page, darkened so that text stays easy to read.
func scene(c *Canvas, heavy bool) {
	c.Pic("scene.jpg", 0, 0, W, H)
	if heavy {
		c.Box(0, 0, W, H, 0, A(Back, 205))
		return
	}
	c.Shade(0, 0, 420, H, A(Back, 246), A(Back, 214), true)
	c.Shade(420, 0, 240, H, A(Back, 214), A(Back, 0), true)
	c.Shade(0, 470, W, 250, A(Back, 0), A(Back, 235), false)
}

func header(c *Canvas, s *State, title, tag string) {
	c.Text(Title, 54, 40, 68, -1, White, title)
	w := c.TextW(Title, 54, title) + 62
	c.Lines(2.5, Blue, 0, 86, w, 86)
	c.Lines(2.5, Blue, w, 86, w-24, 62)
	if tag != "" {
		t := c.TextW(Bold, 15, tag) + 44
		c.Box(W-t, 50, t+20, 32, 16, Red)
		c.Text(Bold, 15, W-t+20, 71, -1, White, tag)
	}
}

func window(c *Canvas, s *State) {
	for i, id := range []string{"min", "close"} {
		x := float64(W - 84 + i*42)
		hit(c, id, x, 0, 42, 34)
		col := Soft
		if s.Hover == id {
			b := A(White, 30)
			if id == "close" {
				b = Red
			}
			c.Box(x, 0, 42, 34, 0, b)
			col = White
		}
		if i == 0 {
			c.Lines(1.4, col, x+15, 18, x+27, 18)
		} else {
			c.Lines(1.4, col, x+16, 12, x+27, 23)
			c.Lines(1.4, col, x+27, 12, x+16, 23)
		}
	}
}

func focus(c *Canvas, s *State, id string, x, y, w, h, q float64) {
	if s.hot(id) {
		c.Edge(x-4, y-4, w+8, h+8, q+4, 2.5, White)
	}
}

func panel(c *Canvas, x, y, w, h float64) {
	c.Box(x, y, w, h, 12, Panel)
	c.Edge(x, y, w, h, 12, 1.4, Line)
}

func primary(c *Canvas, s *State, id, text string, x, y, w, h, size float64, on bool) {
	a, b, t := C{104, 176, 255, 255}, C{46, 112, 214, 255}, White
	if !on {
		a, b, t = C{48, 54, 66, 255}, C{40, 45, 56, 255}, Grey
	} else {
		hit(c, id, x, y, w, h)
		focus(c, s, id, x, y, w, h, 10)
	}
	c.Grad(x, y, w, h, 10, a, b)
	c.Text(Title, size, x+w/2, y+h/2+size*.35, 0, t, text)
}

// tongue is the choice of the language, the same on the first page of the installer and in the launcher.
func tongue(c *Canvas, s *State, x, y, w, h, size float64) {
	c.Box(x, y, 2*w+4, h, 9, C{30, 36, 50, 255})
	for i, q := range [][2]string{{"en", "English"}, {"pl", "Polski"}} {
		id, x := "lang:"+q[0], x+float64(i)*(w+4)
		hit(c, id, x, y, w, h)
		col := Soft
		if lang.Get() == q[0] {
			c.Grad(x, y, w, h, 9, C{104, 176, 255, 255}, C{46, 112, 214, 255})
			col = White
		} else if s.hot(id) {
			col = White
		}
		focus(c, s, id, x, y, w, h, 9)
		c.Text(Bold, size, x+w/2, y+h/2+size*.36, 0, col, q[1])
	}
}

func plain(c *Canvas, s *State, id, text string, x, y, w, h float64) {
	hit(c, id, x, y, w, h)
	focus(c, s, id, x, y, w, h, 9)
	c.Box(x, y, w, h, 9, C{46, 52, 66, 255})
	c.Text(Bold, 16, x+w/2, y+h/2+6, 0, White, text)
}

func tick(c *Canvas, x, y, k float64, col C) { c.Lines(3*k, col, x-7*k, y, x-2*k, y+6*k, x+8*k, y-6*k) }

func icon(c *Canvas, name string, x, y float64, col C) {
	switch name {
	case "versions":
		c.Lines(2, col, x-8, y-1, x-5, y-7, x+1, y-9, x+7, y-6, x+9, y, x+7, y+6, x+1, y+9, x-5, y+7)
		c.Lines(2, col, x-11, y-5, x-8, y-1, x-4, y-4)
		c.Lines(2, col, x+1, y-5, x+1, y+1, x+5, y+3)
	case "saves":
		c.Lines(2, col, x, y-9, x, y+3)
		c.Lines(2, col, x-5, y-2, x, y+3, x+5, y-2)
		c.Lines(2, col, x-9, y+3, x-9, y+9, x+9, y+9, x+9, y+3)
	case "graphics":
		c.Lines(2, col, x-9, y-8, x+9, y-8, x+9, y+4, x-9, y+4, x-9, y-8)
		c.Lines(2, col, x-5, y+9, x+5, y+9)
		c.Lines(2, col, x, y+4, x, y+9)
	case "news":
		c.Lines(2, col, x-9, y-6, x+9, y-6)
		c.Lines(2, col, x-9, y, x+9, y)
		c.Lines(2, col, x-9, y+6, x+3, y+6)
	case "report":
		c.Edge(x-5.5, y-5, 11, 14, 5.5, 2, col)
		c.Lines(1.8, col, x, y-4, x, y+8)
		for _, k := range []float64{-1, 1} {
			c.Lines(1.8, col, x+k*5, y-1, x+k*9, y-4)
			c.Lines(1.8, col, x+k*5, y+2.5, x+k*10, y+2.5)
			c.Lines(1.8, col, x+k*5, y+6, x+k*9, y+9)
			c.Lines(1.8, col, x+k*2, y-5, x+k*4.5, y-9)
		}
	case "about":
		c.Lines(2, col, x, y-1, x, y+6)
		c.Lines(2.6, col, x, y-6, x, y-5.8)
		c.Edge(x-10, y-10, 20, 20, 10, 2, col)
	}
}

func footer(c *Canvas) {
	c.Text(Regular, 13, 40, 700, -1, Grey, Legal)
	c.Text(Regular, 13, W-40, 700, 1, Grey, "Built on gt-2-pc, MIT licence")
}

func (s *State) Draw(c *Canvas) {
	switch s.Screen {
	case Home:
		s.home(c)
	case Ask:
		s.ask(c)
	case Versions, News, Graphics, Saves, About, Report:
		s.page(c)
	case Discs:
		s.discs(c)
	case Place:
		s.place(c)
	case Notice:
		s.notice(c)
	case Working:
		s.working(c)
	case Done:
		s.done(c)
	case Failed:
		s.failed(c)
	}
	if s.Toast != "" {
		w := c.TextW(Bold, 17, s.Toast) + 56
		y := 556.0
		if s.Screen == Report {
			y = 605
		}
		c.Box(W/2-w/2, y, w, 46, 23, C{30, 36, 50, 250})
		c.Edge(W/2-w/2, y, w, 46, 23, 1.5, Blue)
		c.Text(Bold, 17, W/2, y+29, 0, White, s.Toast)
	}
	window(c, s)
}

// ask recommends the update before the game starts. The launcher stays visible behind it, but takes no clicks.
func (s *State) ask(c *Canvas) {
	s.home(c)
	c.Hits = nil
	c.Box(0, 0, W, H, 0, A(Back, 200))
	v, size := "", ""
	if s.Update != nil {
		v, size = s.Update.Version, s.UpdSize
	}
	c.Box(300, 226, 680, 268, 14, C{20, 26, 38, 255})
	c.Edge(300, 226, 680, 268, 14, 1.6, Blue)
	c.Text(Title, 44, 336, 290, -1, White, "Update available")
	c.Text(Bold, 17, 944, 274, 1, White, "Version "+v)
	c.Text(Regular, 15, 944, 296, 1, Soft, size)
	c.Text(Regular, 18, 336, 340, -1, White, "We recommend installing the update before you play.")
	c.Text(Regular, 16, 336, 368, -1, Soft, "Your saves are backed up first.")
	plain(c, s, "playnow", "Play without updating", 336, 412, 240, 52)
	primary(c, s, "update", "Update", 764, 408, 180, 60, 36, true)
}

func (s *State) home(c *Canvas) {
	scene(c, false)
	c.Pic("logo.png", 52, 132, 520, 62)
	c.Text(Bold, 17, 57, 220, -1, Soft, "Car Enthusiast Game")
	tongue(c, s, 1010, 5, 84, 28, 13)

	hit(c, "play", 52, 294, 356, 88)
	focus(c, s, "play", 52, 294, 356, 88, 12)
	c.Grad(52, 294, 356, 88, 12, C{104, 176, 255, 255}, C{40, 104, 206, 255})
	c.Poly(White, 80, 316, 112, 338, 80, 360)
	c.Text(Title, 60, 130, 359, -1, White, "Play")
	if s.Running {
		c.Text(Bold, 16, 386, 344, 1, White, "Game is running")
	} else {
		c.Text(Bold, 16, 386, 344, 1, White, "Version "+s.Version)
	}

	y := 393.0
	for _, m := range [][3]string{{"versions", "Older versions", s.older()}, {"saves", "Save backups", s.Backup}, {"graphics", "Graphics", s.gfx()}, {"news", "What’s new", ""}, {"report", "Report a bug", ""}, {"about", "About this mod", ""}} {
		hit(c, m[0], 52, y, 356, 42)
		tx, ic := White, Blue
		if s.hot(m[0]) {
			c.Box(52, y, 356, 42, 8, A(Blue, 46))
			c.Box(52, y+7, 4, 28, 2, Blue)
			ic = White
		}
		icon(c, m[0], 80, y+21, ic)
		c.Text(Bold, 18, 106, y+27, -1, tx, m[1])
		c.Text(Regular, 14.5, 396, y+27, 1, Soft, m[2])
		y += 45
	}
	if u := s.Update; u != nil {
		panel(c, 872, 48, 368, 92)
		c.Box(890, 67, 8, 8, 4, Red)
		head := "Update available"
		if s.Busy {
			head = "Updating"
		}
		c.Text(Bold, 17, 906, 77, -1, White, head)
		c.Text(Regular, 15, 890, 104, -1, Soft, "Version "+u.Version)
		c.Text(Regular, 15, 890, 124, -1, Soft, s.UpdSize)
		if s.Busy {
			c.Text(Title, 34, 1222, 106, 1, White, fmt.Sprintf("%d%%", int(s.Progress*100)))
			c.Box(872, 136, 368*s.Progress, 4, 2, Blue)
		} else {
			primary(c, s, "update", "Update", 1096, 66, 126, 56, 30, true)
		}
	}
	if s.Update == nil && s.Version != "" && !s.Busy {
		t := "Check for updates"
		if s.Checking {
			t = "Checking…"
		}
		plain(c, s, "check", t, 1040, 48, 200, 42)
	}
	if len(s.Releases) > 0 {
		r := s.Releases[0]
		n := r.Notes
		if len(n) > 3 {
			n = n[:3]
		}
		panel(c, 660, 540, 580, 124)
		c.Text(Bold, 16, 682, 568, -1, Blue, "New in version "+r.Version)
		c.Lines(1, Line, 682, 578, 1218, 578)
		for i, t := range n {
			c.Box(682, 594+float64(i)*24, 6, 6, 3, Red)
			c.Text(Regular, 16, 698, 602+float64(i)*24, -1, White, c.Fit(Regular, 16, 516, t))
		}
	}
	if s.Doing != "" {
		c.Text(Bold, 14.5, 57, 680, -1, White, s.Doing)
		w := c.TextW(Bold, 14.5, s.Doing)
		c.Text(Regular, 14.5, 57+w+12, 680, -1, Soft, fmt.Sprintf("%d:%02d", int(s.Since.Minutes()), int(s.Since.Seconds())%60))
	} else if s.Sweeping {
		c.Text(Regular, 14.5, 57, 680, -1, Soft, s.sweep())
	}
	footer(c)
}

// sweep says what goes on behind the launcher.
func (s *State) sweep() string {
	return fmt.Sprintf("Deleting temporary files in the background: %d. You can play now.", s.Swept)
}

func (s *State) older() string {
	n := 0
	for _, r := range s.Releases {
		if r.Installed && r.Version != s.Version {
			n++
		}
	}
	if n == 0 {
		return ""
	}
	return fmt.Sprintf("%d available", n)
}

func (s *State) gfx() string {
	for _, o := range s.Options {
		if len(o.Labels) > 0 {
			return o.Labels[o.Cur]
		}
	}
	return ""
}

func (s *State) steps(c *Canvas, n int) {
	for i, t := range []string{"Disc images", "Folder", "Install", "Play"} {
		x := 700 + float64(i)*138
		col, tx := C{58, 64, 78, 255}, Grey
		if i < n {
			col, tx = C{40, 92, 170, 255}, Soft
		}
		if i == n {
			col, tx = Blue, White
		}
		if i < 3 {
			c.Lines(2, C{58, 64, 78, 255}, x+20, 66, x+118, 66)
		}
		c.Box(x-14, 52, 28, 28, 14, col)
		if i < n {
			tick(c, x, 66, .8, White)
		} else {
			c.Text(Bold, 15, x, 71, 0, White, fmt.Sprint(i+1))
		}
		c.Text(Bold, 14, x, 100, 0, tx, t)
	}
}

func (s *State) discs(c *Canvas) {
	scene(c, true)
	header(c, s, "Choose your disc images", "")
	s.steps(c, 0)
	tongue(c, s, 1012, 118, 112, 40, 16)
	c.Text(Regular, 19, 40, 150, -1, Soft, "The installer needs a disc image of each game, made from your own discs.")
	for i, d := range s.Discs {
		x := 40 + float64(i)*610
		panel(c, x, 178, 590, 246)
		// a plain disc, drawn here
		cx, cy := x+92, 268.0
		edge, mark := C{70, 78, 94, 255}, ""
		switch d.State {
		case "ok":
			edge, mark = Blue, "ok"
		case "bad":
			edge = Red
		}
		c.Box(cx-58, cy-58, 116, 116, 58, C{26, 31, 44, 255})
		c.Edge(cx-58, cy-58, 116, 116, 58, 3, edge)
		c.Edge(cx-40, cy-40, 80, 80, 40, 1.2, A(edge, 120))
		c.Box(cx-17, cy-17, 34, 34, 17, Back)
		c.Edge(cx-17, cy-17, 34, 34, 17, 2, edge)
		if mark == "ok" {
			c.Box(cx+24, cy+24, 36, 36, 18, Green)
			tick(c, cx+42, cy+42, 1, DarkTx)
		}
		c.Text(Bold, 24, x+178, 222, -1, White, d.Name)
		c.Text(Regular, 16, x+178, 248, -1, Soft, d.Need)
		switch d.State {
		case "ok":
			c.Text(Bold, 17, x+178, 290, -1, Green, "Disc image is correct")
			c.Text(Regular, 14.5, x+178, 314, -1, Grey, c.Fit(Regular, 14.5, 390, d.Path))
		case "bad":
			c.Text(Bold, 17, x+178, 290, -1, C{255, 104, 104, 255}, "This disc image cannot be used")
			c.Para(Regular, 15, x+178, 313, 390, 20, Soft, d.Note)
		case "checking":
			c.Text(Bold, 17, x+178, 290, -1, Blue, "Checking the disc image…")
		default:
			c.Text(Regular, 16, x+178, 290, -1, Soft, d.Note)
		}
		id := fmt.Sprintf("disc%d", i)
		if d.State == "ok" {
			plain(c, s, id, "Change", x+178, 364, 120, 40)
		} else if d.State != "checking" {
			primary(c, s, id, "Choose file", x+178, 358, 190, 48, 26, true)
		}
	}
	hit(c, "own", 40, 446, 1200, 62)
	panel(c, 40, 446, 1200, 62)
	focus(c, s, "own", 40, 446, 1200, 62, 12)
	if s.Owned {
		c.Box(60, 463, 28, 28, 6, Blue)
		tick(c, 74, 477, .9, White)
	} else {
		c.Box(60, 463, 28, 28, 6, C{30, 36, 50, 255})
		c.Edge(60, 463, 28, 28, 6, 2, Grey)
	}
	c.Text(Bold, 18, 106, 483, -1, White, "I own original physical copies of Gran Turismo 2 and Gran Turismo 4.")
	c.Text(Regular, 15.5, 40, 548, -1, Soft, "No disc data is sent from this PC. Your disc images and saves are not changed.")
	ok := s.Owned && s.Discs[0].State == "ok" && s.Discs[1].State == "ok"
	plain(c, s, "about", "About this mod", 40, 604, 180, 48)
	c.Pic("logo.png", 250, 610, 293, 35)
	primary(c, s, "next", "Next", 1040, 596, 200, 60, 34, ok)
	if !ok {
		c.Text(Regular, 15.5, 1020, 632, 1, Grey, s.missing())
	}
	footer(c)
}

func (s *State) missing() string {
	for _, d := range s.Discs {
		if d.State != "ok" {
			return "Missing: " + d.Name
		}
	}
	return "Confirm that you own the original copies"
}

func (s *State) place(c *Canvas) {
	scene(c, true)
	header(c, s, "Choose install folder", "")
	s.steps(c, 1)
	c.Text(Regular, 19, 40, 150, -1, Soft, "You can keep the default folder or choose another one.")
	panel(c, 40, 178, 1200, 104)
	c.Text(Bold, 15, 64, 212, -1, Blue, "Install folder")
	c.Text(Bold, 23, 64, 250, -1, White, c.Fit(Bold, 23, 900, s.Folder))
	plain(c, s, "folder", "Change folder", 1050, 206, 166, 48)
	for i, q := range [][2]string{{"Space needed", s.NeedStr}, {"Free on this drive", s.Free}, {"To download", s.Down}} {
		x := 40 + float64(i)*406
		panel(c, x, 304, 388, 96)
		c.Text(Bold, 15, x+24, 336, -1, Blue, q[0])
		c.Text(Title, 38, x+24, 380, -1, White, q[1])
	}
	c.Text(Regular, 16, 40, 440, -1, Soft, "Converting the Gran Turismo 4 cars and tracks takes the longest: about 20 minutes on a fast PC, up to 1.5 hours on a slow one.")
	c.Text(Regular, 16, 40, 464, -1, Soft, "You can use your PC during installation. If it is interrupted, it continues from the same point.")
	if s.Err != "" {
		c.Text(Bold, 17, 40, 520, -1, C{255, 104, 104, 255}, s.Err)
	} else if s.Slow != "" {
		c.Text(Bold, 17, 40, 520, -1, C{255, 190, 70, 255}, "This is "+s.Slow+". Installation is usually much faster on an internal SSD.")
	}
	plain(c, s, "back", "Back", 40, 604, 120, 48)
	c.Pic("logo.png", 250, 610, 293, 35)
	primary(c, s, "install", "Install", 1040, 596, 200, 60, 34, s.Err == "")
	footer(c)
}

func (s *State) notice(c *Canvas) {
	scene(c, true)
	header(c, s, "Work in progress", "")
	s.steps(c, 1)
	panel(c, 40, 140, 1200, 420)
	c.Box(40, 162, 5, 376, 2, Blue)
	y := c.Para(Title, 46, 84, 214, 1080, 54, White, "This mod is still in development and may contain bugs. Save regularly.")
	c.Para(Regular, 20, 84, y-4, 1080, 30, Soft, "Bugs are fixed in new versions. Your saves are backed up before every update.")
	c.Lines(1, Line, 84, 326, 1196, 326)
	c.Text(Title, 38, 84, 386, -1, White, "If you find a bug, please report it.")
	c.Para(Regular, 20, 84, 424, 640, 30, Soft, "Press Report a bug in the launcher and describe what happened. The technical details are added to the report file automatically. Reports help to fix bugs in the next versions.")
	// the row to look for, as it stands in the launcher
	c.Box(800, 384, 356, 62, 10, A(Blue, 46))
	c.Box(800, 394, 4, 42, 2, Blue)
	icon(c, "report", 838, 415, White)
	c.Text(Bold, 22, 868, 423, -1, White, "Report a bug")
	c.Text(Regular, 15, 978, 474, 0, Grey, "This button is in the launcher menu")
	plain(c, s, "back", "Back", 40, 604, 120, 48)
	c.Pic("logo.png", 250, 610, 293, 35)
	primary(c, s, "go", "Install", 980, 596, 260, 60, 34, true)
	footer(c)
}

func (s *State) report(c *Canvas) {
	header(c, s, "Report a bug", "")
	c.Text(Regular, 18, 40, 132, -1, Soft, "Describe the problem and attach the report file created by the launcher.")
	panel(c, 40, 156, 1200, 128)
	c.Text(Bold, 17, 64, 190, -1, Blue, "1. Type of problem")
	x := 64.0
	for i, t := range Topics {
		id := fmt.Sprintf("topic:%d", i)
		w := c.TextW(Bold, 16, t) + 32
		hit(c, id, x, 212, w, 46)
		focus(c, s, id, x, 212, w, 46, 9)
		if i == s.Topic {
			c.Grad(x, 212, w, 46, 9, C{104, 176, 255, 255}, C{46, 112, 214, 255})
		} else {
			c.Box(x, 212, w, 46, 9, C{46, 52, 66, 255})
		}
		c.Text(Bold, 16, x+w/2, 241, 0, White, t)
		x += w + 12
	}
	panel(c, 40, 298, 1200, 132)
	c.Text(Bold, 17, 64, 332, -1, Blue, "2. Send a report")
	if s.Email != "" {
		primary(c, s, "mail", "Write an e-mail", 64, 352, 240, 54, 30, true)
		plain(c, s, "copymail", "Copy the address", 320, 355, 180, 48)
		plain(c, s, "issue", "Use GitHub instead", 516, 355, 200, 48)
		c.Text(Regular, 15, 740, 374, -1, Soft, c.Fit(Regular, 15, 476, s.Email))
		c.Text(Regular, 15, 740, 396, -1, Grey, "GitHub requires an account. Reports there are public.")
	} else {
		primary(c, s, "issue", "Report on GitHub", 64, 352, 260, 54, 30, true)
		c.Text(Regular, 15, 346, 385, -1, Grey, "Requires a free GitHub account. Reports there are public.")
	}
	panel(c, 40, 444, 1200, 132)
	c.Text(Bold, 17, 64, 478, -1, Blue, "3. Attach the report file")
	c.Text(Regular, 16, 64, 508, -1, White, "The folder opens automatically. Drag the file into your message.")
	c.Text(Regular, 15, 64, 534, -1, Soft, "Contains: versions, Windows, graphics card, settings and logs.")
	c.Text(Regular, 15, 64, 556, -1, Soft, "Does not contain: your Windows user name, saves or disc data.")
	plain(c, s, "seereport", "View report", 836, 486, 180, 48)
	plain(c, s, "showreport", "Open folder", 1032, 486, 180, 48)
}

func (s *State) working(c *Canvas) {
	// All that stays the same until the next card is drawn once: the processor belongs to the converter.
	c.Keep(fmt.Sprint("working ", s.Card, lang.Get()), func() {
		scene(c, true)
		header(c, s, "Installing", "")
		s.steps(c, 2)
		s.card(c)
		c.Box(40, 594, 1200, 12, 6, C{38, 44, 58, 255})
		footer(c)
	})
	c.Text(Bold, 18, 40, 580, -1, White, s.Step)
	c.Text(Title, 34, 1240, 584, 1, White, fmt.Sprintf("%d%%", int(s.Progress*100)))
	if w := 1200 * s.Progress; w > 12 {
		c.Grad(40, 594, w, 12, 6, C{104, 176, 255, 255}, C{46, 112, 214, 255})
	}
	s.pulse(c)
	s.files(c)
}

// files shows what the converter writes right now, the newest name at the bottom.
func (s *State) files(c *Canvas) {
	if s.Quiet >= 2*time.Minute { // the advice above matters more
		return
	}
	for i, n := range s.Files {
		back := len(s.Files) - 1 - i
		col := []C{Soft, C{124, 132, 148, 255}, C{84, 92, 108, 255}}[min(back, 2)]
		c.Text(Regular, 13, 40, 680-float64(back)*15, -1, col, c.Fit(Regular, 13, 860, n))
	}
	if s.Made > 0 {
		t := "Files created: " + thousands(s.Made)
		if s.Over {
			t = "Files created: over " + thousands(s.Made)
		}
		c.Text(Bold, 14, 1240, 652, 1, Soft, t)
	}
	if s.Rate >= .05 {
		c.Text(Regular, 13, 1240, 672, 1, Grey, fmt.Sprintf("Disk activity: %.1f MB/s", s.Rate))
	}
}

func thousands(n int) string {
	t := fmt.Sprint(n)
	for i := len(t) - 3; i > 0; i -= 3 {
		t = t[:i] + "," + t[i:]
	}
	return t
}

// PulseLen is how many moments the little graph shows, one second each.
const PulseLen = 40

func minutes(d time.Duration) string {
	m := int(d.Minutes())
	switch {
	case m < 1:
		return "less than a minute"
	case m < 60:
		return fmt.Sprintf("%d min", m)
	}
	return fmt.Sprintf("%d h %d min", m/60, m%60)
}

// pulse is the line under the bar: what is going on, and proof that it is.
func (s *State) pulse(c *Canvas) {
	left, word, col := s.Left, "Elapsed time", C{88, 214, 141, 255}
	at := Soft
	switch {
	case s.Quiet >= 10*time.Minute:
		left, at = "The installation may have stopped. Close this window and start the installer again. It continues from the same point.", White
		word, col = "No progress for "+minutes(s.Quiet), Red
	case s.Quiet >= 2*time.Minute:
		left, at = "Check for a message from Windows or your antivirus behind this window. If there is none, please wait.", White
		word, col = "No progress for "+minutes(s.Quiet), C{255, 190, 70, 255}
	case s.Quiet >= 10*time.Second:
		word, col = "Waiting", Grey
	}
	if s.Quiet < 2*time.Minute {
		word += ": " + minutes(s.Ran)
	}
	c.Text(Regular, 15, 40, 628, -1, at, left)
	c.Text(Bold, 15, 1240, 628, 1, col, word)
	x := 1240 - c.TextW(Bold, 15, word) - 16 - PulseLen*4
	for i := 0; i < PulseLen; i++ {
		h, k := 2.0, C{58, 64, 78, 255}
		if j := i - PulseLen + len(s.Pulse); j >= 0 && s.Pulse[j] > .01 {
			h, k = 3+13*s.Pulse[j], col
		}
		c.Box(x+float64(i)*4, 630-h, 3, h, 0, k)
	}
}

func (s *State) card(c *Canvas) {
	panel(c, 40, 112, 1200, 440)
	c.Box(40, 134, 5, 396, 2, Blue)
	cards := Deck()
	k := cards[s.Card%len(cards)]
	k.Text = lang.T(k.Text)
	// Dots for a short set, a plain bar for a long one.
	n, at := float64(len(cards)), float64(s.Card%len(cards))
	if step := 16.0; n <= 60 {
		for i := range cards {
			col := C{58, 64, 78, 255}
			if i == s.Card%len(cards) {
				col = Blue
			}
			c.Box(640-n*step/2+float64(i)*step, 530, 8, 8, 4, col)
		}
	} else {
		c.Box(440, 532, 400, 4, 2, C{58, 64, 78, 255})
		w := max(400/n, 14)
		c.Box(440+(400-w)*at/(n-1), 531, w, 6, 3, Blue)
	}
	if k.Pic != "" {
		c.Text(Bold, 17, 84, 166, -1, Blue, "Did you know?")
		// The largest letters that fit: the card is read from the sofa too.
		title, body := 58.0, 25.0
		for body > 19 && 226+float64(len(c.Wrap(Title, title, 470, k.Title)))*title*1.08+float64(len(c.Wrap(Regular, body, 470, k.Text)))*body*1.38 > 520 {
			title, body = title-2, body-1
		}
		y := 226.0
		for _, l := range c.Wrap(Title, title, 470, k.Title) {
			c.Text(Title, title, 84, y, -1, White, l)
			y += title * 1.08
		}
		c.Para(Regular, body, 84, y+4, 470, body*1.38, Soft, k.Text)
		c.Pic(k.Pic, 590, 128, 620, 388)
		return
	}
	if k.Title != "" {
		c.Text(Bold, 17, 84, 166, -1, Blue, k.Title)
	}
	size, lead := 52.0, 62.0
	f, col := Title, White
	if len(k.Text) > 260 {
		size, lead, f, col = 22, 34, Regular, White
	} else if len(k.Text) > 160 {
		size, lead = 40, 50
	}
	t := strings.ReplaceAll(k.Text, "[email]", s.mail())
	lines := c.Wrap(f, size, 1080, t)
	y := 324 - float64(len(lines)-1)*lead/2 + size*.3
	for _, l := range lines {
		c.Text(f, size, 640, y, 0, col, l)
		y += lead
	}
}

func (s *State) mail() string {
	if s.Email == "" {
		return lang.T("the address on our GitHub page")
	}
	return s.Email
}

func (s *State) done(c *Canvas) {
	scene(c, false)
	header(c, s, "Installation complete", "")
	c.Para(Regular, 21, 40, 160, 440, 32, White, "The game is installed. A Danger to Manifold shortcut was added to your desktop.")
	c.Para(Regular, 17, 40, 300, 420, 26, Soft, "Updates are available in the launcher and do not change your saves. To report a bug, press Report a bug in the launcher.")
	primary(c, s, "play", "Play", 40, 396, 300, 84, 54, true)
	plain(c, s, "home", "Open the launcher", 40, 504, 200, 48)
	if s.Sweeping {
		c.Text(Regular, 15, 40, 596, -1, Soft, s.sweep())
	}
	footer(c)
}

func (s *State) failed(c *Canvas) {
	scene(c, true)
	header(c, s, "Installation failed", "")
	if s.Blocked != "" {
		s.blocked(c)
	} else {
		panel(c, 40, 140, 1200, 300)
		c.Para(Bold, 23, 72, 196, 1130, 34, White, s.Err)
		c.Para(Regular, 18, 72, 330, 1130, 28, Soft, "Your disc images and saves were not changed. Completed steps will not be repeated.")
	}
	primary(c, s, "retry", "Try again", 1040, 596, 200, 60, 34, true)
	plain(c, s, "log", "Open the log", 40, 604, 160, 48)
	plain(c, s, "discs", "Change disc images", 216, 604, 160, 48)
	plain(c, s, "report", "Report a bug", 392, 604, 160, 48)
	footer(c)
}

// blocked says what an antivirus did and how to check the file before letting it through. It never asks to turn the
// protection off.
func (s *State) blocked(c *Canvas) {
	panel(c, 40, 120, 1200, 440)
	c.Text(Title, 42, 72, 178, -1, White, "Your antivirus blocked a file of this mod.")
	c.Text(Bold, 18, 72, 212, -1, Blue, "File: "+s.Blocked)
	c.Para(Regular, 18, 72, 246, 1130, 27, Soft, "This may be a false alarm, because the program is new and has no digital signature yet.")
	y := 312.0
	for i, t := range []string{
		"Press Try again. The file is downloaded once more.",
		"If it is blocked again, update your antivirus. In Windows Security, choose Virus & threat protection, then Protection updates.",
		"If that does not help, press Release page, download the newest installer and run it. The installation continues from the same point.",
		"If the file is still blocked, press Report a bug and include the name of the file. Keep the protection turned on.",
	} {
		c.Text(Title, 30, 72, y+4, -1, Blue, fmt.Sprint(i+1))
		y = c.Para(Regular, 18, 104, y, 1090, 27, White, t) + 11
	}
	c.Text(Regular, 16, 72, 498, -1, Soft, "If you use a different antivirus, update it in its own window.")
	c.Para(Regular, 16, 72, 526, 1130, 24, Soft, "Your disc images and saves were not changed. Completed steps will not be repeated.")
	plain(c, s, "release", "Release page", 568, 604, 160, 48)
	plain(c, s, "security", "Windows Security", 744, 604, 226, 48)
}

func (s *State) page(c *Canvas) {
	scene(c, true)
	switch s.Screen {
	case Versions:
		header(c, s, "Older versions", "")
		c.Text(Regular, 18, 40, 132, -1, Soft, "Choose the version to start with Play. Your saves are backed up before every change.")
		y := 158.0
		for i, r := range s.Releases {
			if i > 5 {
				break
			}
			panel(c, 40, y, 1200, 66)
			c.Text(Title, 32, 64, y+45, -1, White, "Version "+r.Version)
			c.Text(Regular, 15, 220, y+41, -1, Grey, r.Date)
			if len(r.Notes) > 0 {
				c.Text(Regular, 16, 350, y+41, -1, Soft, c.Fit(Regular, 16, 640, r.Notes[0]))
			}
			switch {
			case r.Version == s.Version:
				c.Text(Bold, 16, 1216, y+41, 1, Blue, "In use")
			case s.Busy:
				c.Text(Bold, 16, 1216, y+41, 1, Grey, fmt.Sprintf("%d%%", int(s.Progress*100)))
			case r.Installed:
				plain(c, s, "use:"+r.Version, "Use this version", 1066, y+12, 150, 42)
			default:
				plain(c, s, "get:"+r.Version, "Download", 1066, y+12, 150, 42)
			}
			y += 74
		}
	case News:
		header(c, s, "What’s new", "")
		y := 134.0
		for _, r := range s.Releases {
			h := 60 + float64(len(r.Notes))*27
			if y+h > 588 {
				break
			}
			panel(c, 40, y, 1200, h)
			c.Text(Title, 30, 64, y+40, -1, White, "Version "+r.Version)
			c.Text(Regular, 15, 1216, y+38, 1, Grey, r.Date)
			for i, t := range r.Notes {
				c.Box(66, y+62+float64(i)*27, 6, 6, 3, Red)
				c.Text(Regular, 17, 84, y+70+float64(i)*27, -1, White, c.Fit(Regular, 17, 1110, t))
			}
			y += h + 14
		}
	case Graphics:
		header(c, s, "Graphics", "")
		c.Text(Regular, 18, 40, 132, -1, Soft, "Basic settings. More settings are available in the game under F10.")
		for i, o := range s.Options {
			y := 158 + float64(i)*78
			panel(c, 40, y, 1200, 68)
			c.Text(Bold, 19, 64, y+30, -1, White, o.Name)
			c.Text(Regular, 15, 64, y+52, -1, Grey, o.Help)
			id := "opt:" + o.Key
			hit(c, id+":-", 850, y+10, 48, 48)
			hit(c, id+":+", 1168, y+10, 48, 48)
			for _, q := range []struct{ id, t string }{{id + ":-", "‹"}, {id + ":+", "›"}} {
				x := 850.0
				if q.id[len(q.id)-1] == '+' {
					x = 1168
				}
				focus(c, s, q.id, x, y+10, 48, 48, 9)
				c.Box(x, y+10, 48, 48, 9, C{46, 52, 66, 255})
				if x < 900 {
					c.Lines(3, White, x+28, y+25, x+19, y+34, x+28, y+43)
				} else {
					c.Lines(3, White, x+20, y+25, x+29, y+34, x+20, y+43)
				}
			}
			c.Text(Bold, 18, 1033, y+40, 0, Blue, o.Labels[o.Cur])
		}
	case Saves:
		header(c, s, "Save backups", "")
		c.Text(Regular, 18, 40, 132, -1, Soft, "A backup is made before every update. You can also make one manually.")
		primary(c, s, "backup", "Back up now", 40, 154, 220, 54, 28, true)
		plain(c, s, "savefolder", "Open save folder", 280, 157, 190, 48)
		y := 230.0
		for i, b := range s.Backups {
			if i > 4 {
				break
			}
			panel(c, 40, y, 1200, 60)
			c.Text(Bold, 18, 64, y+37, -1, White, b)
			plain(c, s, fmt.Sprintf("restore:%d", i), "Restore", 1086, y+10, 130, 40)
			y += 68
		}
		if len(s.Backups) == 0 {
			c.Text(Regular, 17, 40, 256, -1, Grey, "No backups yet.")
		}
	case About:
		header(c, s, "About this mod", "")
		panel(c, 40, 118, 1200, 456)
		y := c.Para(Bold, 21, 72, 164, 1130, 32, White, Tagline)
		y = c.Para(Regular, 18, 72, y+12, 1130, 28, Soft, strings.ReplaceAll(lang.T(RightsText), "[email]", s.mail()))
		y = c.Para(Regular, 18, 72, y+12, 1130, 28, Soft, "Danger to Manifold is built on gt-2-pc by dubrovskiy-yevhen-stakelogic, shared under the MIT licence. The HD textures are downloaded from the gt-2-pc releases.")
		c.Para(Regular, 18, 72, y+12, 1130, 28, Soft, Legal)
	}
	if s.Screen == Report {
		s.report(c)
	}
	plain(c, s, "back", "Back", 40, 604, 120, 48)
	switch s.Screen {
	case Versions:
		t := "Updates: Stable"
		if s.Beta {
			t = "Updates: Beta"
		}
		plain(c, s, "channel", t, 1060, 604, 180, 48)
		c.Text(Regular, 15, 1044, 633, 1, Grey, "Beta versions are released earlier and may contain more bugs.")
	case Report:
		if s.Toast == "" {
			c.Text(Regular, 15, 180, 633, -1, Grey, "Thank you for the report.")
		}
		c.Pic("logo.png", 947, 610, 293, 35)
	case About:
		if s.Installed {
			plain(c, s, "uninstall", "Uninstall", 180, 604, 160, 48)
		}
		c.Pic("logo.png", 947, 610, 293, 35)
	}
	footer(c)
}
