package app

import (
	"dtm/ui"
	"image/png"
	"os"
	"testing"
)

// The installer has to cope with however many cards there are, and start over after the last one.
func TestManyCards(t *testing.T) {
	old := Cards
	defer func() { Cards = old }()
	for _, n := range []int{len(old), 90, 200} {
		Cards = nil
		for len(Cards) < n {
			Cards = append(Cards, old...)
		}
		Cards = Cards[:n]
		for _, i := range []int{0, n - 1, n, 5*n + 3} {
			c := ui.New()
			c.Begin(1280, 720)
			s := State{Screen: Working, Card: i}
			s.Draw(c)
			if d := os.Getenv("SHOTS"); d != "" && i == n-1 {
				f, _ := os.Create(d + "/" + string(rune('0'+n/50)) + ".png")
				png.Encode(f, c.Img)
				f.Close()
			}
		}
	}
}

func TestEveryCardIsThere(t *testing.T) {
	seen := map[string]bool{}
	for _, c := range Cards {
		seen[c.Text] = true
	}
	for _, w := range append([]string{Vision, Early, RightsText, last}, words...) {
		if !seen[w] {
			t.Error("missing:", w)
		}
	}
	if len(seen) != len(Cards) {
		t.Error("a card is there twice")
	}
}
