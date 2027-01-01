// Package lang holds the Polish texts. The program is written in English; every text is looked up when it is drawn.
package lang

import (
	_ "embed"
	"os"
	"path/filepath"
	"regexp"
	"sort"
	"strings"
	"sync"
)

//go:embed pl.txt
var file string

type form struct {
	re *regexp.Regexp
	pl []string // the pieces around what is filled in
}

var (
	mu    sync.Mutex
	cur   = "en"
	exact = map[string]string{}
	forms []form
	known = map[string]string{}
)

func init() {
	var keys []string
	text := map[string]string{}
	for _, b := range strings.Split(strings.ReplaceAll(file, "\r", ""), "\n\n") {
		l := strings.Split(strings.Trim(b, "\n"), "\n")
		if strings.HasPrefix(l[0], "#") {
			l = l[1:]
		}
		if len(l) == 0 {
			continue
		}
		if len(l) != 2 {
			panic("pl.txt: " + b)
		}
		en, pl := strings.ReplaceAll(l[0], `\n`, "\n"), strings.ReplaceAll(l[1], `\n`, "\n")
		if strings.Count(en, "{}") != strings.Count(pl, "{}") || strings.Count(en, "{n}") != strings.Count(pl, "{n}") {
			panic("pl.txt: " + b)
		}
		if strings.Contains(en, "{}") || strings.Contains(en, "{n}") {
			keys = append(keys, en)
		}
		text[en], exact[en] = pl, pl
	}
	// The most exact form first.
	sort.SliceStable(keys, func(i, j int) bool { return len(keys[i]) > len(keys[j]) })
	for _, k := range keys {
		re := strings.ReplaceAll(strings.ReplaceAll(regexp.QuoteMeta(k), `\{\}`, `(.+?)`), `\{n\}`, `(\d[\d:, ]*)`)
		forms = append(forms, form{regexp.MustCompile(`(?s)^` + re + `$`), strings.Split(strings.ReplaceAll(text[k], "{n}", "{}"), "{}")})
	}
}

// Set picks the language, "en" or "pl". Anything else is English.
func Set(l string) {
	mu.Lock()
	defer mu.Unlock()
	if l != "pl" {
		l = "en"
	}
	cur = l
}

func Get() string {
	mu.Lock()
	defer mu.Unlock()
	return cur
}

// T is the text in the language of the player. What has no translation stays as it is.
func T(s string) string {
	mu.Lock()
	defer mu.Unlock()
	if cur == "en" {
		return s
	}
	return find(s)
}

func find(s string) string {
	if t, ok := exact[s]; ok {
		return t
	}
	if t, ok := known[s]; ok {
		return t
	}
	t := s
	for _, f := range forms {
		if m := f.re.FindStringSubmatch(s); m != nil {
			t = f.pl[0]
			for i, q := range m[1:] {
				t += find(q) + f.pl[i+1]
			}
			break
		}
	}
	if len(known) > 1000 { // names of files pass through here too
		known = map[string]string{}
	}
	known[s] = t
	return t
}

// Knows tells whether a piece of an English text is in the list, for the test.
func Knows(s string) bool {
	for k := range exact {
		if strings.Contains(k, s) {
			return true
		}
	}
	return false
}

// The game and the launcher share one file in the folder with the saves.
func path(saves string) string { return filepath.Join(saves, "language.txt") }

// Load reads the choice. ok is false when nobody has chosen yet.
func Load(saves string) (l string, ok bool) {
	b, err := os.ReadFile(path(saves))
	if err != nil {
		return "en", false
	}
	if strings.TrimSpace(strings.TrimPrefix(string(b), "\ufeff")) == "pl" {
		return "pl", true
	}
	return "en", true
}

func Save(saves, l string) error {
	if err := os.MkdirAll(saves, 0o755); err != nil {
		return err
	}
	return os.WriteFile(path(saves), []byte(l+"\n"), 0o644)
}
