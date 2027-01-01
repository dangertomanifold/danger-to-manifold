// Shots draws every screen to PNG with example data, for checking the look.
package main

import (
	"dtm/lang"
	"image/png"
	"math"
	"os"
	"time"

	"dtm/app"
	"dtm/ui"
)

func main() {
	out := os.Args[1]
	w, h := 1920, 1080
	if len(os.Args) > 2 {
		w, h = 1280, 720
	}
	v1 := app.Release{Version: "1.1", Date: "14 January 2027", Installed: true, Notes: []string{"Pick how good your rivals are: easy, normal or hard", "Qualify for a better place on the grid", "Fuel needle moves smoothly"}}
	v0 := app.Release{Version: "1.0", Date: "2 January 2027", Installed: true, Notes: []string{"Tuning shop, dyno and ECU maps", "Used cars with hidden faults and an OBD scanner", "Street physics for those who like to slide", "Photo mode, achievements and a new city map"}}
	s := app.State{Version: "1.1", Releases: []app.Release{v1, v0}, Update: &app.Release{Version: "1.2"}, UpdSize: "24 MB download", Backup: "Today, 19:40",
		Backups: []string{"31 December 2026, 19:40", "30 December 2026, 21:12"}, Folder: `C:\Games\Danger to Manifold`, Free: "212 GB", NeedStr: "18 GB", Down: "1.6 GB",
		Options: []app.Option{{Key: "a", Name: "Display mode", Help: "Full screen looks best on a TV.", Labels: []string{"Full screen"}}, {Key: "b", Name: "Anti-aliasing", Help: "Choose a lower resolution if the game runs slowly.", Labels: []string{"4x"}}}}
	s.Discs = [2]app.Disc{{Name: "Gran Turismo 2", Need: "Simulation disc, USA v1.2. Files: BIN and CUE", Path: `D:\Discs\GT2 Simulation (USA) (v1.2).bin`, State: "ok"},
		{Name: "Gran Turismo 4", Need: "USA v1.01. File: ISO", Path: `D:\Discs\GT4 (USA) (v1.01).iso`, State: "ok"}}
	s.Owned = true
	if os.Getenv("DTM_LANG") != "" {
		lang.Set(os.Getenv("DTM_LANG"))
	}
	c := ui.New()
	shot := func(n string, q app.Screen, focus string) {
		s.Screen, s.Focus = q, focus
		c.Begin(w, h)
		s.Draw(c)
		f, _ := os.Create(out + "/" + n + ".png")
		png.Encode(f, c.Img)
		f.Close()
	}
	shot("launcher", app.Home, "versions")
	u := s.Update
	s.Update, s.Toast = nil, "You have the newest version."
	shot("launcher-newest", app.Home, "check")
	s.Update, s.Toast = u, ""
	shot("ask", app.Ask, "update")
	shot("versions", app.Versions, "")
	shot("news", app.News, "")
	shot("graphics", app.Graphics, "")
	shot("saves", app.Saves, "")
	shot("about", app.About, "")
	shot("report-nomail", app.Report, "")
	s.Email = "dangertomanifold.mod@gmail.com"
	shot("report", app.Report, "topic:1")
	shot("inst-1-discs", app.Discs, "next")
	s.Discs[1] = app.Disc{Name: "Gran Turismo 4", Need: "USA v1.01. File: ISO", State: "bad", Note: "This is the European version. The mod needs the American disc, marked SCUS-97328 and v1.01."}
	s.Owned = false
	shot("inst-1-bad", app.Discs, "")
	s.Slow = "a hard disk"
	shot("inst-2-folder", app.Place, "")
	shot("inst-2-notice", app.Notice, "go")
	s.Progress, s.Step, s.Left = .69, "Converting car bodies, colours and interiors", "Step 3 of 4. Cars: 120 of 640. This step takes the longest. Antivirus scanning can slow it down."
	s.Ran = 41 * time.Minute
	for i := 0; i < 40; i++ {
		s.Pulse = append(s.Pulse, .5+.4*math.Sin(float64(i)*.7))
	}
	s.Files = []string{"modelsets/gt4/nr32n/body.gltf.gz", "modelsets/gt4/nr32n/cockpit.gltf.gz", "modelsets/gt4/nr32n/textures/0.12.png"}
	s.Made, s.Rate = 18342, 23.4
	s.Card = 2
	shot("inst-3-early", app.Working, "")
	s.Card = 1
	shot("inst-3-tip", app.Working, "")
	s.Card = 0
	shot("inst-3-vision", app.Working, "")
	s.Quiet = 3 * time.Minute
	shot("inst-3-quiet", app.Working, "")
	s.Quiet = 12 * time.Minute
	shot("inst-3-stuck", app.Working, "")
	s.Quiet = 0
	s.Card = 7
	shot("inst-3-words", app.Working, "")
	s.Card = len(app.Cards) - 2
	shot("inst-3-rights", app.Working, "")
	shot("inst-4-ready", app.Done, "play")
	s.Err = "Your drive ran out of space while the tracks were being prepared. Free about 6 GB and press Try again."
	shot("failed", app.Failed, "")
	s.Blocked = "DangerToManifold.exe"
	shot("blocked", app.Failed, "retry")
	s.Blocked = ""
}
