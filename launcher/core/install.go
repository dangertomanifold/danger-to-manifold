// Package core does the work behind the launcher and the installer. Nothing here draws or talks to Windows.
package core

import (
	"encoding/json"
	"errors"
	"io"
	"os"
	"path/filepath"
	"sort"
	"strconv"
	"strings"
	"sync"
	"time"
)

// Conf is install.json, next to the launcher in the install folder.
type Conf struct {
	Version  string    // the version Play starts
	Previous string    // the one before it, to go back to
	Channel  string    // "stable" or "beta"
	Discs    [2]string // the disc images used, for a repair
	Owned    string    // when the player confirmed owning original copies
	Done     map[string]bool
	Windowed bool
	After    string // the step for the converted data that was done, see After
}

type Install struct {
	Root string
	mu   sync.Mutex
	conf Conf

	tools sync.Mutex // held by whoever uses or deletes the converter's folder
}

const confName = "install.json"

func Open(root string) (*Install, error) {
	in := &Install{Root: root, conf: Conf{Channel: "stable", Done: map[string]bool{}}}
	b, err := os.ReadFile(filepath.Join(root, confName))
	if errors.Is(err, os.ErrNotExist) {
		return in, nil
	}
	if err != nil {
		return nil, err
	}
	if json.Unmarshal(b, &in.conf) != nil {
		// A damaged file must not lock anybody out: what is on the disk says what is installed.
		in.conf = Conf{Channel: "stable"}
	}
	if in.conf.Done == nil {
		in.conf.Done = map[string]bool{}
	}
	if in.conf.Channel == "" {
		in.conf.Channel = "stable"
	}
	if l := in.Installed(); len(l) > 0 && !in.Has(in.conf.Version) {
		in.conf.Version = l[0].Version
	}
	return in, nil
}

// IsInstall tells whether a folder holds an installation that can at least open the launcher.
func IsInstall(root string) bool {
	_, err := os.Stat(filepath.Join(root, confName))
	return err == nil
}

func (in *Install) Conf() Conf {
	in.mu.Lock()
	defer in.mu.Unlock()
	c := in.conf
	c.Done = map[string]bool{}
	for k, v := range in.conf.Done {
		c.Done[k] = v
	}
	return c
}

func (in *Install) Change(f func(*Conf)) error {
	in.mu.Lock()
	defer in.mu.Unlock()
	f(&in.conf)
	b, _ := json.MarshalIndent(in.conf, "", " ")
	if err := os.MkdirAll(in.Root, 0o755); err != nil {
		return err
	}
	return WriteFile(filepath.Join(in.Root, confName), b)
}

// WriteFile replaces a file in one step, so a power cut leaves either the old one or the new one.
func WriteFile(path string, b []byte) error {
	f, err := os.CreateTemp(filepath.Dir(path), ".dtm-*")
	if err != nil {
		return err
	}
	_, err = f.Write(b)
	if err == nil {
		err = f.Sync()
	}
	if e := f.Close(); err == nil {
		err = e
	}
	if err == nil {
		err = os.Rename(f.Name(), path)
	}
	if err != nil {
		os.Remove(f.Name())
	}
	return err
}

func (in *Install) Path(p ...string) string { return filepath.Join(append([]string{in.Root}, p...)...) }
func (in *Install) Data() string            { return in.Path("data") }
func (in *Install) Saves() string           { return in.Path("data", "saves") }
func (in *Install) Program(v string) string { return in.Path("versions", v) }

func (in *Install) Has(v string) bool {
	if !ValidVersion(v) {
		return false
	}
	_, err := os.Stat(filepath.Join(in.Program(v), manifestName))
	return err == nil
}

// Installed lists the versions on the disk, newest first.
func (in *Install) Installed() []*Manifest {
	var out []*Manifest
	list, _ := os.ReadDir(in.Path("versions"))
	for _, e := range list {
		if !e.IsDir() || !ValidVersion(e.Name()) {
			continue
		}
		if m, err := readManifest(filepath.Join(in.Program(e.Name()), manifestName)); err == nil && m.Version == e.Name() {
			out = append(out, m)
		}
	}
	sort.Slice(out, func(i, j int) bool { return Newer(out[i].Version, out[j].Version) })
	return out
}

// ValidVersion: numbers and dots with an optional "-beta.2" tail. It is also a folder name, so nothing else is let in.
func ValidVersion(v string) bool {
	if v == "" || len(v) > 32 || v[0] < '0' || v[0] > '9' || strings.HasSuffix(v, ".") {
		return false
	}
	for _, r := range v {
		if !(r >= '0' && r <= '9' || r >= 'a' && r <= 'z' || r == '.' || r == '-') {
			return false
		}
	}
	return !strings.Contains(v, "..")
}

// Newer compares versions number by number; "1.2-beta.1" comes before "1.2".
func Newer(a, b string) bool {
	an, at, _ := strings.Cut(a, "-")
	bn, bt, _ := strings.Cut(b, "-")
	if c := compare(an, bn); c != 0 {
		return c > 0
	}
	if (at == "") != (bt == "") {
		return at == ""
	}
	return compare(at, bt) > 0
}

func compare(a, b string) int {
	x, y := strings.Split(a, "."), strings.Split(b, ".")
	for i := 0; i < len(x) || i < len(y); i++ {
		p, q := "0", "0"
		if i < len(x) {
			p = x[i]
		}
		if i < len(y) {
			q = y[i]
		}
		n, e1 := strconv.Atoi(p)
		m, e2 := strconv.Atoi(q)
		if e1 != nil || e2 != nil {
			if c := strings.Compare(p, q); c != 0 {
				return c
			}
			continue
		}
		if n != m {
			if n > m {
				return 1
			}
			return -1
		}
	}
	return 0
}

// Select makes another installed version the one Play starts, after a save backup.
func (in *Install) Select(v string) error {
	if !in.Has(v) {
		return errors.New("version " + v + " is not on this PC")
	}
	old := in.Conf().Version
	if old == v {
		return nil
	}
	if _, err := in.Backup("before version " + v); err != nil && !errors.Is(err, ErrNoSaves) {
		return err
	}
	return in.Change(func(c *Conf) { c.Previous, c.Version = old, v })
}

// Prune removes the oldest versions, never the one in use nor the one before it.
func (in *Install) Prune(keep int) {
	c := in.Conf()
	for i, m := range in.Installed() {
		if i >= keep && m.Version != c.Version && m.Version != c.Previous {
			os.RemoveAll(in.Program(m.Version))
		}
	}
}

type Log struct {
	mu sync.Mutex
	f  *os.File
}

func (in *Install) LogPath() string { return in.Path("logs", "install.log") }

func (in *Install) OpenLog() *Log {
	os.MkdirAll(in.Path("logs"), 0o755)
	if s, err := os.Stat(in.LogPath()); err == nil && s.Size() > 8<<20 {
		os.Rename(in.LogPath(), in.LogPath()+".old")
	}
	f, _ := os.OpenFile(in.LogPath(), os.O_CREATE|os.O_APPEND|os.O_WRONLY, 0o644)
	return &Log{f: f}
}

func (l *Log) Line(s string) {
	if l == nil || l.f == nil {
		return
	}
	l.mu.Lock()
	defer l.mu.Unlock()
	io.WriteString(l.f, time.Now().Format("2006-01-02 15:04:05 ")+s+"\r\n")
}

func (l *Log) Close() {
	if l != nil && l.f != nil {
		l.f.Close()
	}
}
