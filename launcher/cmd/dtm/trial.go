//go:build windows

package main

import (
	"net"
	"net/http"
	"os"
	"path/filepath"

	"dtm/core"
)

// trial serves the "release" folder next to the installer. Only a build made with Feed=local does this: it lets a
// release be tried on a real PC before anything is published.
func trial(self string) {
	if core.Feed != "local" {
		return
	}
	core.Feed, core.List = "http://127.0.0.1:1", "http://127.0.0.1:1"
	dir := filepath.Join(filepath.Dir(self), "release")
	if _, err := os.Stat(dir); err != nil {
		return // the installed launcher: no updates in a trial
	}
	if l, err := net.Listen("tcp", "127.0.0.1:0"); err == nil {
		core.Feed = "http://" + l.Addr().String()
		core.List = core.Feed + "/list.json"
		go http.Serve(l, http.FileServer(http.Dir(dir)))
	}
}
