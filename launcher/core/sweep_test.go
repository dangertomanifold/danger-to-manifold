package core

import (
	"fmt"
	"os"
	"path/filepath"
	"strings"
	"sync/atomic"
	"testing"
)

func TestSweep(t *testing.T) {
	in, err := Open(t.TempDir())
	if err != nil {
		t.Fatal(err)
	}
	put := func(p ...string) string {
		f := in.Path(p...)
		os.MkdirAll(filepath.Dir(f), 0o755)
		if err := os.WriteFile(f, []byte("x"), 0o444); err != nil {
			t.Fatal(err)
		}
		return f
	}
	car := put("data", "modelsets", "gt4", "car", "body")
	keep := []string{car, put("data", "saves", "card"), put("versions", "1.0", "tools", "gt2game.exe"), put("gt2", "x")}
	var work []string
	for i := 0; i < 1500; i++ {
		work = append(work, put("versions", "1.0", "work", "g1", fmt.Sprint(i%7), fmt.Sprint(i)))
	}
	link := in.Path("versions", "1.0", "work", "g1", "body")
	if err := os.Link(car, link); err != nil {
		t.Fatal(err)
	}
	os.Symlink(in.Path("data", "saves"), in.Path("versions", "1.0", "work", "saves")) // never followed
	put("versions", "0.9", "work", "g0", "x")
	put("converter", "python", "x")
	put("data", ".gt4-stage-1", "x")
	yes := func() bool { return true }

	in.Sweep(yes, func(int) {}) // the cars are not in the game yet
	if _, err := os.Stat(work[0]); err != nil {
		t.Fatal("deleted what the conversion still needs")
	}
	keep = append(keep, put("data", "simulation", "expansions", "gt4", "catalogue.version"))

	var asked atomic.Int32
	in.Sweep(func() bool { return asked.Add(1) < 300 }, func(int) {}) // closed half way
	if !in.Leftovers() {
		t.Fatal("nothing left after an interruption")
	}
	n := atomic.Int32{}
	in.Sweep(yes, func(k int) { n.Add(int32(k)) })
	if in.Leftovers() || n.Load() < 1000 {
		t.Fatal("not finished the second time", in.leftovers(), n.Load())
	}
	for _, f := range keep {
		if b, err := os.ReadFile(f); err != nil || string(b) != "x" {
			t.Error("lost", f)
		}
	}
}

func TestAfter(t *testing.T) {
	in, err := Open(t.TempDir())
	if err != nil {
		t.Fatal(err)
	}
	put := func(text string, p ...string) {
		os.MkdirAll(filepath.Dir(in.Path(p...)), 0o755)
		os.WriteFile(in.Path(p...), []byte(text), 0o755)
	}
	in.Change(func(c *Conf) { c.Version = "2"; c.Discs[1] = "/no/such/disc" })
	put("x", "data", "modelsets", "gt4", "x")
	put("x", "data", "simulation", "expansions", "gt4", "catalogue.version")
	if in.Unfinished() {
		t.Fatal("a version without a step")
	}
	put("1\r\n", "versions", "2", "scripts", afterStep+".version")
	put("x", "versions", "2", "scripts", afterStep+".ps1")
	put("x", "converter", "python")
	bin := t.TempDir()
	t.Setenv("PATH", bin+":"+os.Getenv("PATH"))
	shell := func(code int) {
		os.WriteFile(filepath.Join(bin, "powershell.exe"), []byte(fmt.Sprintf("#!/bin/sh\necho '== Fitting parts'\nprintf '%%s|' \"$@\" > %s/args\nexit %d\n", bin, code)), 0o755)
	}
	told := ""
	shell(0)
	if err := in.After(t.Context(), nil, func(s string) { told = s }); err != ErrNoGT4 || !in.Unfinished() || told != "" {
		t.Fatal("without the disc image the step must wait", err, told)
	}
	put("x", "gt4.iso")
	in.Change(func(c *Conf) { c.Discs[1] = in.Path("gt4.iso") })
	shell(1)
	if in.After(t.Context(), nil, func(s string) { told = s }) == nil || !in.Unfinished() || told != "Fitting parts" {
		t.Fatal("a failure must be tried again", told)
	}
	in.Sweep(func() bool { return true }, func(int) {})
	if _, err := os.Stat(in.Path("converter", "python")); err != nil {
		t.Fatal("the step still needs the converter")
	}
	shell(0)
	if err := in.After(t.Context(), nil, func(string) {}); err != nil || in.Unfinished() {
		t.Fatal(err)
	}
	if b, _ := os.ReadFile(bin + "/args"); !strings.Contains(string(b), "-Runtime|"+in.Data()+"|-ToolsRoot|"+in.Path("converter")+"|") || !strings.Contains(string(b), "-Iso|"+in.Path("gt4.iso")) || strings.Contains(string(b), "-Gt2") {
		t.Fatal(string(b))
	}
	again, _ := Open(in.Root)
	if again.Unfinished() || !again.Leftovers() {
		t.Fatal("not remembered")
	}
	in.Sweep(func() bool { return true }, func(int) {})
	if in.Leftovers() {
		t.Fatal(in.leftovers())
	}
}
