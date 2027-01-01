package core

import (
	"errors"
	"io/fs"
	"os"
	"path/filepath"
	"strings"
)

// removable lists what the installer made, and nothing else that may lie in the folder. Backups are not in it, and a
// folder that holds one of the player's disc images is left alone.
func (in *Install) removable() []string {
	var out []string
	add := func(p string) {
		if _, err := os.Lstat(p); err != nil {
			return
		}
		for _, d := range in.Conf().Discs {
			if d != "" && strings.HasPrefix(strings.ToLower(filepath.Clean(d))+string(filepath.Separator), strings.ToLower(p)+string(filepath.Separator)) {
				return
			}
		}
		out = append(out, p)
	}
	list, _ := os.ReadDir(in.Data())
	for _, e := range list {
		add(in.Path("data", e.Name()))
	}
	for _, n := range []string{"versions", "converter", "logs", LauncherFile, LauncherFile + ".old"} {
		add(in.Path(n))
	}
	return out
}

// Weight is how many bytes Remove frees, and in how many files.
func (in *Install) Weight() (n int64, files int) {
	for _, p := range in.removable() {
		filepath.WalkDir(p, func(_ string, d fs.DirEntry, err error) error {
			if err == nil && !d.IsDir() {
				files++
			}
			if err == nil && d.Type().IsRegular() {
				if s, err := d.Info(); err == nil {
					n += s.Size()
				}
			}
			return nil
		})
	}
	return
}

// Busy tells whether the game or the launcher of this installation runs: Windows refuses to open a running program
// for writing.
func (in *Install) Busy() bool {
	l, _ := filepath.Glob(in.Path("versions", "*", "tools", "*.exe"))
	for _, p := range append(l, in.Path(LauncherFile)) {
		f, err := os.OpenFile(p, os.O_RDWR, 0)
		if err == nil {
			f.Close()
		} else if !errors.Is(err, os.ErrNotExist) {
			return true
		}
	}
	return false
}

// Remove backs the saves up, reads the copy back and then deletes the installation. Without a good copy nothing is
// deleted. install.json goes last, so a removal that was broken off can be started again. left is true when some files
// could not be deleted. gone hears about the files that were deleted, some at a time and from several threads.
func (in *Install) Remove(gone func(files int)) (c Copy, left bool, err error) {
	c, err = in.Backup("uninstall")
	if err != nil && !errors.Is(err, ErrNoSaves) {
		return c, true, err
	}
	for _, p := range in.removable() {
		clearOut(p, func() bool { return true }, gone) // several files at once
		if os.RemoveAll(p) != nil {
			left = true
		}
	}
	if !left {
		os.Remove(in.Path(confName))
		os.Remove(in.Data()) // these two only when empty
		os.Remove(in.Root)
	}
	return c, left, nil
}
