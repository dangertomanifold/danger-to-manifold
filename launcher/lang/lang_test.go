package lang

import (
	"go/ast"
	"go/parser"
	"go/token"
	"regexp"
	"strconv"
	"strings"
	"testing"
)

func TestForms(t *testing.T) {
	defer Set("en")
	if T("Play") != "Play" {
		t.Fatal("English must stay as it is")
	}
	Set("pl")
	for en, pl := range map[string]string{
		"Play": "Graj",
		"Not enough free space. Free up 1.2 GB or choose another drive.": "Za mało wolnego miejsca. Zwolnij 1.2 GB albo wybierz inny dysk.",
		"30 May 2027, 19:40   Before version 1.2":                        "30 maja 2027, 19:40   Przed wersją 1.2",
		"Missing: Gran Turismo 4":                                        "Brakuje: Gran Turismo 4",
		"What you May 3":                                                 "What you May 3",
		"modelsets/gt4/nr32n/body.gltf.gz":                               "modelsets/gt4/nr32n/body.gltf.gz",
		"Elapsed time: less than a minute":                               "Czas trwania: mniej niż minuta",
	} {
		if T(en) != pl {
			t.Errorf("%q gives %q", en, T(en))
		}
	}
}

func TestFile(t *testing.T) {
	d := t.TempDir()
	if l, ok := Load(d); l != "en" || ok {
		t.Fatal(l, ok)
	}
	for _, l := range []string{"pl", "en"} {
		if Save(d+"/saves", l) != nil {
			t.Fatal("not saved")
		}
		if q, ok := Load(d + "/saves"); q != l || !ok {
			t.Fatal(q, ok)
		}
	}
}

// Every sentence the program can show needs its Polish. What only goes to a log or a report is listed here.
func TestNothingForgotten(t *testing.T) {
	fine := regexp.MustCompile(`^(Danger to Manifold|Gran Turismo \d|GT4? ?|Car Enthusiast|English|Polski|Windows |Screen |Installed|Settings changed|The game, |Installer$|before-you|confirmed|did not|cannot carry|== |-- |GT2 Simulation|made by you|manual backup|ended with|closed normally|no disc|damaged (disc )?table|no table|damaged disc|program files|system volume|Step [12] of|System|Downloading python|Python ready|Exporting GT4|Converted|Running:|the interrupted|Bypass|choose a new|Error$|no space left|not enough|disk is full|gran turismo|access is|used by|there are no|before |WindowsPower|version $|\r\n==|ran for)`)
	split := regexp.MustCompile(`%[-+.\d]*[a-z%]`)
	words := regexp.MustCompile(`[A-Za-z’]{2,} [A-Za-z’]{2,}|^[A-Z][a-z]{3,}`)
	set := token.NewFileSet()
	for _, f := range []string{"../app/app.go", "../app/cards.go", "../ctl/ctl.go", "../core/discs.go", "../core/setup.go", "../core/backup.go", "../core/install.go"} {
		tree, err := parser.ParseFile(set, f, nil, 0)
		if err != nil {
			t.Fatal(err)
		}
		ast.Inspect(tree, func(n ast.Node) bool {
			if c, ok := n.(*ast.CallExpr); ok {
				if s, ok := c.Fun.(*ast.SelectorExpr); ok && s.Sel.Name == "Line" {
					return false
				}
			}
			l, ok := n.(*ast.BasicLit)
			if !ok || l.Kind != token.STRING {
				return true
			}
			v, _ := strconv.Unquote(l.Value)
			if strings.HasPrefix(v, "\r\n==") {
				return true
			}
			for _, p := range split.Split(v, -1) {
				if words.MatchString(p) && !fine.MatchString(p) && !Knows(strings.TrimSpace(p)) {
					t.Errorf("%s: %q", set.Position(l.Pos()), v)
				}
			}
			return true
		})
	}
}
