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
		if strings.Contains(strings.Join(os.Args, " "), "finish-gt4-data") { // the step after an update
			fmt.Println("== Fitting tuning parts to the GT4 cars")
			time.Sleep(6 * time.Second)
			for i, a := range os.Args {
				if a == "-Runtime" {
					put(os.Args[i+1], "modelsets", "gt4", "parts.json")
				}
			}
			return
		}
		d, out := "", ""
		for i, a := range os.Args {
			if a == "-Runtime" {
				d = os.Args[i+1]
			}
			if a == "-Output" {
				out = os.Args[i+1]
			}
		}
		fmt.Println("Python ready: x")
		fmt.Println("GT4 disc extraction: 3.0s")
		fmt.Println("Converting 25 models from 25 sources with 4 workers")
		for i := 1; i <= 25; i++ {
			fmt.Printf("Converted %d/25: car\n", i)
			time.Sleep(250 * time.Millisecond)
		}
		fmt.Println("Model conversion: 6.0s")
		st := out + ".preparing"
		for _, q := range [][2]string{{"build_gt4_materials.py", "alignment/native"}, {"build_gt4_native.py", "native/native-v16"}} {
			fmt.Println(`Running: C:\x\python.exe C:\x\scripts\` + q[0] + " --pack")
			for i := 0; i < 25; i++ { // quiet, but busy
				put(st, q[1], fmt.Sprint(i), "x")
				for t := time.Now(); time.Since(t) < 200*time.Millisecond; {
				}
			}
		}
		if _, err := os.Stat("hang"); err == nil {
			time.Sleep(time.Hour)
		}
		fmt.Println("Exporting GT4 circuits and AI...")
		for i := 0; i < 81; i++ {
			put(st, "modelsets/gt4/gt4-tracks.preparing/tracks", fmt.Sprint(i))
			time.Sleep(50 * time.Millisecond)
		}
		fmt.Println("GT4 expansion prepared: x")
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
