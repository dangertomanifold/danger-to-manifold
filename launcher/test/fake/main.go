// Fake stands in for gt2install.exe, powershell.exe and gt2game.exe in the wine test (wine-test.sh).
package main

import (
	"fmt"
	"os"
	"path/filepath"
	"strings"
	"time"
)

func put(p ...string) {
	f := filepath.Join(p...)
	os.MkdirAll(filepath.Dir(f), 0o755)
	os.WriteFile(f, []byte("{}\n"), 0o644)
}

func main() {
	switch n := strings.ToLower(filepath.Base(os.Args[0])); {
	case strings.HasPrefix(n, "gt2install"):
		d := strings.TrimPrefix(os.Args[3], "--data-root=")
		for i := 5; i <= 100; i += 19 {
			fmt.Printf("progress %.2f Extracting game files\n", float64(i)/100)
			time.Sleep(200 * time.Millisecond)
		}
		put(d, "simulation", "disc.raw2352")
		put(d, "simulation", "disc.json")
	case strings.HasPrefix(n, "powershell"):
		d := ""
		for i, a := range os.Args {
			if a == "-Runtime" {
				d = os.Args[i+1]
			}
		}
		fmt.Println("Python ready: x")
		fmt.Println("GT4 disc extraction: 3.0s")
		for i := 1; i <= 25; i++ {
			fmt.Printf("Converted %d/25: car\n", i)
			time.Sleep(250 * time.Millisecond)
		}
		fmt.Println("Exporting GT4 circuits and AI...")
		time.Sleep(time.Second)
		put(d, "simulation", "expansions", "gt4", "catalogue.version")
		put(d, "modelsets", "gt4", "x.json")
	default: // the game: notes how it was started and "plays" for three seconds
		os.WriteFile("played.txt", []byte(strings.Join(os.Args[1:], "\n")+"\nGT2_RELEASE="+os.Getenv("GT2_RELEASE")+"\n"), 0o644)
		fmt.Fprintln(os.Stderr, `vulkan: using C:\Users\Somebody Else\x`)
		time.Sleep(3 * time.Second)
		if _, err := os.Stat("crash"); err == nil {
			os.Exit(3)
		}
	}
}
