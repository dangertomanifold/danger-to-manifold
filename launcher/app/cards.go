package app

import (
	"embed"
	"encoding/json"

	"dtm/lang"
)

type Card struct{ Title, Text, Pic string }

// The author's own words, shown between the "Did you know" cards.
const Vision = "I’m not sharing a game. I’m sharing a vision.\nThis mod was made by a car enthusiast, for car enthusiasts.\nBut it’s dedicated to game developers.\nThis is what a car game could be."

const RightsText = "This mod was made with respect for the people who own the originals. It’s free, unofficial, and you need your own copies of GT2 and GT4 to play.\nIf you own the rights to something here and want it changed or removed, write to [email]. I’ll sort it out quickly.\nOr, if you like what I made... just hand me the licence?"

var words = []string{
	"Thank you to the people who made Gran Turismo 2. You raised a generation of car enthusiasts.",
	"Thank you to the author of gt-2-pc. Without you, none of this would run.",
	"Take any idea you like. Just make the game.",
	"We don’t need more cars. We need more reasons to love the ones we have.",
	"May your turbo spool early and your head gasket hold.",
	"Drive it. Break it. Fix it. Love it.",
}

// Shown early, so that everybody sees it.
const Early = "This mod is a work in progress and may contain bugs. Save regularly. To report one, press Report a bug in the launcher."

const last = "See you at the next car meet."

//go:embed cards.json cards-pl.json
var cardFile embed.FS

// Cards are the English ones, polish has the same number in the same order.
var Cards, polish = build("cards.json"), build("cards-pl.json")

// Deck is the set in the language of the player.
func Deck() []Card {
	if lang.Get() == "pl" {
		return polish
	}
	return Cards
}

func build(file string) []Card {
	var tips []Card
	b, _ := cardFile.ReadFile(file)
	if err := json.Unmarshal(b, &tips); err != nil {
		panic(err)
	}
	out := []Card{{Text: Vision}}
	w := 0
	for i, t := range tips {
		if i == 1 {
			out = append(out, Card{Title: "Work in progress", Text: Early})
		}
		out = append(out, t)
		for w < len(words) && (i+1)*(len(words)+1) >= (w+1)*len(tips) { // spread evenly, however many tips there are
			out = append(out, Card{Text: words[w]})
			w++
		}
	}
	return append(out, Card{Title: "About this mod", Text: RightsText}, Card{Text: last})
}
