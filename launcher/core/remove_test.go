package core

import (
	"os"
	"path/filepath"
	"testing"
)

func TestRemove(t *testing.T) {
	root := filepath.Join(t.TempDir(), "game")
	put := func(p ...string) string {
		f := filepath.Join(append([]string{root}, p...)...)
		os.MkdirAll(filepath.Dir(f), 0o755)
		if err := os.WriteFile(f, []byte("12345"), 0o644); err != nil {
			t.Fatal(err)
		}
		return f
	}
	save := put("data", "saves", "card.bin")
	gone := []string{save, put("data", "modelsets", "gt4", "a"), put("versions", "1.0", "tools", "gt2game.exe"), put("logs", "install.log"), put("converter", "x"), put(LauncherFile)}
	kept := []string{put("my photos", "a.png"), put("data", "discs", "GT4.iso"), put("backups", "2026-12-31 10-00-00 by hand.zip")}
	in, _ := Open(root)
	in.Change(func(c *Conf) { c.Discs[1] = kept[1] })
	if n, k := in.Weight(); n != 30 || k != 6 {
		t.Fatal(n, k)
	}
	c, left, err := in.Remove(func(int) {})
	if err != nil || left {
		t.Fatal(left, err)
	}
	for _, p := range gone {
		if _, err := os.Stat(p); err == nil {
			t.Error("still there:", p)
		}
	}
	for _, p := range append(kept, c.Path) {
		if _, err := os.Stat(p); err != nil {
			t.Error("lost:", p)
		}
	}
	if IsInstall(root) {
		t.Error("still counts as installed")
	}
	// Installed again in the same folder, the saves come back from the copy.
	in, _ = Open(root)
	if l := in.Backups(); len(l) != 2 || l[0].Reason != "uninstall" || in.Restore(l[0]) != nil {
		t.Fatal(l)
	}
	if b, _ := os.ReadFile(save); string(b) != "12345" {
		t.Error("the save did not come back")
	}
}

func TestRemoveNeedsCopy(t *testing.T) {
	root := t.TempDir()
	os.MkdirAll(filepath.Join(root, "data", "saves"), 0o755)
	save := filepath.Join(root, "data", "saves", "card.bin")
	os.WriteFile(save, []byte("1"), 0o644)
	os.WriteFile(filepath.Join(root, "backups"), nil, 0o644) // a file in the way: no copy can be made
	in, _ := Open(root)
	if _, _, err := in.Remove(func(int) {}); err == nil {
		t.Fatal("no error")
	}
	if _, err := os.Stat(save); err != nil {
		t.Fatal("the save is gone")
	}
}
