package core

import (
	"archive/zip"
	"errors"
	"fmt"
	"io"
	"io/fs"
	"os"
	"path/filepath"
	"sort"
	"strings"
	"time"
)

var ErrNoSaves = errors.New("there are no saves yet")

type Copy struct {
	Path   string
	When   time.Time
	Reason string
}

func (c Copy) Label() string {
	s := c.When.Format("2 January 2006, 15:04")
	if c.Reason != "" {
		s += "   " + strings.ToUpper(c.Reason[:1]) + c.Reason[1:]
	}
	return s
}

const stamp = "2006-01-02 15-04-05"

func (in *Install) Backups() []Copy {
	var out []Copy
	list, _ := os.ReadDir(in.Path("backups"))
	for _, e := range list {
		n, ok := strings.CutSuffix(e.Name(), ".zip")
		if !ok || len(n) < len(stamp) {
			continue
		}
		t, err := time.ParseInLocation(stamp, n[:len(stamp)], time.Local)
		if err != nil {
			continue
		}
		out = append(out, Copy{in.Path("backups", e.Name()), t, strings.TrimSpace(n[len(stamp):])})
	}
	sort.SliceStable(out, func(i, j int) bool { return out[i].When.After(out[j].When) })
	return out
}

// Backup zips the whole save folder, reads the zip back and only then gives it its name.
func (in *Install) Backup(reason string) (Copy, error) {
	src := in.Saves()
	var files []string
	err := filepath.WalkDir(src, func(p string, d fs.DirEntry, err error) error {
		if err != nil {
			return err
		}
		if d.Type().IsRegular() {
			files = append(files, p)
		}
		return nil
	})
	if errors.Is(err, os.ErrNotExist) || err == nil && len(files) == 0 {
		return Copy{}, ErrNoSaves
	}
	if err != nil {
		return Copy{}, err
	}
	if err := os.MkdirAll(in.Path("backups"), 0o755); err != nil {
		return Copy{}, err
	}
	now := time.Now().Truncate(time.Second)
	c := Copy{When: now, Reason: reason}
	for {
		c.Path = in.Path("backups", c.When.Format(stamp)+" "+reason+".zip")
		if _, err := os.Stat(c.Path); err != nil {
			break
		}
		c.When = c.When.Add(time.Second)
	}
	f, err := os.CreateTemp(in.Path("backups"), ".making-*")
	if err != nil {
		return Copy{}, err
	}
	defer os.Remove(f.Name())
	z := zip.NewWriter(f)
	for _, p := range files {
		if err = addFile(z, src, p); err != nil {
			break
		}
	}
	if e := z.Close(); err == nil {
		err = e
	}
	if err == nil {
		err = f.Sync()
	}
	if e := f.Close(); err == nil {
		err = e
	}
	if err == nil {
		err = readBack(f.Name(), len(files))
	}
	if err == nil {
		err = os.Rename(f.Name(), c.Path)
	}
	if err != nil {
		return Copy{}, fmt.Errorf("the saves could not be backed up: %w", err)
	}
	// Automatic copies would pile up for ever; the player's own ones are never removed.
	n := 0
	for _, b := range in.Backups() {
		if strings.HasPrefix(b.Reason, "before ") {
			if n++; n > 15 {
				os.Remove(b.Path)
			}
		}
	}
	return c, nil
}

func addFile(z *zip.Writer, root, p string) error {
	s, err := os.Stat(p)
	if err != nil {
		return err
	}
	h, err := zip.FileInfoHeader(s)
	if err != nil {
		return err
	}
	rel, err := filepath.Rel(root, p)
	if err != nil {
		return err
	}
	h.Name, h.Method = filepath.ToSlash(rel), zip.Deflate
	w, err := z.CreateHeader(h)
	if err != nil {
		return err
	}
	f, err := os.Open(p)
	if err != nil {
		return err
	}
	defer f.Close()
	_, err = io.Copy(w, f)
	return err
}

func readBack(path string, want int) error {
	z, err := zip.OpenReader(path)
	if err != nil {
		return err
	}
	defer z.Close()
	if len(z.File) != want {
		return errors.New("some files are missing from the copy")
	}
	for _, e := range z.File {
		r, err := e.Open()
		if err != nil {
			return err
		}
		_, err = io.Copy(io.Discard, r) // the zip's own checksum is compared at the end
		r.Close()
		if err != nil {
			return err
		}
	}
	return nil
}

// Restore puts a backup in place of the saves. The saves as they are now are backed up first.
func (in *Install) Restore(c Copy) error {
	if err := func() error {
		z, err := zip.OpenReader(c.Path)
		if err != nil {
			return err
		}
		n := len(z.File)
		z.Close()
		return readBack(c.Path, n)
	}(); err != nil {
		return fmt.Errorf("this backup is damaged: %w", err)
	}
	stage, old := in.Path("data", ".saves-new"), in.Path("data", ".saves-old")
	if err := os.RemoveAll(stage); err != nil {
		return err
	}
	defer os.RemoveAll(stage)
	z, err := zip.OpenReader(c.Path)
	if err != nil {
		return err
	}
	defer z.Close()
	if err := os.MkdirAll(stage, 0o755); err != nil {
		return err
	}
	for _, e := range z.File {
		if !filepath.IsLocal(filepath.FromSlash(e.Name)) || !e.Mode().IsRegular() {
			return errors.New("this backup is damaged")
		}
		if err := unzip(e, filepath.Join(stage, filepath.FromSlash(e.Name))); err != nil {
			return err
		}
	}
	if _, err := in.Backup("before restore"); err != nil && !errors.Is(err, ErrNoSaves) {
		return err
	}
	if err := os.RemoveAll(old); err != nil {
		return err
	}
	if err := os.Rename(in.Saves(), old); err != nil && !errors.Is(err, os.ErrNotExist) {
		return err
	}
	if err := os.Rename(stage, in.Saves()); err != nil {
		os.Rename(old, in.Saves())
		return err
	}
	os.RemoveAll(old)
	return nil
}

func unzip(e *zip.File, to string) error {
	if err := os.MkdirAll(filepath.Dir(to), 0o755); err != nil {
		return err
	}
	r, err := e.Open()
	if err != nil {
		return err
	}
	defer r.Close()
	d, err := os.Create(to)
	if err != nil {
		return err
	}
	_, err = io.Copy(d, r)
	if x := d.Close(); err == nil {
		err = x
	}
	if err == nil {
		os.Chtimes(to, e.Modified, e.Modified)
	}
	return err
}
