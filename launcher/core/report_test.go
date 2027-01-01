package core

import (
	"net/url"
	"os"
	"strings"
	"testing"
)

func TestReportHidesThePlayer(t *testing.T) {
	t.Setenv("USERNAME", "Zoë")
	t.Setenv("COMPUTERNAME", "ZOE-GAMING")
	in, _ := Open(t.TempDir())
	in.Change(func(c *Conf) { c.Discs = [2]string{`E:\Zoes stuff\gt2.bin`, `E:\Zoes stuff\gt4.iso`} })
	l := in.OpenLog()
	for _, s := range []string{
		`> gt2install --game=E:\Zoes stuff\gt2.bin`, `import -Iso E:\Zoes stuff\gt4.iso`, `cannot open E:\Zoes stuff\gt2.cue`,
		`C:\Users\Zoë Smith\AppData\Local\Temp\x.py failed`, `c:\\users\\Zoë Smith\\Documents`, `C:/Users/ZOSMIT~1/x`,
		`D:\OneDrive - Smith Ltd\a.txt`, `open "\\smithnas\zoe\gt4.iso"`, `on ZOE-GAMING Zoë Zoë`, `zoe.smith@example.org`, in.Root + `/data/x`,
		`car 12 of 30 converted`} {
		l.Line(s)
	}
	l.Close()
	g := in.OpenGameLog()
	g.WriteString("vulkan: device lost\n")
	g.Close()
	os.MkdirAll(in.Saves(), 0o755)
	os.WriteFile(in.Path("data", "saves", "career.bin"), []byte("SECRETSAVE"), 0o644)
	r := Report{Topic: "The game closed unexpectedly", Version: "1.0", Win: "Windows 11", GPU: "GTX & friends"}
	p, err := r.Write(in)
	if err != nil {
		t.Fatal(err)
	}
	b, _ := os.ReadFile(p)
	x := string(b)
	for _, bad := range []string{"zoë", "zoe", "zosmit", "smith", in.Root, "SECRETSAVE"} {
		if strings.Contains(strings.ToLower(x), strings.ToLower(bad)) {
			t.Errorf("%q is still in the report:\n%s", bad, x)
		}
	}
	for _, good := range []string{"device lost", "car 12 of 30 converted", "Windows 11", "gt2install", "x.py failed", "-Iso <GT4 disc>.iso", `<disc folder>\gt2.cue`} {
		if !strings.Contains(x, good) {
			t.Errorf("%q is missing:\n%s", good, x)
		}
	}
	u, err := url.Parse(r.Mail("mod@example.org"))
	if err != nil || u.Query().Get("subject") != "[Bug] The game closed unexpectedly" || !strings.Contains(u.Query().Get("body"), "GTX & friends") || strings.Contains(u.RawQuery, "+") || len(u.String()) > 1800 {
		t.Error("mail:", u, err)
	}
	if u, err = url.Parse(r.Issue()); err != nil || u.Query().Get("version") != "1.0" || u.Query().Get("template") != "bug.yml" {
		t.Error("issue:", u, err)
	}
}
