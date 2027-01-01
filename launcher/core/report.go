package core

import (
	"dtm/lang"
	"fmt"
	"io"
	"net/url"
	"os"
	"path/filepath"
	"regexp"
	"strings"
	"time"
)

// Repo is where bug reports go for players with a GitHub account. The form is .github/ISSUE_TEMPLATE/bug.yml there.
const Repo = "https://github.com/dangertomanifold/danger-to-manifold"

const ReportFile = "DangerToManifold-report.txt"

// Report is what a player sends us: the versions, the PC and the ends of the logs. Never saves, discs or names.
type Report struct {
	Topic   string // what went wrong, picked from a list
	Version string // "" before the first installation is done
	Error   string // what the installer said, if it stopped
	Win     string
	GPU     string
	PC      []string // further lines about the PC
	Discs   string
}

func (r Report) version() string {
	if r.Version == "" {
		return "installer, nothing installed yet"
	}
	return r.Version
}

// Text puts the report together. in may be nil when nothing is installed yet.
func (r Report) Text(in *Install) string {
	var b strings.Builder
	line := func(k, v string) {
		if v != "" {
			fmt.Fprintf(&b, "%-10s %s\n", k, v)
		}
	}
	b.WriteString("Danger to Manifold, bug report\n\n")
	line("Made", time.Now().Format("2006-01-02 15:04"))
	line("About", r.Topic)
	line("Version", r.version())
	if in != nil {
		var l []string
		for _, m := range in.Installed() {
			l = append(l, m.Version)
		}
		line("Installed", strings.Join(l, ", "))
		line("Updates", in.Conf().Channel)
	}
	line("Error", r.Error)
	line("Windows", r.Win)
	line("Graphics", r.GPU)
	for _, p := range r.PC {
		line("", p)
	}
	line("Discs", r.Discs)
	if in != nil {
		for _, q := range []struct {
			name, path string
			max        int64
		}{
			{"Settings changed in the launcher and in F10", in.Path("data", "saves", "simulation", "settings.txt.overlay"), 16 << 10},
			{"The game, last time it ran", in.GameLog(), 64 << 10},
			{"The game, the time before", in.GameLog() + ".old", 32 << 10},
			{"Installer", in.LogPath(), 128 << 10},
		} {
			if t := tail(q.path, q.max); t != "" {
				fmt.Fprintf(&b, "\n---- %s ----\n%s\n", q.name, t)
			}
		}
	}
	return strings.ReplaceAll(Clean(b.String(), in), "\n", "\r\n")
}

func tail(path string, n int64) string {
	f, err := os.Open(path)
	if err != nil {
		return ""
	}
	defer f.Close()
	cut := false
	if s, err := f.Stat(); err == nil && s.Size() > n {
		f.Seek(-n, io.SeekEnd)
		cut = true
	}
	b, _ := io.ReadAll(io.LimitReader(f, n))
	t := strings.ToValidUTF8(strings.ReplaceAll(string(b), "\r\n", "\n"), "?")
	if cut {
		if i := strings.IndexByte(t, '\n'); i >= 0 {
			t = t[i+1:]
		}
		t = "(only the end)\n" + t
	}
	return strings.TrimSpace(t)
}

var (
	reUsers = regexp.MustCompile(`(?i)([\\/]+(?:users|documents and settings)[\\/]+)[^\\/"'<>|:*?\r\n]+`)
	reDrive = regexp.MustCompile(`(?i)(OneDrive - )[^\\/"'<>|:*?\r\n]+`)
	reShare = regexp.MustCompile(`(^|[\s"'=(])\\\\[^\\/\s"'?.][^\\/\r\n"']*\\[^\\/\r\n"']+`)
	reMail  = regexp.MustCompile(`[\w.+-]+@[\w-]+\.[\w.-]+`)
)

