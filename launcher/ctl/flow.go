package ctl

import (
	"regexp"
	"strings"
	"sync"
)

// flow keeps the last few files that really appeared in the folder of the game, and how many there were.
type flow struct {
	mu   sync.Mutex
	last []string
	n    int
	over bool
}

// The folders that only matter to the converter.
var reWork = regexp.MustCompile(`^(versions/[^/]+/work/[^/]+/|versions/[^/]+/|data/\.gt4-stage-[^/]+/)`)

// Unfinished tells names that are given up for the real one as soon as the file is complete.
func Unfinished(n string) bool {
	n = strings.ToLower(n)
	return strings.HasSuffix(n, ".tmp") || strings.HasSuffix(n, ".partial") || strings.HasSuffix(n, ".part")
}

func (f *flow) wrote(n string, lost bool) {
	n = strings.ReplaceAll(n, `\`, "/")
	f.mu.Lock()
	defer f.mu.Unlock()
	f.over = f.over || lost
	if n == "" || Unfinished(n) || strings.HasPrefix(n, "logs/") {
		return
	}
	if !strings.Contains(n, "/.gt4-stage-") { // moved into the game, not made anew
		f.n++
	}
	if f.last = append(f.last, n); len(f.last) > 64 {
		f.last = append(f.last[:0], f.last[len(f.last)-3:]...)
	}
}

func (f *flow) now() (last []string, n int, over bool) {
	f.mu.Lock()
	defer f.mu.Unlock()
	for _, p := range f.last[max(0, len(f.last)-3):] {
		last = append(last, reWork.ReplaceAllString(p, ""))
	}
	return last, f.n, f.over
}
