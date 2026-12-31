package core

import (
	"errors"
	"os"
	"strings"
)

// The game reads settings.txt first and settings.txt.overlay after it, so a choice made here goes to both.
func (in *Install) settingsFiles() []string {
	p := in.Path("data", "saves", "simulation", "settings.txt")
	return []string{p, p + ".overlay"}
}

// Setting returns the value in effect, or "" when the game's own default applies.
func (in *Install) Setting(key string) string {
	v := ""
	for _, p := range in.settingsFiles() {
		b, _ := os.ReadFile(p)
		for _, l := range strings.Split(string(b), "\n") {
			if k, q, ok := strings.Cut(strings.TrimRight(l, "\r"), "="); ok && k == key {
				v = q
			}
		}
	}
	return v
}

// SetSetting changes one line and leaves every other one alone.
func (in *Install) SetSetting(key, value string) error {
	for i, p := range in.settingsFiles() {
		b, err := os.ReadFile(p)
		if errors.Is(err, os.ErrNotExist) {
			if i == 0 {
				continue
			}
			if err = os.MkdirAll(in.Path("data", "saves", "simulation"), 0o755); err != nil {
				return err
			}
			b = []byte("# Live overlay preferences; separate from earned progress.\n")
		} else if err != nil {
			return err
		}
		lines, hit := strings.Split(strings.TrimRight(string(b), "\n"), "\n"), false
		for j, l := range lines {
			if k, _, ok := strings.Cut(l, "="); ok && k == key {
				end := ""
				if strings.HasSuffix(l, "\r") {
					end = "\r"
				}
				lines[j], hit = key+"="+value+end, true
			}
		}
		if !hit {
			lines = append(lines, key+"="+value)
		}
		if err := WriteFile(p, []byte(strings.Join(lines, "\n")+"\n")); err != nil {
			return err
		}
	}
	return nil
}