// Clean takes out what tells who the player is: folders of their own, their Windows name and the name of the PC.
func Clean(t string, in *Install) string {
	swap := func(p, with string) {
		if len(p) < 4 {
			return
		}
		for _, q := range []string{p, strings.ReplaceAll(p, `\`, `\\`), strings.ReplaceAll(p, `\`, `/`)} {
			t = regexp.MustCompile(`(?i)`+regexp.QuoteMeta(q)).ReplaceAllLiteralString(t, with)
		}
	}
	if in != nil {
		swap(in.Root, "<game folder>")
		for i, d := range in.Conf().Discs {
			if d != "" {
				swap(d, fmt.Sprintf("<GT%d disc>%s", 2+2*i, filepath.Ext(d))) // whole paths first
			}
		}
		for _, d := range in.Conf().Discs {
			if i := strings.LastIndexAny(d, `\/`); i > 3 {
				swap(d[:i+1], `<disc folder>\`)
			}
		}
	}
	t = reUsers.ReplaceAllString(t, "${1}<user>")
	t = reDrive.ReplaceAllString(t, "${1}<name>")
	t = reShare.ReplaceAllString(t, `${1}<network folder>`)
	t = reMail.ReplaceAllString(t, "<e-mail>")
	for _, k := range []string{"USERNAME", "COMPUTERNAME", "USERDOMAIN"} {
		if v := os.Getenv(k); len(v) > 2 {
			// Not \b: that knows only English letters.
			re := regexp.MustCompile(`(?i)(^|[^\pL\pN_])` + regexp.QuoteMeta(v) + `($|[^\pL\pN_])`)
			for i := 0; i < 2; i++ { // neighbours share the character between them
				t = re.ReplaceAllString(t, "${1}<name>${2}")
			}
		}
	}
	return t
}

// Write saves the report next to the logs, or in the temporary folder before an installation, and says where.
func (r Report) Write(in *Install) (string, error) {
	dir := filepath.Join(os.TempDir(), "DangerToManifold-report")
	if in != nil {
		dir = in.Path("logs", "report")
	}
	if err := os.MkdirAll(dir, 0o755); err != nil {
		return "", err
	}
	p := filepath.Join(dir, ReportFile)
	return p, WriteFile(p, []byte("\ufeff"+r.Text(in)))
}

func (r Report) pc() string { return Clean(strings.Trim(r.Win+", "+r.GPU, ", "), nil) }

// Mail is a ready e-mail. The report itself cannot be attached this way, so the text asks for it.
func (r Report) Mail(to string) string {
	body := "What happened, and what did you expect?\n\n\nHow can we repeat it? The car, the track and the race help a lot.\n\n\n" +
		"Please attach " + ReportFile + ". Its folder is open on your screen.\n\n" +
		"Version: " + r.version() + "\nPC: " + r.pc() + "\n"
	body = lang.T(body)
	esc := func(s string) string {
		return strings.ReplaceAll(url.QueryEscape(strings.ReplaceAll(s, "\n", "\r\n")), "+", "%20")
	}
	return "mailto:" + to + "?subject=" + esc("[Bug] "+r.Topic) + "&body=" + esc(body)
}

// Issue is the bug form on GitHub with the known parts filled in.
func (r Report) Issue() string {
	q := url.Values{"template": {"bug.yml"}, "title": {"[Bug] " + r.Topic + ": "}, "version": {r.version()}, "pc": {r.pc()}, "discs": {r.Discs}}
	return Repo + "/issues/new?" + q.Encode()
}

func (in *Install) GameLog() string { return in.Path("logs", "game.log") }

// OpenGameLog starts a new log for one run of the game and keeps the one before it.
func (in *Install) OpenGameLog() *os.File {
	os.MkdirAll(in.Path("logs"), 0o755)
	os.Remove(in.GameLog() + ".old")
	os.Rename(in.GameLog(), in.GameLog()+".old")
	f, err := os.OpenFile(in.GameLog(), os.O_CREATE|os.O_TRUNC|os.O_APPEND|os.O_WRONLY, 0o644)
	if err != nil {
		return nil
	}
	return f
}
