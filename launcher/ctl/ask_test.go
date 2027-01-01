package ctl

import (
	"testing"

	"dtm/app"
	"dtm/core"
)

type quiet struct {
	Host
	started int
}

func (h *quiet) Redraw() {}

func TestUpdateIsRecommendedOnce(t *testing.T) {
	in, err := core.Open(t.TempDir())
	if err != nil {
		t.Fatal(err)
	}
	fresh := func(u *app.Release) *Ctl { c := &Ctl{Host: &quiet{}, in: in}; c.s.Update = u; return c }
	// Not known, offline or still looking: Play goes straight on (here it stops at the missing game files).
	c := fresh(nil)
	c.Click("play")
	if c.s.Screen != app.Home || c.s.Toast == "" {
		t.Fatal(c.s.Screen, c.s.Toast)
	}
	c = fresh(&app.Release{Version: "1.1"})
	c.Click("play")
	if c.s.Screen != app.Ask || c.s.Focus != "update" || c.s.Toast != "" {
		t.Fatal(c.s.Screen, c.s.Focus, c.s.Toast)
	}
	c.Back()
	if c.s.Screen != app.Home {
		t.Fatal("Back leaves the question")
	}
	c.Click("play")
	if c.s.Screen != app.Home || c.s.Toast == "" {
		t.Fatal("asked twice")
	}
	c = fresh(&app.Release{Version: "1.1"})
	c.Click("play")
	c.Click("playnow")
	if c.s.Screen != app.Home || c.s.Toast == "" {
		t.Fatal("Play without updating must start the game")
	}
	c = fresh(&app.Release{Version: "1.1"})
	c.Click("play")
	c.Click("update") // no manifest here, so only the page changes
	if c.s.Screen != app.Home || c.s.Toast != "" {
		t.Fatal(c.s.Screen, c.s.Toast)
	}
}
