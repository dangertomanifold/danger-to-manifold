package core

import (
	"context"
	"errors"
	"os"
	"path/filepath"
	"strings"
)

// A version may bring a step of its own for the converted data: what an earlier converter did not make yet. It runs
// after a new conversion and after an update, once for every number in its .version file, so that nobody has to
// convert the discs again. The game starts without it too.
const afterStep = "finish-gt4-data"

// ErrNoGT4 means that the step waits for the player to put the disc image back.
var ErrNoGT4 = errors.New("the Gran Turismo 4 disc image is missing")

func (in *Install) afterWanted() (script, number string) {
	v := in.Conf().Version
	if v == "" || !in.GT4Ready() {
		return "", ""
	}
	p := filepath.Join(in.Program(v), "scripts", afterStep)
	b, err := os.ReadFile(p + ".version")
	if err != nil {
		return "", ""
	}
	if number = strings.TrimSpace(string(b)); number == "" || in.Conf().After == number {
		return "", ""
	}
	return p + ".ps1", number
}

// Unfinished tells whether the converted data still needs the step of the version in use.
func (in *Install) Unfinished() bool { s, _ := in.afterWanted(); return s != "" }

// After runs the step when it is needed. say gets what the step tells the player.
func (in *Install) After(ctx context.Context, log *Log, say func(string)) error {
	script, number := in.afterWanted()
	if script == "" {
		return nil
	}
	in.tools.Lock() // Sweep must not take the converter's folder away now
	defer in.tools.Unlock()
	c := in.Conf()
	if _, err := os.Stat(c.Discs[1]); err != nil {
		return ErrNoGT4
	}
	args := []string{"-NoProfile", "-NonInteractive", "-STA", "-ExecutionPolicy", "Bypass", "-File", script,
		"-Runtime", in.Data(), "-ToolsRoot", in.Path("converter")}
	for i, name := range []string{"-Gt2", "-Iso"} {
		if _, err := os.Stat(c.Discs[i]); err == nil {
			args = append(args, name, c.Discs[i])
		}
	}
	s := &Setup{In: in, Log: log}
	err := s.run(ctx, in.Program(c.Version), func(l string) {
		if t, ok := strings.CutPrefix(l, "== "); ok {
			say(strings.TrimSpace(t))
		}
	}, shell(), args...)
	if err != nil {
		return err
	}
	return in.Change(func(c *Conf) { c.After = number })
}
