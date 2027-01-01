package core

import (
	"context"
	"os"
	"path/filepath"
	"strconv"
	"sync"
	"sync/atomic"
	"time"
)

// Sweep deletes what the conversion of the Gran Turismo 4 disc left behind: half a million small files, which takes
// minutes. Nobody has to wait for it, so it runs behind the launcher, and goes on at the next start when it is cut
// short. It only looks into the folders below and does nothing before the cars and tracks are in the game. Many of
// the files are linked into the game: deleting the name here leaves the other one alone.
// wait is asked before every file: it may hold the work up, and ends it with false.
func (in *Install) Sweep(wait func() bool, gone func(files int)) {
	if !in.GT4Ready() {
		return
	}
	in.tools.Lock()
	if from := in.Path("converter"); !in.Unfinished() { // out of the way at once, in case it is needed again
		os.Rename(from, in.Path("converter.old-"+strconv.FormatInt(time.Now().UnixNano(), 36)))
	}
	in.tools.Unlock()
	for _, p := range in.leftovers() {
		if !clearOut(p, wait, gone) {
			return
		}
	}
}

func (in *Install) leftovers() (out []string) {
	for _, q := range [][]string{{"versions", "*", "work"}, {"converter.old-*"}, {"data", ".gt4-stage-*"}} {
		l, _ := filepath.Glob(in.Path(q...))
		out = append(out, l...)
	}
	return
}

// Leftovers tells whether there is anything for Sweep to do.
func (in *Install) Leftovers() bool {
	_, err := os.Stat(in.Path("converter"))
	return in.GT4Ready() && (len(in.leftovers()) > 0 || err == nil && !in.Unfinished())
}

// clearOut deletes a folder, a few files at a time, and says how many are gone so far. Links are deleted, never
// followed. A file that is in use stays for the next time.
func clearOut(root string, wait func() bool, gone func(files int)) bool {
	if i, err := os.Lstat(root); err != nil || !i.IsDir() {
		return true // not ours
	}
	ctx, stop := context.WithCancel(context.Background())
	defer stop()
	var n atomic.Int64
	type job struct {
		path string
		wg   *sync.WaitGroup
	}
	jobs := make(chan job, 256)
	var all sync.WaitGroup
	for i := 0; i < 4; i++ {
		all.Add(1)
		go func() {
			defer all.Done()
			for j := range jobs {
				if ctx.Err() == nil && !wait() {
					stop()
				}
				if ctx.Err() == nil && os.Remove(j.path) == nil {
					if k := n.Add(1); k%100 == 0 {
						gone(100)
					}
				}
				j.wg.Done()
			}
		}()
	}
	var walk func(dir string)
	walk = func(dir string) {
		d, err := os.Open(dir)
		if err != nil {
			return
		}
		var wg sync.WaitGroup
		var dirs []string
		for ctx.Err() == nil {
			l, err := d.ReadDir(1000)
			for _, e := range l {
				p := filepath.Join(dir, e.Name())
				if e.IsDir() {
					dirs = append(dirs, p)
				} else {
					wg.Add(1)
					jobs <- job{p, &wg}
				}
			}
			if err != nil {
				break // the end, or a folder that cannot be read
			}
		}
		d.Close()
		for _, p := range dirs {
			if ctx.Err() != nil {
				break
			}
			walk(p)
		}
		wg.Wait()
		if ctx.Err() == nil {
			os.Remove(dir)
		}
	}
	walk(root)
	close(jobs)
	all.Wait()
	return ctx.Err() == nil
}
