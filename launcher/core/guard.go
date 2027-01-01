package core

import (
	"errors"
	"os"
	"path/filepath"
	"strings"
	"syscall"
)

// Guarded tells whether an antivirus refused a file. Windows has two codes for it: ERROR_VIRUS_INFECTED and
// ERROR_VIRUS_DELETED. The sentence that comes with them is in the language of the PC, so the codes are what counts.
func Guarded(err error) bool {
	var n syscall.Errno
	if errors.As(err, &n) && (n == 225 || n == 226) {
		return true
	}
	return err != nil && strings.Contains(strings.ToLower(err.Error()), "virus or potentially unwanted")
}

// BlockedFile names the file an antivirus refused, or is empty when something else went wrong.
func BlockedFile(err error) string {
	var p *os.PathError
	switch {
	case !Guarded(err):
		return ""
	case errors.As(err, &p):
		return filepath.Base(filepath.FromSlash(strings.ReplaceAll(p.Path, `\\`, "/")))
	}
	return "?"
}

// SpareMissing tells whether the version has lost its copy of the launcher, or cannot open it. That copy is only for
// renewing the launcher in the install folder. The game and the launcher that is running do not need it, so nobody's
// installation stops because of it. It is never used without being whole: a copy that can be read is still checked.
func (in *Install) SpareMissing(v string) bool {
	_, err := FileSum(filepath.Join(in.Program(v), LauncherFile))
	return err != nil && (errors.Is(err, os.ErrNotExist) || Guarded(err))
}
