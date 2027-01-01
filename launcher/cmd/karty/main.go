// Karty draws every card as the installer shows it: go run ./cmd/karty <folder>. DTM_LANG=pl for the Polish set.
package main

import (
	"fmt"
	"image/png"
	"os"

	"dtm/app"
	"dtm/lang"
	"dtm/ui"
)

func main() {
	if l := os.Getenv("DTM_LANG"); l != "" {
		lang.Set(l)
	}
	s := app.State{Screen: app.Working, Progress: .69, Step: "Converting car bodies, colours and interiors", Left: "Step 3 of 4."}
	c := ui.New()
	for i := range app.Deck() {
		s.Card = i
		c.Begin(960, 540)
		s.Draw(c)
		f, _ := os.Create(fmt.Sprintf("%s/%03d.png", os.Args[1], i))
		png.Encode(f, c.Img)
		f.Close()
	}
}
