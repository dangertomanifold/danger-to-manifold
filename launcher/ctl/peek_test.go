package ctl

import (
	"fmt"
	"net/http"
	"net/http/httptest"
	"strings"
	"sync/atomic"
	"testing"
	"time"

	"dtm/app"
	"dtm/core"
)

// A release that comes out while the launcher is open shows up without opening it again.
func TestUpdatesAreSeenWhileOpen(t *testing.T) {
	var version atomic.Value
	var asked atomic.Int32
	version.Store("1.1")
	srv := httptest.NewServer(http.HandlerFunc(func(w http.ResponseWriter, r *http.Request) {
		asked.Add(1)
		v := version.Load().(string)
		if v == "" {
			http.Error(w, "gone", 500)
			return
		}
		fmt.Fprintf(w, `{"format":1,"version":"%s","tag":"v%s","files":[{"path":"a.txt","size":1,"sha256":"%s","release":"v1","asset":"a.gz"}]}`, v, v, strings.Repeat("0", 64))
	}))
	defer srv.Close()
	old := core.Feed
	core.Feed = srv.URL
	defer func() { core.Feed = old }()
	in, err := core.Open(t.TempDir())
	if err != nil {
		t.Fatal(err)
	}
	in.Change(func(q *core.Conf) { q.Version = "1.1" })
	c := &Ctl{Host: &quiet{}, in: in}
	state := func() app.State { c.mu.Lock(); defer c.mu.Unlock(); return c.s }
	until := func(what string, f func(s app.State) bool) {
		t.Helper()
		for i := 0; i < 300; i++ {
			if f(state()) {
				return
			}
			time.Sleep(10 * time.Millisecond)
		}
		t.Fatal(what)
	}
	c.Peek(0)
	if asked.Load() != 0 {
		t.Fatal("nothing is looked up before the launcher itself did, as in the installer")
	}
	c.look()
	if state().Update != nil {
		t.Fatal("1.1 is installed")
	}
	version.Store("1.2")
	c.Peek(Often)
	c.change(func(s *app.State) { s.Running = true })
	c.Peek(0)
	c.change(func(s *app.State) { s.Running, s.Busy = false, true })
	c.Peek(0)
	c.change(func(s *app.State) { s.Busy = false })
	time.Sleep(50 * time.Millisecond)
	if asked.Load() != 1 {
		t.Fatal("too early, in a game or in an update:", asked.Load())
	}
	c.Peek(0)
	until("1.2 is not shown", func(s app.State) bool { return s.Update != nil && s.Update.Version == "1.2" })
	if state().Toast != "" {
		t.Fatal("the look in the background is silent")
	}
	// Recommended once for each version.
	if !c.recommend() || c.recommend() {
		t.Fatal("1.2 is recommended once")
	}
	c.Back()
	version.Store("1.3")
	c.Click("check")
	until("1.3 is not shown", func(s app.State) bool { return !s.Checking && s.Update != nil && s.Update.Version == "1.3" })
	if !c.recommend() {
		t.Fatal("1.3 is new")
	}
	c.Back()
	// Without an answer the known update stays, and the button says what is wrong.
	version.Store("")
	c.Click("check")
	until("no word about the connection", func(s app.State) bool { return strings.HasPrefix(s.Toast, "Could not check") })
	if state().Update == nil {
		t.Fatal("the update got lost")
	}
	version.Store("1.1")
	c.Click("check")
	until("no word that all is well", func(s app.State) bool { return s.Toast == "You have the newest version." && s.Update == nil })
}
