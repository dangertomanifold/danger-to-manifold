// Release makes the files of one GitHub release. It uploads nothing.
package main

import (
	"flag"
	"fmt"
	"os"
	"strings"
	"time"

	"dtm/release"
)

func main() {
	var o release.Options
	var notes, polish string
	flag.StringVar(&o.Program, "program", "", "folder with the finished Windows program")
	flag.StringVar(&o.Launcher, "launcher", "", "DangerToManifold.exe")
	flag.StringVar(&o.Previous, "previous", "", "manifest.json of the release before (empty only for the first one)")
	flag.StringVar(&o.Out, "out", "", "new folder for the release files")
	flag.StringVar(&o.Version, "version", "", "for example 1.0 or 1.1-beta.1")
	flag.StringVar(&o.Date, "date", time.Now().Format("2 January 2006"), "shown in What's new")
	flag.StringVar(&notes, "notes", "", "text file, one short line for each change")
	flag.StringVar(&polish, "notes-pl", "", "the same in Polish (optional)")
	flag.StringVar(&o.Contact, "contact", "", "the mod's own public e-mail")
	flag.BoolVar(&o.Beta, "beta", false, "for the Beta channel; mark the GitHub release as a pre-release")
	flag.Parse()
	b, err := os.ReadFile(notes)
	if err == nil {
		lines := func(b []byte) (out []string) {
			for _, l := range strings.Split(string(b), "\n") {
				if l = strings.TrimSpace(l); l != "" {
					out = append(out, l)
				}
			}
			return
		}
		o.Notes = lines(b)
		if polish != "" {
			if b, err = os.ReadFile(polish); err != nil {
				fmt.Fprintln(os.Stderr, "release:", err)
				os.Exit(1)
			}
			o.Polish = lines(b)
		}
		o.Textures = release.HD
		m, e := release.Build(o)
		if err = e; err == nil {
			fmt.Printf("Release %s is in %s. Tag: %s. Upload every file from that folder.\n", m.Version, o.Out, m.Tag)
			return
		}
	}
	fmt.Fprintln(os.Stderr, "release:", err)
	os.Exit(1)
}
